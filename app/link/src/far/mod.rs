//! The direct line from away: the device and the app at home find each other through BitTorrent's public lookup network
//! and then speak to each other alone, over QUIC, with no server and no opened port (docs/reports/own-road.md on the branch own-road; what is
//! built, and the test of each guard: docs/reports/far-road.md). The link of remote.rs runs inside it unchanged.
//!
//! It is switched off. Every socket of this road is opened by `gate::Door` or `lookup::Lookup`, both ask for an
//! `Allowed`, and nothing but `allowed()` makes one, which gives none while `FAR` is false.
/// What the lab prints about a run; nothing in a program.
macro_rules! say {
    ($($a:tt)*) => {
        #[cfg(test)]
        if std::env::var_os("FAR_LAB").is_some() {
            println!("{:.3} {}", std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_secs_f64() % 1000.0, format!($($a)*));
        }
    };
}

pub mod book;
pub mod device;
pub mod gate;
pub mod home;
pub mod lookup;
pub mod many;
#[cfg(feature = "away-test")]
pub mod once;
pub mod pipe;
pub mod port;
pub mod question;
pub mod quic;
pub mod record;
pub mod tries;

/// The debug build for the first test from away (once.rs, ../lib.rs).
pub const AWAY_TEST: bool = cfg!(feature = "away-test");
/// Each system is switched on by itself. Each stays false until the security review is through, that system's own line has
/// been tried, and the owner says yes.
pub const LINUX: bool = false;
pub const WINDOWS: bool = false;
pub const MACOS: bool = false;
pub const FAR: bool = AWAY_TEST || (cfg!(target_os = "linux") && LINUX) || (cfg!(target_os = "windows") && WINDOWS) || (cfg!(target_os = "macos") && MACOS);

/// The right to open this road's sockets.
#[derive(Clone, Debug)]
pub struct Allowed(());

pub fn allowed() -> Option<Allowed> {
    #[cfg(test)]
    if ON_HERE.get() {
        return Some(for_a_test());
    }
    FAR.then_some(Allowed(()))
}
#[cfg(test)]
thread_local! {
    /// A test turns the road on for its own thread, to try what the rest of the program does with it.
    pub(crate) static ON_HERE: std::cell::Cell<bool> = const { std::cell::Cell::new(false) };
}

/// The tests' own, in no program: `cfg(test)` is only ever set for the test build.
#[cfg(test)]
pub(crate) fn for_a_test() -> Allowed { Allowed(()) }

fn lock<T>(m: &std::sync::Mutex<T>) -> std::sync::MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

pub(crate) fn random<const N: usize>() -> std::io::Result<[u8; N]> {
    use ring::rand::SecureRandom;
    let mut b = [0; N];
    ring::rand::SystemRandom::new().fill(&mut b).map_err(|_| std::io::Error::other("no random numbers"))?;
    Ok(b)
}

/// Unix s.
pub(crate) fn clock() -> i64 {
    let s = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64);
    #[cfg(any(test, feature = "away-test"))]
    let s = s + std::env::var("FAR_CLOCK").ok().and_then(|v| v.parse::<i64>().ok()).unwrap_or(0);
    s
}

/// One end's clock. A test may set it wrong, for one end alone.
#[derive(Clone)]
pub struct Clock(#[cfg(test)] pub(crate) std::sync::Arc<std::sync::atomic::AtomicI64>);
impl Clock {
    pub fn new() -> Clock {
        Clock(
            #[cfg(test)]
            std::sync::Arc::new(SKEW.get().into()),
        )
    }
    pub fn now(&self) -> i64 {
        #[cfg(test)]
        return clock() + self.0.load(std::sync::atomic::Ordering::SeqCst);
        #[cfg(not(test))]
        clock()
    }
}
#[cfg(test)]
thread_local! {
    /// How wrong the clock of the next end is that this thread starts, in s.
    pub(crate) static SKEW: std::cell::Cell<i64> = const { std::cell::Cell::new(0) };
}

/// A day in s. The notes have a new place every day, UTC (record.rs).
pub const DAY: i64 = 86_400;
pub fn day(s: i64) -> i64 { s.div_euclid(DAY) }

/// An address on the open internet that a line may go to. A note may name no other, so that a paired device can't make
/// the computer at home send into its own network, and no port below 1024, where other people's services are.
pub fn outside(a: std::net::SocketAddrV4) -> bool {
    let (i, o) = (a.ip(), a.ip().octets());
    let shared = o[0] == 100 && (64..128).contains(&o[1]);
    let odd = o[0] == 0 || o[0] >= 224 || (o[0] == 192 && o[1] == 0 && o[2] == 0) || (o[0] == 198 && (18..20).contains(&o[1]));
    let here = i.is_loopback() && !cfg!(test); // the tests run on this computer alone
    a.port() >= 1024 && !(i.is_private() || here || i.is_link_local() || i.is_documentation() || shared || odd)
}

#[cfg(test)]
#[path = "far_tests.rs"]
pub(crate) mod tests;
#[cfg(test)]
#[path = "lab.rs"]
mod lab;
#[cfg(test)]
fn far_tests_dice(seed: u64) -> tests::Dice { tests::Dice(seed) }
