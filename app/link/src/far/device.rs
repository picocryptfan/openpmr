//! The device's end: it calls the computer at home, and has a line or knows why not within 40 s.
use super::book::{Book, HOMES};
use super::lookup::Lookup;
use super::many::{self, Hit};
use super::port::{expect, places, Got, Meet, Port};
use super::record::{Keys, Note, Say, Side, Way};
use super::{clock, gate, gate::Place, lock, outside, pipe, quic, Allowed};
use crate::remote::Own;
use std::net::{Ipv4Addr, SocketAddr, SocketAddrV4, TcpStream};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{channel, sync_channel, Receiver, RecvTimeoutError, SyncSender};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use tokio::sync::mpsc;
use tokio::task::JoinSet;

/// Why there is no line. The words for the person belong to the page.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum No {
    /// This device has no such home, or its file can't be read or written.
    Pair,
    /// No lookup node answered.
    Lookup,
    /// The home's last word.
    Said(Say),
    /// The home was not heard of, or no way in was found.
    Line,
    /// Ended from here.
    Stopped,
}

/// A line: the socket for `Remote::over`. It ends when that socket closes, or when this is dropped.
pub struct Line {
    pub tcp: Option<TcpStream>,
    pub home: SocketAddr,
    rt: Option<tokio::runtime::Runtime>,
    /// Ends when the line's own task has.
    done: Receiver<()>,
}
impl Line {
    /// The socket is closed: a moment for what is still on its way to the home, the end of the line with it.
    pub fn over(self) { let _ = self.done.recv_timeout(Duration::from_millis(1500)); }
}
impl Drop for Line {
    // a runtime dropped as it is, inside another one, is a panic
    fn drop(&mut self) { self.rt.take().into_iter().for_each(|r| r.shutdown_background()) }
}

const NODES: usize = 16;
const NOWHERE: SocketAddrV4 = SocketAddrV4::new(Ipv4Addr::UNSPECIFIED, 0);
/// How long a call is tried when the port changes and the home has to search for one.
const LONG: Duration = Duration::from_secs(60);
/// No word from the home this long after the call was left: it goes out again, after a new search for its place.
const AGAIN: Duration = Duration::from_secs(12);
/// Lookup nodes that were asked and all kept silent for so long, and then one answers: the network has just come back.
const SILENT: Duration = Duration::from_secs(4);
/// So many nodes start the lookup library while the meeting nodes are known. It asks all it was started with again in every
/// walk until it knows as many others, and each costs about 1 kB.
const FIRST: usize = 16;

/// Calls the home with this pin. `wait`: how long the device keeps silent towards the home's address (none but in a test).
pub fn call(ok: &Allowed, dir: &Path, pin: &str, own: &Own, wait: Duration) -> Result<Line, No> { call_until(ok, dir, pin, own, wait, &AtomicBool::new(false)) }

/// How long a call lasts at the most.
pub fn longest() -> Duration { if many::on() { LONG } else { super::home::CALL } }

/// The same, until `stop` is set: then every socket of it is closed when this returns.
pub fn call_until(ok: &Allowed, dir: &Path, pin: &str, own: &Own, wait: Duration, stop: &AtomicBool) -> Result<Line, No> {
    let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).thread_name("far-line").enable_all().build().map_err(|_| No::Line)?;
    let (tx, rx) = sync_channel(1);
    let (ok, book, pin, own) = (ok.clone(), Book::load(dir, HOMES).map_err(|_| No::Pair)?, pin.to_string(), own.clone());
    let many = many::on();
    let (end, done) = channel::<()>();
    rt.spawn(async move {
        let _end = end;
        run(ok, book, pin, own, (wait, many), tx).await
    });
    match until(&rx, stop) {
        Ok((tcp, home)) => Ok(Line { tcp: Some(tcp), home, rt: Some(rt), done }),
        Err(No::Stopped) => {
            rt.shutdown_timeout(Duration::from_millis(500));
            Err(No::Stopped)
        }
        Err(no) => {
            rt.shutdown_background();
            Err(no)
        }
    }
}

