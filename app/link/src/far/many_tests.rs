// The bound of the search and the device's 256 sockets, on made-up notes and on loopback.
use super::super::for_a_test;
use super::super::record::Side;
use super::*;
use std::collections::HashSet;

fn way(ports: &[u16]) -> Way { Way { ip: [20, 1, 2, 3].into(), ports: ports.to_vec(), kept: false } }
fn turn() -> Turn { Turn::take(&Arc::default()).unwrap() }

#[test]
fn off_until_the_owner_says_yes() {
    const { assert!(!MANY, "the many ports are part of the line (Q223), and go on with it") };
    assert!(!on());
}

#[test]
fn a_search_has_one_address_and_an_end() {
    let now = Instant::now();
    for named in [&[][..], &[40000], &[1024, 1025, 1026], &[40000, 40100, 40900], &[33000, 47000, 61000, 65535]] {
        let mut s = Search::new(&way(named), turn(), now).unwrap();
        let l: Vec<SocketAddrV4> = std::iter::from_fn(|| s.next(now)).collect();
        assert_eq!(l.len(), 3500, "{named:?}");
        assert_eq!(l.iter().collect::<HashSet<_>>().len(), 3500, "no port twice");
        assert!(l.iter().all(|a| *a.ip() == Ipv4Addr::new(20, 1, 2, 3) && a.port() >= 1024));
    }
    // near the named ones first
    let near = |named: &[u16], n: usize, lo: u16, hi: u16| {
        let mut s = Search::new(&way(named), turn(), now).unwrap();
        (0..n).filter(|_| (lo..=hi).contains(&s.next(now).unwrap().port())).count()
    };
    assert_eq!(near(&[33000, 47000, 61000], 3500, 29500, 64500), 3500);
    assert!((500..600).contains(&near(&[40000, 40100, 40200], 1000, 39488, 40712)), "every second one");
    let mut s = Search::new(&way(&[40000]), turn(), now).unwrap();
    assert!(s.next(now + Duration::from_millis(34_900)).is_some() && s.next(now + Duration::from_secs(35)).is_none(), "35 s");
}

#[test]
fn one_search_at_a_time() {
    let of = Arc::default();
    let s = Search::new(&way(&[]), Turn::take(&of).unwrap(), Instant::now()).unwrap();
    assert!(Turn::take(&of).is_none() && Turn::take(&of).is_none());
    drop(s);
    assert!(Turn::take(&of).is_some());
}

#[tokio::test]
async fn only_a_word_of_the_homes_hits_and_the_others_close() {
    let ok = for_a_test();
    let udp = || super::super::gate::socket(&ok, None).and_then(tokio::net::UdpSocket::from_std).unwrap();
    let at = |s: &tokio::net::UdpSocket| if let Ok(SocketAddr::V4(a)) = s.local_addr() { a } else { unreachable!() };
    let (first, home, stranger) = (udp(), udp(), udp());
    let (mine, theirs) = (Keys::of(&[7; 32], Side::Device, 0), Arc::new(Keys::of(&[7; 32], Side::Home, 0)));
    let aim = watch::channel(at(&first)).0;
    let (tx, mut hits) = mpsc::channel(4);
    let socks = open(&ok, aim.subscribe(), mine.word(5), &theirs, tx, &router());
    async fn all(s: &tokio::net::UdpSocket, k: &Keys) -> Vec<SocketAddr> {
        let (mut l, mut b) = (HashSet::new(), [0; 99]);
        while let Ok(Ok((n, from))) = tokio::time::timeout(Duration::from_secs(2), s.recv_from(&mut b)).await {
            assert_eq!(k.is_word(&b[..n]), Some(5));
            l.insert(from);
        }
        l.into_iter().collect()
    }
    assert_eq!(all(&first, &mine).await.len(), OPEN);
    aim.send_replace(at(&home));
    let l = all(&home, &mine).await;
    assert_eq!(l.len(), OPEN, "the home moved, and all speak to its new address");
    let word = theirs.word(5);
    stranger.send_to(&word, l[0]).await.unwrap(); // a true word from another address
    first.send_to(&word, l[1]).await.unwrap(); // and from the old one
    home.send_to(&mine.word(5), l[2]).await.unwrap(); // the device's own word, sent back
    home.send_to(&[0; WORD], l[3]).await.unwrap();
    assert!(tokio::time::timeout(Duration::from_millis(500), hits.recv()).await.is_err());
    home.send_to(&word, l[4]).await.unwrap();
    let Hit(s, from) = tokio::time::timeout(Duration::from_secs(2), hits.recv()).await.unwrap().unwrap();
    assert_eq!((s.local_addr().unwrap(), from), (l[4], at(&home)));
    drop(socks);
    tokio::time::sleep(Duration::from_millis(200)).await;
    let open = l.iter().filter(|a| std::net::UdpSocket::bind(**a).is_err()).count();
    assert_eq!(open, 1, "only the one that was handed over");
}

#[test]
fn another_call_takes_the_search_over_and_gets_no_word_more() {
    let now = Instant::now();
    let mut s = Search::new(&way(&[40000]), turn(), now).unwrap();
    let before = (0..3000).filter_map(|_| s.next(now)).count();
    s.take_over(&way(&[50000, 50010, 50020]));
    assert_eq!(s.began(), now, "its time isn't longer either");
    let l: Vec<_> = std::iter::from_fn(|| s.next(now)).collect();
    assert_eq!(before + l.len(), TRIES);
    assert!(l.iter().take(400).filter(|a| (49000..51100).contains(&a.port())).count() >= 200, "near the new ones first");
    let mut s = Search::new(&way(&[40000]), turn(), now).unwrap();
    s.take_over(&way(&[50000]));
    assert!(s.next(now + SEARCH).is_none());
}

fn router() -> watch::Sender<Option<bool>> { watch::channel(None).0 }

#[test]
fn a_router_that_answers_itself_is_told_from_one_that_keeps_silent() {
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
    rt.block_on(async {
        let ok = super::super::for_a_test();
        let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
        let SocketAddr::V4(at) = s.local_addr().unwrap() else { unreachable!() };
        assert!(!answers_itself(&ok, at, &[1; WORD]).await, "silent");
        drop(s);
        assert!(answers_itself(&ok, at, &[1; WORD]).await, "nobody listens there");
    });
}
