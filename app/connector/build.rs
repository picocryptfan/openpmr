//! What the program takes from the repository as it is built: the maker's releases it knows (web/stockimage.js) and the
//! commit, which --version says and pack.sh compares.
use std::{env, fs, path::Path, process::Command};

/// What the program is made of. pack.sh has the same list.
const MADE_OF: [&str; 7] = ["app/connector/src", "app/connector/build.rs", "app/connector/Cargo.toml", "app/link", "app/Cargo.toml", "app/Cargo.lock", "web/stockimage.js"];

fn git(words: &[&str]) -> Option<String> {
    let o = Command::new("git").args(["-C", "../.."]).args(words).output().ok().filter(|o| o.status.success())?;
    Some(String::from_utf8_lossy(&o.stdout).trim().to_string())
}

fn main() {
    for f in MADE_OF {
        println!("cargo:rerun-if-changed=../../{f}");
    }
    // the maker's releases: { model: PMR171, name: '...', size: ..., sha256: '...' }
    let js = fs::read_to_string("../../web/stockimage.js").expect("web/stockimage.js");
    let after = |s: &str, k: &str, end: char| s.split_once(k).and_then(|(_, r)| r.split_once(end)).map(|(v, _)| v.trim().to_string());
    let model: u8 = after(&js, "PMR171 = ", ';').and_then(|m| m.split(',').next().unwrap().parse().ok()).expect("PMR171's model id");
    let list = after(&js, "const KNOWN = ", ']').expect("KNOWN");
    let rows: Vec<String> = list.split("Object.freeze({").skip(1).map(|r| {
        assert!(r.trim_start().starts_with("model: PMR171,"), "a stock file of another model");
        let (name, size, sha) = (after(r, "name: '", '\'').expect("name"), after(r, "size: ", ',').expect("size"), after(r, "sha256: '", '\'').expect("sha256"));
        assert!(sha.len() == 64 && size.parse::<usize>().is_ok());
        format!("Known {{ model: {model}, name: {name:?}, size: {size}, sha256: {sha:?} }}")
    }).collect();
    assert!(!rows.is_empty() && rows.len() == js.matches("sha256: '").count(), "the stock files of web/stockimage.js");
    let to = Path::new(&env::var("OUT_DIR").unwrap()).join("known.rs");
    fs::write(to, format!("pub const KNOWN: &[Known] = &[{}];\n", rows.join(", "))).unwrap();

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
