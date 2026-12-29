// The first test from away (far/once.rs), as its command at home (../../connector/src/away_home.rs) needs it. Only in a
// build with the feature `away-test`.
use super::*;
use crate::far::home::Round;
use crate::far::once::{Fate, Once};
use std::time::Duration;

impl Remotes {
    fn far<T>(&self, f: impl FnOnce(&Server, &crate::far::home::Home) -> T) -> Result<T, String> {
        let g = lock(&self.server);
        let s = g.as_ref().ok_or("sharing is off")?;
        let h = lock(&s.sh.far);
        Ok(f(s, h.as_ref().ok_or("the line from away could not start")?))
    }
    /// A one-time text. The device that brings it back may listen, tune and stop, and nothing more, as every device.
    pub fn once(&self) -> Result<Arc<Once>, String> {
        self.far(|s, h| {
            let sh = Arc::downgrade(&s.sh);
            let adopt = move |key: &str, name: &str, p: crate::far::book::Pair| {
                let sh = sh.upgrade().filter(|sh| !sh.stop.load(Ordering::Relaxed)).ok_or(io::ErrorKind::NotConnected)?;
                {
                    let mut st = lock(&sh.store);
                    let name = st.free_name(key, &clean_name(name));
                    st.add(Paired { key_hash: key.into(), name, level: Level::Tune, paired_s: (sh.cfg.wall)(), seen_s: 0, cut: false })?;
                }
                // the store is let go first: a press takes the two in another order
                let h = lock(&sh.far);
                h.as_ref().ok_or(io::ErrorKind::NotConnected)?.adopt(p)
            };
            h.once(Arc::new(adopt)).map_err(|e| e.to_string())
        })?
    }
    /// The line of a device from away: how long there and back, whether its port was searched for, and what came of the
    /// tick round a VPN.
    pub fn line(&self, who: &str) -> Option<(Duration, bool, Option<Round>)> { self.far(|_, h| h.line(who).map(|(t, s)| (t, s, h.round(who)))).ok()? }
    /// What came of that tick for the text itself.
    pub fn once_round(&self) -> Option<Round> { self.far(|_, h| h.round(crate::far::once::KEY)).ok()? }
    /// The program ends: the text dies, and its last word gets a moment.
    pub fn once_over(&self, o: &Once) {
        let was = o.fate();
        o.end();
        if was != Some(Fate::Used) {
            std::thread::sleep(Duration::from_secs(4));
        }
    }
}
