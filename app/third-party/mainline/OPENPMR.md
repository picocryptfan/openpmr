# What OpenPMR changed in this copy

This is the crate `mainline` 8.0.1 (MIT, `LICENSE`, https://github.com/pubky/mainline) as published on crates.io, without its `CHANGELOG.md`, `RELEASING.md`, `deny.toml`, `Cargo.lock`, `Cargo.toml.orig` and `.github`. `app/Cargo.toml` puts it in the published crate's place. Each change has a comment that begins with "OpenPMR":

1. `src/rpc/config.rs`: a setting `allow`, a function that says whether an address may be asked. As published it lets all through.
2. `src/rpc.rs`: the addresses in an answer that `allow` refuses are never candidates, so they get no question and no ping.
3. `src/rpc/iterative_query.rs`: a walk ends after 200 visits, and visits nobody new after 20 s. The nodes it is given to begin with don't count.
4. `src/rpc.rs`: the address that the answers name as this computer's own gets its ping only when `allow` lets it.
5. `src/rpc/put_query.rs`: a note goes to the nearest 255 nodes at the most. As published more than 255 ended the library's thread (an `assert!`, so in a release too).

Why: an answer comes from a stranger's computer. As published, one that names addresses in the home's own network has the library send to them, at any port, and there is no end to a walk while closer nodes are named.

To see only these lines, with the published crate unpacked in `~/.cargo/registry/src`:

    diff -r ~/.cargo/registry/src/*/mainline-8.0.1/src app/third-party/mainline/src

Tests: `app/link/src/far/lookup_tests.rs`. For a newer version: copy it, make the five changes again, run those tests.
