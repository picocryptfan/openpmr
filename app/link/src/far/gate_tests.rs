use super::super::far_tests_dice as dice;
use super::super::for_a_test;
use super::super::record::Side;
use super::*;
use std::net::UdpSocket;

fn keys(s: u8) -> Arc<Keys> { Arc::new(Keys::of(&[s; 32], Side::Device, 0)) }
fn here(s: &UdpSocket) -> SocketAddrV4 { if let SocketAddr::V4(a) = s.local_addr().unwrap() { a } else { unreachable!() } }
fn place(a: SocketAddrV4) -> Vec<Place> { vec![Place { ip: *a.ip(), port: Some(a.port()) }] }

/// What QUIC would read, until nothing has come for a while.
async fn reads(d: &Arc<Door>) -> Vec<(SocketAddr, Vec<u8>)> {
    let mut l = Vec::new();
    loop {
        let (mut b, mut m) = (vec![vec![0u8; 65536]; 4], [RecvMeta::default(); 4]);
        let mut s: Vec<IoSliceMut> = b.iter_mut().map(|b| IoSliceMut::new(b)).collect();
        let r = tokio::time::timeout(Duration::from_millis(200), std::future::poll_fn(|cx| d.poll_recv(cx, &mut s, &mut m))).await;
        let Ok(n) = r else { return l };
        for i in 0..n.unwrap() {
            l.extend(b[i][..m[i].len].chunks(m[i].stride.max(1)).map(|p| (m[i].addr, p.to_vec())));
        }
    }
}
fn all<T>(rx: &mut mpsc::Receiver<T>) -> Vec<T> { std::iter::from_fn(|| rx.try_recv().ok()).collect() }

#[tokio::test]
async fn ten_thousand_packets_from_strangers_reach_nobody() {
    let (d, mut rx) = Door::open(&for_a_test()).unwrap();
    let to = d.local_addr().unwrap();
    let (friend, stranger) = (UdpSocket::bind("127.0.0.1:0").unwrap(), UdpSocket::bind("127.0.0.1:0").unwrap());
    stranger.set_read_timeout(Some(Duration::from_millis(300))).unwrap();
    assert!(d.expect("a", &keys(1), place(here(&friend)), None));
    let mut dice = dice(7);
    let mut sent = 0;
    for round in 0..100 {
        for i in 0..100u32 {
            let mut b = { let n = 1 + dice.next() as usize % 1400; dice.bytes(n) };
            match i % 5 {
                0 => b[0] = 0xc3,                                 // like a QUIC opening
                1 => b[0] = 0x45,                                 // like a packet of a line
                2 => b = keys(1).word(i as i64).to_vec(),         // the pair's own word, seen on the way
                3 => b = super::super::question::ask(&[1; 20], &[2; 20], 0, i), // a lookup question
                _ => {}
            }
            stranger.send_to(&b, to).unwrap();
            sent += 1;
        }
        friend.send_to(&[0x45, round as u8], to).unwrap();
        let got = reads_now(&d).await;
        assert_eq!(got, [(friend.local_addr().unwrap(), vec![0x45, round as u8])], "round {round}: only the friend's");
    }
    assert_eq!(sent, 10_000);
    assert_eq!(d.dropped(), 10_000, "each one was seen here, and dropped");
    assert!(all(&mut rx).is_empty());
    assert!(stranger.recv_from(&mut [0; 9]).is_err(), "no answer at all");
}
/// As `reads`, but only until the friend's packet is there.
async fn reads_now(d: &Arc<Door>) -> Vec<(SocketAddr, Vec<u8>)> {
    let (mut b, mut m) = (vec![0u8; 65536], [RecvMeta::default()]);
    let mut s = [IoSliceMut::new(&mut b)];
    std::future::poll_fn(|cx| d.poll_recv(cx, &mut s, &mut m)).await.unwrap();
    vec![(m[0].addr, b[..m[0].len].to_vec())]
}