fn until<T>(rx: &Receiver<Result<T, No>>, stop: &AtomicBool) -> Result<T, No> {
    loop {
        if stop.load(Ordering::SeqCst) {
            return Err(No::Stopped);
        }
        match rx.recv_timeout(Duration::from_millis(20)) {
            Ok(r) => return r,
            Err(RecvTimeoutError::Timeout) => {}
            Err(RecvTimeoutError::Disconnected) => return Err(No::Line),
        }
    }
}

/// Pairs over the line from away with a one-time text (once.rs), as `me`. When this returns Ok, the home's own secret for
/// this device is on disk, and `call_until` finds the home with it.
#[cfg(feature = "away-test")]
pub fn once_until(ok: &Allowed, dir: &Path, text: &super::once::Text, me: &str, own: &Own, stop: &AtomicBool) -> Result<(), No> {
    use super::once;
    if text.search {
        many::ASKED.store(true, Ordering::Relaxed);
    }
    let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).thread_name("far-once").enable_all().build().map_err(|_| No::Line)?;
    let (tx, rx) = sync_channel(1);
    let mut book = Book::load(dir, HOMES).map_err(|_| No::Pair)?;
    book.put(text.pair()).map_err(|_| No::Pair)?;
    let (ok, dir, text, me, own, many) = (ok.clone(), dir.to_path_buf(), text.clone(), me.to_string(), own.clone(), many::on());
    rt.spawn(async move {
        let how = How { wait: Duration::ZERO, many, once: Some(text.clone()) };
        let r = match find(&ok, book, once::KEY, &crate::remote::hex(&text.home), &own, how).await {
            Ok((port, _, c, mut send, mut recv)) => {
                let r = once::join(&dir, &text, &me, &mut send, &mut recv).await;
                let _ = send.finish();
                c.close(0u32.into(), b"");
                let _ = tokio::time::timeout(Duration::from_secs(1), port.end.wait_idle()).await;
                r
            }
            Err(no) => Err(no),
        };
        let _ = tx.send(r);
    });
    let r = until(&rx, stop);
    rt.shutdown_timeout(Duration::from_millis(500));
    r
}

struct How {
    wait: Duration,
    many: bool,
    #[cfg(feature = "away-test")]
    once: Option<super::once::Text>,
}

enum News {
    Port(Got),
    Ready(Option<Arc<Lookup>>),
    /// The nodes nearest to the place of the calls, and to that of the home's note.
    Near(Vec<SocketAddrV4>),
    Watch(Vec<SocketAddrV4>),
    Note(Option<(i64, Vec<u8>)>),
    Left(bool),
    /// One of the many sockets heard the home.
    Hit(Hit),
    Greeted(u32, SocketAddrV4, Option<(quinn::Connection, quinn::SendStream, quinn::RecvStream)>),
}

type Told = SyncSender<Result<(TcpStream, SocketAddr), No>>;

async fn run(ok: Allowed, book: Book, pin: String, own: Own, (wait, many): (Duration, bool), tell: Told) {
    let how = How {
        wait,
        many,
        #[cfg(feature = "away-test")]
        once: None,
    };
    let r = find(&ok, book, &pin, &pin, &own, how).await;
    let (port, book, c, send, recv) = match r {
        Ok(l) => l,
        Err(no) => return drop(tell.send(Err(no))),
    };
    let home = c.remote_address();
    match pipe::halves().await {
        Ok((link, tcp)) => {
            if tell.send(Ok((link, home))).is_ok() {
                tokio::select! {
                    _ = pipe::carry(&c, send, recv, tcp, || port.door.quiet(&pin)) => {}
                    _ = told(&c, &book, &pin) => {}
                }
            }
        }
        Err(_) => drop(tell.send(Err(No::Line))),
    }
    c.close(0u32.into(), b"");
    let _ = lock(&book).set(&pin, |p| p.last_s = clock());
    // the last word goes out before the socket closes
    let _ = tokio::time::timeout(Duration::from_secs(1), port.end.wait_idle()).await;
}

