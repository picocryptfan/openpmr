// What the connector's build brings in, read from the lock file: nothing of a window, and no system library that
// docs/reports/remote-link.md ("For Dashboard") doesn't name.
use std::collections::{BTreeSet, HashMap};

/// Every package that the package `name` needs on any system, its tests' and build scripts' included.
fn needs(name: &str) -> BTreeSet<String> {
    let lock = std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"), "/../Cargo.lock")).unwrap();
    let mut deps: HashMap<&str, BTreeSet<&str>> = HashMap::new();
    for package in lock.split("[[package]]").skip(1) {
        let name = package.lines().find_map(|l| l.strip_prefix("name = ")).unwrap().trim_matches('"');
        // two versions of a crate count as one: a name too many is the safe side
        let own = package.lines().filter_map(|l| l.strip_prefix(" \"")).map(|l| l.split(['"', ' ']).next().unwrap());
        deps.entry(name).or_default().extend(own);
    }
    let (mut all, mut next) = (BTreeSet::new(), vec![name]);
    while let Some(n) = next.pop() {
        if all.insert(n.to_string()) {
            next.extend(&deps[n]);
        }
    }
    all
}

const WINDOW: [&str; 8] = ["tauri", "wry", "tao", "webkit", "gtk", "gdk", "soup", "javascriptcore"];
fn of_a_window(all: &BTreeSet<String>) -> Vec<&String> { all.iter().filter(|n| WINDOW.iter().any(|w| n.starts_with(w))).collect() }

#[test]
fn the_connector_needs_no_window() {
    assert!(of_a_window(&needs("openpmr")).len() > 10, "the app has them, so this test would see them");
    for name in ["openpmr-connector", "openpmr-link"] {
        assert_eq!(of_a_window(&needs(name)), Vec::<&String>::new(), "{name}");
    }
}

#[test]
fn every_library_outside_rust_is_known() {
    let all = needs("openpmr-connector");
    assert!(["serialport", "rustls", "opus"].iter().all(|n| all.contains(*n)), "the lock file was read");
    let outside: Vec<&str> = all.iter().filter(|n| n.ends_with("-sys")).map(|n| n.as_str()).collect();
    assert_eq!(outside, OUTSIDE);
}
/// Linux: libudev (systemd's), and Opus, which its crate builds from its own C. js-sys is a part of web browsers:
/// only a build for one takes it (getrandom's, for the lookup library), never ours. The rest are parts of macOS and Windows.
const OUTSIDE: [&str; 6] = ["core-foundation-sys", "io-kit-sys", "js-sys", "libudev-sys", "opusic-sys", "windows-sys"];