#[tokio::test]
async fn a_word_goes_to_the_call_and_never_to_quic() {
    let (d, mut rx) = Door::open(&for_a_test()).unwrap();
    let to = d.local_addr().unwrap();
    let f = UdpSocket::bind("127.0.0.1:0").unwrap();
    d.expect("a", &keys(1), place(here(&f)), Some(Duration::from_secs(5)));
    assert_eq!(d.quiet("a"), None);
    f.send_to(&keys(2).word(3), to).unwrap(); // another pair's
    f.send_to(&[0; WORD], to).unwrap();
    f.send_to(&keys(1).word(3), to).unwrap();
    assert!(reads(&d).await.is_empty());
    assert_eq!(all(&mut rx), [Event::Word { key: "a".into(), from: here(&f), number: 3 }]);
    assert!(d.quiet("a").unwrap() < Duration::from_secs(2));
}

#[tokio::test]
async fn an_asked_node_gets_one_answer_in() {
    let (d, mut rx) = Door::open(&for_a_test()).unwrap();
    let to = d.local_addr().unwrap();
    let (n, m) = (UdpSocket::bind("127.0.0.1:0").unwrap(), UdpSocket::bind("127.0.0.1:0").unwrap());
    let good = b"d1:rd2:id20:aaaaaaaaaaaaaaaaaaaae1:t4:\0\0\0\x051:y1:re";
    n.send_to(good, to).unwrap(); // before it was asked
    assert!(reads(&d).await.is_empty() && all(&mut rx).is_empty());
    d.ask(here(&n), 5, b"d1:q");
    n.set_read_timeout(Some(Duration::from_secs(1))).unwrap();
    assert_eq!(n.recv_from(&mut [0; 99]).unwrap().0, 4);
    m.send_to(good, to).unwrap(); // from another computer
    n.send_to(&[0x45; 60], to).unwrap(); // QUIC from a node
    n.send_to(good, to).unwrap();
    n.send_to(good, to).unwrap(); // again
    assert!(reads(&d).await.is_empty());
    assert_eq!(all(&mut rx), [Event::Answer { from: here(&n), no: 5, bytes: good.to_vec() }]);
}

#[tokio::test]
async fn sixteen_callers_and_nothing_goes_out_to_a_stranger() {
    let (d, _rx) = Door::open(&for_a_test()).unwrap();
    let s = UdpSocket::bind("127.0.0.1:0").unwrap();
    s.set_read_timeout(Some(Duration::from_millis(200))).unwrap();
    let k = keys(1);
    for i in 0..GUESTS {
        assert!(d.expect(&i.to_string(), &k, vec![Place { ip: [20, 0, 0, i as u8].into(), port: None }], None));
    }
    assert!(!d.expect("one more", &k, place(here(&s)), None));
    assert!(d.expect("0", &k, place(here(&s)), Some(Duration::from_millis(100))), "one of the sixteen again");
    d.send(here(&s), b"hello");
    assert!(s.recv_from(&mut [0; 9]).is_ok());
    tokio::time::sleep(Duration::from_millis(120)).await;
    d.send(here(&s), b"hello");
    assert!(s.recv_from(&mut [0; 9]).is_err(), "its time was over");
    assert!(d.expect("one more", &k, place(here(&s)), None), "and its place is free");
    d.forget("one more");
    d.send(here(&s), b"hello");
    assert!(s.recv_from(&mut [0; 9]).is_err() && d.who(here(&s).into()).is_empty());
}

#[test]
fn only_the_address_counts_while_the_port_changes() {
    let mut t = Table::default();
    let g = |port| Guest { key: "a".into(), words: keys(1), places: vec![Place { ip: [20, 1, 1, 1].into(), port }], until: None, heard: None };
    let now = Instant::now();
    let one = |t: &mut Table, a: &str| t.judge(a.parse().unwrap(), &[0x45; 30], now) == Verdict::Quic;
    t.guests = vec![g(Some(4000))];
    assert!(one(&mut t, "20.1.1.1:4000") && !one(&mut t, "20.1.1.1:4001"));
    t.guests = vec![g(None)];
    assert!(one(&mut t, "20.1.1.1:4001") && !one(&mut t, "20.1.1.2:4000") && !one(&mut t, "[::1]:4000"));
}