/// What the home says about where to meet next, for as long as the line stands.
async fn told(c: &quinn::Connection, book: &Mutex<Book>, pin: &str) {
    while let Ok(mut s) = c.accept_uni().await {
        let Ok(b) = s.read_to_end(6 * super::port::MEET).await else { continue };
        let l: Vec<SocketAddrV4> = b.chunks_exact(6).map(|x| SocketAddrV4::new(Ipv4Addr::new(x[0], x[1], x[2], x[3]), u16::from_be_bytes([x[4], x[5]]))).filter(|a| outside(*a)).collect();
        if l.len() >= 3 {
            let _ = lock(book).set(pin, |p| p.meet = l);
        }
    }
}

type Found = (Port, Mutex<Book>, quinn::Connection, quinn::SendStream, quinn::RecvStream);

/// `pin`: the pair's name in the book. `shows`: the pin that the home must show.
async fn find(ok: &Allowed, mut book: Book, pin: &str, shows: &str, own: &Own, how: How) -> Result<Found, No> {
    let (wait, many) = (how.wait, how.many);
    let p = book.get(pin).cloned().ok_or(No::Pair)?;
    let want: [u8; 32] = crate::remote::unhex(shows).and_then(|b| b.try_into().ok()).ok_or(No::Pair)?;
    let (mine, theirs) = (Arc::new(Keys::of(&p.secret, Side::Device)), Arc::new(Keys::of(&p.secret, Side::Home)));
    let (tx, mut rx) = mpsc::channel::<News>(64);
    let (ptx, mut prx) = mpsc::channel::<Got>(64);
    let mut greeting = None;
    let mut open = |s: std::net::UdpSocket, no: u32| {
        Port::open(s, no, ptx.clone(), |d| {
            let (e, c) = quic::away(ok, d, own, want)?;
            greeting = Some(c);
            Ok(e)
        })
        .and_then(|p| Ok((p, greeting.take().ok_or(std::io::ErrorKind::Other)?)))
    };
    let Ok((port, greeting)) = gate::socket(ok, None).and_then(|s| open(s, 0)) else { return Err(No::Line) };
    // the many: their sockets, where they speak to, and those that heard the home
    let (htx, mut hrx) = mpsc::channel::<Hit>(4);
    let mut socks: Option<JoinSet<()>> = None;
    let mut hits: Vec<Port> = Vec::new();
    // whether the home's router takes strangers' packets for itself, once that was asked
    let router = Arc::new(tokio::sync::watch::channel(None::<bool>).0);
    let aim = tokio::sync::watch::channel(p.last.unwrap_or(NOWHERE)).0;
    let mut jobs: JoinSet<()> = JoinSet::new();
    {
        let tx = tx.clone();
        jobs.spawn(async move {
            while let Some(g) = prx.recv().await {
                if tx.send(News::Port(g)).await.is_err() {
                    return;
                }
            }
        });
    }
    let (public, call_place, home_place) = (theirs.public(), mine.place(), theirs.place());
    {
        let tx = tx.clone();
        jobs.spawn(async move {
            while let Some(h) = hrx.recv().await {
                if tx.send(News::Hit(h)).await.is_err() {
                    return;
                }
            }
        });
    }
    // where the home was last, and where its note says it is
    let mut homes: Vec<Place> = p.last.iter().map(|a| Place { ip: *a.ip(), port: Some(a.port()) }).collect();
    let mut knock: Vec<SocketAddrV4> = p.last.into_iter().collect();
    expect(&port, pin, &theirs, homes.clone(), None);
    let mut first: Vec<SocketAddrV4> = Vec::new();
    p.meet.iter().chain(book.known()).for_each(|a| if !first.contains(a) { first.push(*a) });
    // what the library does for this call, and its news: both end when it is started anew
    let mut walks: JoinSet<()> = JoinSet::new();
    let (mut ltx, mut lrx) = mpsc::channel::<News>(64);
    let start = |walks: &mut JoinSet<()>, ltx: &mpsc::Sender<News>, most: usize| {
        let (ok, tx, l) = (ok.clone(), ltx.clone(), first[..first.len().min(most)].to_vec());
        walks.spawn(async move { drop(tx.send(News::Ready(Lookup::start(&ok, &l).await.ok().map(Arc::new))).await) });
    };
    let known = p.meet.len() >= 3;
    start(&mut walks, &ltx, if known { FIRST } else { usize::MAX });
    let (mut meet, mut watch) = (Meet::new(p.meet.clone()), Meet::default());
    meet.nodes.iter().for_each(|n| port.ask(*n, &home_place, p.heard));
    let (mut look, mut answers): (Option<Arc<Lookup>>, usize) = (None, 0);
    let (mut walking, mut walked, mut leaving, mut left): (bool, bool, bool, Option<Way>) = (false, false, false, None);
    let (mut fetching, mut rung, mut fetched): (bool, bool, Option<Instant>) = (false, true, None);
    let mut heard = p.heard;
    // whether this call has read the home's note: an earlier one may have, and ended before it had a line
    let mut read = false;
    let mut watching = false;
    // since when nodes have been asked and none has answered; whether the library was started with all nodes, and anew
    let (mut mute, mut wide, mut back): (Option<Instant>, bool, bool) = (known.then(Instant::now), !known, false);
    let mut number = 0;
    let mut greeted: Vec<(u32, SocketAddrV4)> = Vec::new();
    let greet = |jobs: &mut JoinSet<()>, no: u32, e: &quinn::Endpoint, c: quinn::ClientConfig, from: SocketAddrV4| {
        let (e, tx) = (e.clone(), tx.clone());
        jobs.spawn(async move {
            let r = async {
                let c = quic::greet(&e, &c, from.into()).await.ok()?;
                let (s, r) = c.open_bi().await.ok()?;
                Some((c, s, r))
            };
            let _ = tx.send(News::Greeted(no, from, r.await)).await;
        });
    };
    // when the call was last left, while no word has come
    let mut unheard: Option<Instant> = None;
    let mut spoken = false;
    let mut began = Instant::now();
    let mut asked = began;
    let mut tick = tokio::time::interval(super::home::WORD_EVERY);
    tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    loop {
        let news = tokio::select! {
            n = rx.recv() => n,
            n = lrx.recv() => n,
            _ = tick.tick() => None,
        };
        let mut old = began.elapsed();
        let silent = mute.map_or(false, |t| t.elapsed() >= SILENT);
        let answer = matches!(news, Some(News::Port(Got::Answer { .. })));
        // The network was away and is back. What the library was asked meanwhile it asked nobody, and it would wait for that
        // to run out: it starts anew, once, and the call with it. Before that, with not one answer yet, the nodes known best
        // may be gone for good: then it starts with all there are.
        if silent && !spoken && (if answer { !back } else { !wide && answers == 0 }) {
            say!("{}", if answer { "the network is back" } else { "nobody answers: all nodes" });
            (walks, look) = (JoinSet::new(), None);
            (ltx, lrx) = mpsc::channel(64);
            start(&mut walks, &ltx, if answer && known { FIRST } else { usize::MAX });
            (walking, walked, leaving, left) = (false, false, false, None);
            (fetching, rung, fetched, watching, unheard) = (false, true, None, false, None);
            wide = true;
            if answer {
                (back, began, old) = (true, Instant::now(), Duration::ZERO);
            }
        }
        if answer {
            mute = None;
        }
        match news {
            Some(News::Port(Got::Answer { from, a, .. })) => {
                say!("{from} answers {a:?}");
                answers += 1;
                port.heard(from, &a);
                rung |= a.note.map_or(false, |n| n > heard);
            }
            // the home speaks from here: greet it there
            Some(News::Port(Got::Word { no: 0, from, .. })) => {
                say!("word from {from}");
                spoken = true;
                if !greeted.contains(&(0, from)) && greeted.len() < 4 {
                    greeted.push((0, from));
                    greet(&mut jobs, 0, &port.end, greeting.clone(), from);
                }
            }
            // that socket goes to QUIC. The home is told at once, so that it stops trying
            Some(News::Hit(Hit(s, from))) => {
                spoken = true;
                let no = hits.len() as u32 + 1;
                say!("hit {no} from {from}");
                if let Some((q, c)) = (hits.len() < 4).then(|| open(s, no).ok()).flatten() {
                    expect(&q, pin, &theirs, vec![Place { ip: *from.ip(), port: Some(from.port()) }], None);
                    q.door.send(from, &mine.word(number));
                    greet(&mut jobs, no, &q.end, c, from);
                    hits.push(q);
                }
            }
            Some(News::Port(Got::Word { .. })) => {}
            Some(News::Greeted(no, from, None)) => {
                say!("no greeting at {from}");
                greeted.retain(|a| *a != (no, from));
            }
            Some(News::Greeted(no, from, Some((c, s, r)))) => {
                let port = hits.into_iter().find(|p| p.no == no).unwrap_or(port);
                expect(&port, pin, &theirs, vec![Place { ip: *from.ip(), port: Some(from.port()) }], None);
                let _ = book.set(pin, |p| (p.last, p.last_s) = (Some(from), clock()));
                if let Some(l) = &look {
                    if let Ok(l) = tokio::time::timeout(Duration::from_millis(200), l.known()).await {
                        let _ = book.keep_known(l);
                    }
                }
                return Ok((port, Mutex::new(book), c, s, r));
            }
            Some(News::Ready(l)) => {
                if l.is_none() {
                    return Err(No::Lookup);
                }
                look = l;
            }
            // a walk that found nobody says nothing about the nodes known before it
            Some(News::Watch(l)) => {
                if !l.is_empty() {
                    watch = Meet::new(l.into_iter().take(super::port::MEET).collect());
                }
            }
            Some(News::Near(l)) if l.is_empty() => {
                say!("near 0");
                walked = true;
            }
            Some(News::Near(l)) => {
                say!("near {}", l.len());
                walked = true;
                mute.get_or_insert_with(Instant::now);
                l.iter().take(NODES).for_each(|n| port.ask(*n, &home_place, heard));
                meet = Meet::new(l);
            }
            Some(News::Note(found)) => {
                say!("note {:?}", found.as_ref().map(|f| f.0));
                (fetching, fetched) = (false, Some(Instant::now()));
                if let Some((n, note)) = found.and_then(|(n, v)| Some((n, theirs.open(&v, n)?))).filter(|(_, x)| x.say != Say::Call) {
                    // the same one again is the home's word still: only its place is taken from it
                    let same = !read && n == heard && note.say == Say::Here;
                    if same || book.counts(pin, n).map_err(|_| No::Pair)? {
                        (heard, read) = (n, true);
                        if note.say != Say::Here {
                            return Err(No::Said(note.say));
                        }
                        homes.extend(places(&note.ways));
                        say!("home at {:?}", note.ways);
                        homes = homes.split_off(homes.len().saturating_sub(3));
                        knock.extend(note.ways.iter().flat_map(|w| w.places()));
                        knock = knock.split_off(knock.len().saturating_sub(super::record::PORTS));
                        // a home whose port changes too can't be reached by the many
                        let steady = note.ways.iter().find(|w| w.kept).and_then(|w| w.places().next());
                        // a line since that note may have shown a newer port
                        if !same || n > p.last_s || aim.borrow().ip().is_unspecified() {
                            aim.send_replace(steady.unwrap_or(NOWHERE));
                        }
                        if steady.is_none() {
                            socks = None;
                        }
                        expect(&port, pin, &theirs, homes.clone(), None);
                    }
                }
            }
            Some(News::Left(good)) => {
                say!("call left {good}");
                leaving = false;
                if !good {
                    left = None;
                } else {
                    unheard = Some(Instant::now());
                }
            }
            None => {
                if old >= if socks.is_some() { LONG } else { super::home::CALL } {
                    return Err(if answers == 0 { No::Lookup } else { No::Line });
                }
                if old >= wait {
                    let w = mine.word(number.max(p.sent));
                    // Until it is known that this end's port stays, or that the home's router keeps no port for strangers,
                    // a full word could take the home's port away, and with it every search of the home's (many.rs).
                    let short = many && match port.way() {
                        Some(w) => !w.kept && !aim.borrow().ip().is_unspecified() && *router.borrow() != Some(false),
                        None => old < Duration::from_secs(2),
                    };
                    knock.iter().for_each(|a| if short { port.door.send_short(*a, &w) } else { port.door.send(*a, &w) });
                }
                // the call is out, and this end's port changes: the home needs many to find one
                let changes = left.as_ref().map_or(false, |w| !w.kept);
                if many && socks.is_none() && !leaving && changes && old >= wait && !aim.borrow().ip().is_unspecified() {
                    say!("many ports to {}", *aim.borrow());
                    let (ok2, home, word, router2) = (ok.clone(), *aim.borrow(), mine.word(number), router.clone());
                    jobs.spawn(async move {
                        let yes = many::answers_itself(&ok2, home, &word).await;
                        say!("the home's router answers itself: {yes}");
                        router2.send_replace(Some(yes));
                    });
                    socks = Some(many::open(ok, aim.subscribe(), mine.word(number), &theirs, htx.clone(), &router));
                }
                // one node after the other, for the home's newer note: it may take a new port in the middle of a call
                if asked.elapsed() >= Duration::from_millis(500) {
                    asked = Instant::now();
                    if let Some(n) = watch.next().or_else(|| meet.next()) {
                        port.ask(n, &home_place, heard);
                        mute.get_or_insert_with(Instant::now);
                    }
                }
            }
        }
        let Some(l) = &look else { continue };
        if !walking && (p.meet.len() < 3 || (answers < 3 && old >= Duration::from_secs(3))) {
            walking = true;
            let (l, tx) = (l.clone(), ltx.clone());
            walks.spawn(async move { drop(tx.send(News::Near(l.near(call_place).await)).await) });
        }
        // The nodes that ring when the home has a new note: a walk more, so only for a call that lasts. Where the home
        // searches it keeps its port, and most of its searches end sooner.
        let searched = many && left.as_ref().map_or(true, |w| !w.kept);
        if !watching && !spoken && old >= if searched { AGAIN } else { SILENT } {
            watching = true;
            let (l, tx) = (l.clone(), ltx.clone());
            walks.spawn(async move { drop(tx.send(News::Watch(l.near(home_place).await)).await) });
        }
        // the home's note: at once, then whenever a node says there is a newer one, and every 10 s in any case
        if !fetching && fetched.map_or(true, |t| t.elapsed() >= Duration::from_secs(if rung { 1 } else { 10 })) {
            (fetching, rung) = (true, false);
            let (l, tx) = (l.clone(), ltx.clone());
            walks.spawn(async move { drop(tx.send(News::Note(if read { l.newer(&public, heard).await } else { l.latest(&public, heard).await })).await) });
        }
        let anew = !spoken && unheard.map_or(false, |t| t.elapsed() >= AGAIN);
        if let Some(mut w) = port.way().filter(|w| !leaving && (walked || !walking) && (anew || left.as_ref().map_or(true, |o| o.ip != w.ip || (w.kept && o != w)))) {
            unheard = None;
            number = book.next(pin, clock(), 0).map_err(|_| No::Pair)?;
            // the home tells a call that goes out again from a new one by a port that both name
            if let Some(o) = left.as_ref().filter(|o| o.ip == w.ip && !o.kept && !w.kept) {
                w.ports.retain(|p| *p != o.ports[0]);
                w.ports.insert(0, o.ports[0]);
                w.ports.truncate(super::record::PORTS);
            }
            let note = Note { say: Say::Call, ways: vec![w.clone()] };
            #[cfg(feature = "away-test")]
            let sealed = match (&how.once, crate::remote::unhex(&own.pin()).and_then(|b| b.try_into().ok())) {
                (Some(t), Some(cert)) => t.seal_call(&mine, &note, &cert, number),
                _ => mine.seal(&note, number),
            };
            #[cfg(not(feature = "away-test"))]
            let sealed = mine.seal(&note, number);
            let b = sealed.map_err(|_| No::Line)?;
            (leaving, left) = (true, Some(w));
            let (l, tx, k, n) = (l.clone(), ltx.clone(), mine.clone(), number);
            walks.spawn(async move {
                if anew {
                    let _ = tx.send(News::Near(l.near(call_place).await)).await;
                }
                drop(tx.send(News::Left(l.leave(&k, &b, n).await.is_ok())).await)
            });
        }
    }
}
