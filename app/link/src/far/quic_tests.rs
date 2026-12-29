use super::super::for_a_test;
use super::super::gate::Place;
use super::super::record::{Keys, Side};
use super::*;
use rustls::quic;
use std::sync::atomic::{AtomicBool, Ordering};

/// The extensions of a ClientHello.
fn extensions(h: &[u8]) -> Vec<u16> {
    let u16_at = |i: usize| u16::from_be_bytes([h[i], h[i + 1]]) as usize;
    assert_eq!(h[0], 1, "a ClientHello");
    let mut i = 4 + 2 + 32;
    i += 1 + h[i] as usize; // session id
    i += 2 + u16_at(i); // suites
    i += 1 + h[i] as usize; // compression
    let end = i + 2 + u16_at(i);
    i += 2;
    let mut l = Vec::new();
    while i < end {
        l.push(u16_at(i) as u16);
        i += 4 + u16_at(i + 2);
    }
    l
}

#[test]
fn the_opening_message_names_nobody_and_offers_nothing_old() {
    let c = device_tls(&Own::make().unwrap(), [0; 32]).unwrap();
    for _ in 0..2 {
        let mut c = quic::ClientConnection::new(Arc::new(c.clone()), quic::Version::V1, "home".try_into().unwrap(), vec![]).unwrap();
        let mut b = Vec::new();
        c.write_hs(&mut b);
        let l = extensions(&b);
        assert!(l.contains(&43) && l.contains(&57), "TLS 1.3 and QUIC: {l:?}");
        // 0 a server's name, 16 a protocol's name, 41 a ticket, 42 early data
        assert!(![0, 16, 41, 42].iter().any(|x| l.contains(x)), "{l:?}");
        assert!(!b.windows(4).any(|w| w == b"home") && !b.windows(7).any(|w| w.eq_ignore_ascii_case(b"openpmr")));
    }
    let h = home_tls(&Own::make().unwrap(), Arc::new(|_| true)).unwrap();
    assert_eq!((h.send_tls13_tickets, h.max_early_data_size, h.alpn_protocols.len()), (0, 0, 0));
}

/// 2 s without a packet after something was sent; a line on which nobody says anything may be silent for longer.
#[tokio::test]
async fn a_line_that_does_not_answer_is_over_in_two_seconds() {
    use std::time::Instant;
    use tokio::io::AsyncWriteExt;
    let (own, mine) = (Own::make().unwrap(), Own::make().unwrap());
    let b = both(&own, Arc::new(|_| true));
    let (e, cfg) = away(&for_a_test(), &b.door, &mine, sha256(own.parts().unwrap().0.as_ref())).unwrap();
    let home = b.home.clone();
    tokio::spawn(async move {
        while let Some(i) = home.accept().await {
            tokio::spawn(async move {
                let c = i.await.unwrap();
                let (_s, mut r) = c.accept_bi().await.unwrap();
                while let Ok(Some(_)) = r.read(&mut [0; 99]).await {}
            });
        }
    });
    for (what, talks, answers, over) in [("nothing said", false, false, false), ("answered", true, true, false), ("no answer", true, false, true)] {
        let c = greet(&e, &cfg, b.at).await.unwrap();
        let (s, r) = c.open_bi().await.unwrap();
        let (link, tcp) = crate::far::pipe::halves().await.unwrap();
        link.set_nonblocking(true).unwrap();
        let mut link = tokio::net::TcpStream::from_std(link).unwrap();
        let t0 = Instant::now();
        let n = std::sync::atomic::AtomicU64::new(0);
        let heard = move || if answers { n.fetch_add(1, std::sync::atomic::Ordering::Relaxed) } else { 0 };
        let line = async {
            tokio::select! {
                _ = crate::far::pipe::carry(&c, s, r, tcp, heard) => true,
                _ = async { loop {
                    if talks { link.write_all(b"x").await.unwrap(); }
                    tokio::time::sleep(Duration::from_millis(200)).await;
                } } => false,
            }
        };
        let r = tokio::time::timeout(Duration::from_secs(3), line).await;
        assert_eq!(r.is_ok(), over, "{what}");
        assert!(!over || (1900..2900).contains(&t0.elapsed().as_millis()), "{what}: {:?}", t0.elapsed());
    }
}

struct Both {
    home: Endpoint,
    door: Arc<Door>,
    hall: Arc<Door>,
    at: SocketAddr,
}
/// Two ends that let each other's packets in, so that only TLS decides.
fn both(own: &Own, may: May) -> Both {
    let ((hall, _), (door, _)) = (Door::open(&for_a_test()).unwrap(), Door::open(&for_a_test()).unwrap());
    let k = Arc::new(Keys::of(&[1; 32], Side::Home, 0));
    let here = |a: SocketAddr| vec![Place { ip: [127, 0, 0, 1].into(), port: Some(a.port()) }];
    let at = hall.local_addr().unwrap();
    hall.expect("d", &k, here(door.local_addr().unwrap()), None);
    door.expect("h", &k, here(at), None);
    Both { home: at_home(&for_a_test(), &hall, own, may).unwrap(), door, hall, at }
}
use quinn::AsyncUdpSocket;