/// Many packets in one buffer, as Linux hands them over: any mixture, any length, and only QUIC's stay, whole and in order.
#[tokio::test]
async fn a_buffer_of_many_packets_is_sorted() {
    let (d, mut rx) = Door::open(&for_a_test()).unwrap();
    let from: SocketAddrV4 = "20.1.1.1:4000".parse().unwrap();
    d.expect("a", &keys(1), place(from), None);
    let mut dice = dice(3);
    for _ in 0..20_000 {
        let stride = 1 + dice.next() as usize % 80;
        let (mut b, mut want, mut words) = (Vec::new(), Vec::new(), 0);
        for _ in 0..dice.next() % 9 {
            let mut p = dice.bytes(stride);
            if stride == WORD && p[0] & 1 == 0 {
                p = keys(1).word(1).to_vec();
                words += 1;
            }
            b.extend(&p);
            want.extend(if p[0] & 0x40 != 0 { p } else { Vec::new() });
        }
        let last = { let n = dice.next() as usize % stride; dice.bytes(n) };
        b.extend(&last);
        want.extend(if last.first().map_or(false, |x| x & 0x40 != 0) { last } else { Vec::new() });
        let mut m = RecvMeta { addr: from.into(), len: b.len(), stride, ecn: None, dst_ip: None };
        assert_eq!(d.sort(&mut b, &mut m), !want.is_empty());
        assert_eq!(b[..m.len], want);
        assert_eq!(all(&mut rx).len(), words);
    }
    // what the system would never say does no harm either
    for (len, stride) in [(0, 0), (99, 0), (5, 9999)] {
        let mut m = RecvMeta { addr: from.into(), len, stride, ecn: None, dst_ip: None };
        d.sort(&mut [0x45; 20], &mut m);
        assert!(m.len <= 20);
    }
}

/// The one worker thread carries the call and the line too: a flood may hold it for 32 reads at a time, no longer.
#[tokio::test]
async fn a_flood_lets_the_others_have_their_turn() {
    let (d, _rx) = Door::open(&for_a_test()).unwrap();
    let s = UdpSocket::bind("127.0.0.1:0").unwrap();
    for _ in 0..200 {
        s.send_to(&[0x45; 40], d.local_addr().unwrap()).unwrap();
    }
    tokio::time::sleep(Duration::from_millis(50)).await;
    let mut turns = 0;
    std::future::poll_fn(|cx| {
        let before = d.dropped();
        let (mut b, mut m) = (vec![0u8; 65536], [RecvMeta::default()]); // one packet a read
        assert!(d.poll_recv(cx, &mut [IoSliceMut::new(&mut b)], &mut m).is_pending());
        assert!(d.dropped() - before <= 32, "{} in one turn", d.dropped() - before);
        turns += 1;
        // it comes back by itself, or this would wait for ever
        if d.dropped() < 200 { Poll::Pending } else { Poll::Ready(()) }
    })
    .await;
    assert!((7..=9).contains(&turns), "{turns}");
}

#[tokio::test]
async fn a_short_packet_goes_only_to_a_guest_and_the_next_one_goes_all_the_way() {
    let (d, _rx) = Door::open(&for_a_test()).unwrap();
    let s = UdpSocket::bind("127.0.0.1:0").unwrap();
    s.set_read_timeout(Some(Duration::from_millis(200))).unwrap();
    let full = s.ttl().unwrap();
    d.send_short(here(&s), b"no guest");
    assert!(s.recv_from(&mut [0; 9]).is_err());
    d.expect("a", &keys(1), place(here(&s)), None);
    d.send_short(here(&s), b"short");
    assert!(s.recv_from(&mut [0; 9]).is_ok());
    assert!(full > SHORT && d.raw.ttl().unwrap() == full, "QUIC's packets and the questions go out of the same socket");
}

