//! What the program takes from the repository as it is built: the commit, which --version says and pack.sh compares.
use std::process::Command;

/// What the program is made of. pack.sh has the same list.
const MADE_OF: [&str; 6] = ["app/connector/src", "app/connector/build.rs", "app/connector/Cargo.toml", "app/link", "app/Cargo.toml", "app/Cargo.lock"];

fn git(words: &[&str]) -> Option<String> {
    let o = Command::new("git").args(["-C", "../.."]).args(words).output().ok().filter(|o| o.status.success())?;
    Some(String::from_utf8_lossy(&o.stdout).trim().to_string())
}

fn main() {
    for f in MADE_OF {
        println!("cargo:rerun-if-changed=../../{f}");
    }
    if let Some(log) = git(&["rev-parse", "--path-format=absolute", "--git-path", "logs/HEAD"]) {
        println!("cargo:rerun-if-changed={log}"); // each commit and checkout
    }
    let mut from = git(&["rev-parse", "HEAD"]).unwrap_or_else(|| "a commit that is not known".into());
    let mut status = vec!["status", "--porcelain", "--"];
    status.extend(MADE_OF);
    if git(&status).map_or(false, |s| !s.is_empty()) {
        from += ", with changes";
    }
    println!("cargo:rustc-env=OPENPMR_COMMIT={from}");
}