#[tokio::test]
async fn both_keys_are_pinned() {
    let (h, d, x) = (Own::make().unwrap(), Own::make().unwrap(), Own::make().unwrap());
    let pin = |o: &Own| -> [u8; 32] { crate::remote::unhex(&o.pin()).unwrap().try_into().unwrap() };
    let (on, listed) = (Arc::new(AtomicBool::new(true)), d.pin());
    let on2 = on.clone();
    let b = both(&h, Arc::new(move |k| on2.load(Ordering::Relaxed) && k == listed));
    let home = b.home.clone();
    let seen = tokio::spawn(async move {
        let (mut l, mut open) = (Vec::new(), Vec::new()); // a connection nobody holds is closed
        while let Some(i) = home.accept().await {
            if let Ok(c) = i.await {
                l.push((shown(&c).unwrap(), c.accept_bi().await.is_ok()));
                open.push(c);
            }
            if l.len() == 2 {
                break;
            }
        }
        (l, open)
    });
    // whether the home let this one in shows in what comes after the handshake
    let inside = |r: Result<Connection, String>| async move {
        let Ok(c) = r else { return false };
        let Ok((mut s, _r)) = c.open_bi().await else { return false };
        let _ = s.write_all(b"hello").await;
        tokio::time::timeout(Duration::from_millis(400), c.closed()).await.is_err()
    };
    let go = |own: &Own, pin| away(&for_a_test(), &b.door, own, pin).unwrap();
    let (e, c) = go(&d, pin(&h));
    let first = greet(&e, &c, b.at).await;
    assert_eq!(first.as_ref().ok().and_then(shown), Some(pin(&h)));
    assert!(inside(first).await);
    e.close(0u32.into(), b"");
    e.wait_idle().await;
    drop(e);
    let (e, c) = go(&d, pin(&x));
    assert!(greet(&e, &c, b.at).await.is_err(), "a false home at the right address");
    drop(e);
    let (e, c) = go(&x, pin(&h));
    assert!(!inside(greet(&e, &c, b.at).await).await, "a device that isn't on the list");
    drop(e);
    on.store(false, Ordering::Relaxed);
    let (e, c) = go(&d, pin(&h));
    assert!(!inside(greet(&e, &c, b.at).await).await, "cut, or its tick taken away");
    drop(e);
    on.store(true, Ordering::Relaxed);
    let (e, c) = go(&d, pin(&h));
    assert!(inside(greet(&e, &c, b.at).await).await);
    assert_eq!(seen.await.unwrap().0, [(pin(&d), true), (pin(&d), true)]);
    // the gate alone, without a word: from here on the home end is not there
    b.hall.forget("d");
    let (e, c) = go(&d, pin(&h));
    assert_eq!(greet(&e, &c, b.at).await.unwrap_err(), "no answer");
}

/// Someone on the way copies what the device sends and sends it again, from the device's own address, so the gate lets it
/// in: every packet twice at once, then the whole line, greeting included, once more.
#[tokio::test]
async fn a_packet_sent_again_brings_nothing() {
    use std::sync::Mutex;
    let (h, d) = (Own::make().unwrap(), Own::make().unwrap());
    let ((hall, _r1), (door, _r2)) = (Door::open(&for_a_test()).unwrap(), Door::open(&for_a_test()).unwrap());
    let way = Arc::new(tokio::net::UdpSocket::bind("127.0.0.1:0").await.unwrap());
    let (at, dev, mid) = (hall.local_addr().unwrap(), door.local_addr().unwrap(), way.local_addr().unwrap());
    let k = Arc::new(Keys::of(&[1; 32], Side::Home, 0));
    let place = vec![Place { ip: [127, 0, 0, 1].into(), port: Some(mid.port()) }];
    hall.expect("d", &k, place.clone(), None);
    door.expect("h", &k, place, None);
    let kept: Arc<Mutex<Vec<Vec<u8>>>> = Arc::default();
    let (w, l) = (way.clone(), kept.clone());
    let copier = tokio::spawn(async move {
        let mut b = [0; 2000];
        while let Ok((n, from)) = w.recv_from(&mut b).await {
            if from == dev {
                l.lock().unwrap().push(b[..n].to_vec());
                let _ = w.send_to(&b[..n], at).await;
                let _ = w.send_to(&b[..n], at).await;
            } else {
                let _ = w.send_to(&b[..n], dev).await;
            }
        }
    });
    let home = at_home(&for_a_test(), &hall, &h, Arc::new(|_| true)).unwrap();
    let (e, c) = away(&for_a_test(), &door, &d, crate::remote::unhex(&h.pin()).unwrap().try_into().unwrap()).unwrap();
    let words: Vec<u8> = (0..20_000u32).map(|i| (i / 7) as u8).collect();
    let (there, back) = tokio::join!(greet(&e, &c, mid), async { home.accept().await.unwrap().await.unwrap() });
    let there = there.unwrap();
    let (mut s, _r) = there.open_bi().await.unwrap();
    let sent = words.clone();
    let send = tokio::spawn(async move {
        s.write_all(&sent).await.unwrap();
        s.finish().unwrap();
        let _ = s.stopped().await;
    });
    let (_s, mut r) = back.accept_bi().await.unwrap();
    assert_eq!(r.read_to_end(1 << 20).await.unwrap(), words, "each byte once, and in order");
    send.await.unwrap();
    copier.abort();
    let again = kept.lock().unwrap().clone();
    assert!(again.len() > 15, "{} packets kept", again.len());
    // the line still stands: old packets don't harm it and don't bring a second one
    for p in &again {
        way.send_to(p, at).await.unwrap();
    }
    tokio::time::sleep(Duration::from_millis(300)).await;
    assert!(back.close_reason().is_none());
    // and when it is over, its greeting may knock, and never becomes a line
    back.close(0u32.into(), b"");
    drop((back, r, _s));
    home.wait_idle().await;
    for p in &again {
        way.send_to(p, at).await.unwrap();
    }
    let knocked = tokio::time::timeout(Duration::from_secs(1), home.accept()).await;
    if let Ok(Some(i)) = knocked {
        assert!(tokio::time::timeout(SHAKE, i).await.map_or(true, |r| r.is_err()), "a line out of old packets");
    }
}