/// Anybody can put the other end's address on a packet. Only a word, or what QUIC could open, says that it is there.
#[tokio::test]
async fn a_packet_with_quics_bit_is_not_the_other_end_heard() {
    let (d, _rx) = Door::open(&for_a_test()).unwrap();
    let f = UdpSocket::bind("127.0.0.1:0").unwrap();
    d.expect("a", &keys(1), place(here(&f)), Some(Duration::from_secs(5)));
    f.send_to(&[0x40; 30], d.local_addr().unwrap()).unwrap();
    assert_eq!(reads(&d).await.len(), 1, "QUIC gets it");
    assert_eq!(d.quiet("a"), None);
}

/// What the system says about packets that were sent before.
mod faults {
    use super::super::*;

    /// A socket whose reads bring what Windows says about packets that were sent before.
    #[derive(Debug)]
    struct Faulty(Mutex<Vec<io::Error>>);
    #[derive(Debug)]
    struct Ready;
    impl UdpPoller for Ready {
        fn poll_writable(self: Pin<&mut Self>, _: &mut Context) -> Poll<io::Result<()>> { Poll::Ready(Ok(())) }
    }
    impl AsyncUdpSocket for Faulty {
        fn create_io_poller(self: Arc<Self>) -> Pin<Box<dyn UdpPoller>> { Box::pin(Ready) }
        fn try_send(&self, _: &Transmit) -> io::Result<()> { Ok(()) }
        fn poll_recv(&self, _: &mut Context, _: &mut [IoSliceMut<'_>], _: &mut [RecvMeta]) -> Poll<io::Result<usize>> { lock(&self.0).pop().map_or(Poll::Pending, |e| Poll::Ready(Err(e))) }
        fn local_addr(&self) -> io::Result<SocketAddr> { Ok("127.0.0.1:1".parse().unwrap()) }
    }

    #[test]
    fn a_packet_that_a_router_ended_doesnt_end_the_socket() {
        let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
        let (events, _rx) = mpsc::channel(EVENTS);
        let faults = vec![io::Error::from_raw_os_error(10052), io::ErrorKind::ConnectionReset.into()];
        let d = Door { inner: Arc::new(Faulty(Mutex::new(faults))), raw: s, full: 64, table: Mutex::default(), events, faults: AtomicU32::new(0) };
        let mut b = [0; 2000];
        let (mut bufs, mut meta) = ([IoSliceMut::new(&mut b)], [RecvMeta::default()]);
        let r = d.poll_recv(&mut Context::from_waker(std::task::Waker::noop()), &mut bufs, &mut meta);
        assert!(matches!(r, Poll::Pending), "{r:?}");
    }

    /// Passed over for ever, an error that stays would keep a processor busy and the program none the wiser.
    #[test]
    fn an_error_that_stays_ends_the_socket_and_many_with_pauses_dont() {
        let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
        let (events, _rx) = mpsc::channel(EVENTS);
        let inner = Arc::new(Faulty(Mutex::default()));
        let d = Door { inner: inner.clone(), raw: s, full: 64, table: Mutex::default(), events, faults: AtomicU32::new(0) };
        let fill = |n| *lock(&inner.0) = (0..n).map(|i| if i % 2 == 0 { io::Error::from_raw_os_error(10052) } else { io::ErrorKind::ConnectionReset.into() }).collect();
        let read = || {
            let mut b = [0; 2000];
            let (mut bufs, mut meta) = ([IoSliceMut::new(&mut b)], [RecvMeta::default()]);
            match d.poll_recv(&mut Context::from_waker(std::task::Waker::noop()), &mut bufs, &mut meta) {
                Poll::Ready(r) => Some(r.map_err(|e| e.kind())),
                Poll::Pending => None,
            }
        };
        for _ in 0..5 {
            fill(FAULTS - 1);
            assert!((0..100).all(|_| read().is_none()), "errors with an empty read after them");
            assert!(lock(&inner.0).is_empty());
        }
        fill(5 * FAULTS);
        let r = (0..1000).find_map(|_| read());
        assert_eq!(r, Some(Err(io::ErrorKind::Other)), "by no name that QUIC passes over");
        assert_eq!(lock(&inner.0).len() as u32, 4 * FAULTS - 1);
    }
}
