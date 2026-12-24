# The build image for the Linux app's release packages (tools/build-app-portable.sh builds and uses it).
# Ubuntu 22.04: glibc 2.35 and webkit2gtk-4.1 2.x, the oldest Ubuntu that has the webkit2gtk-4.1 Tauri 2 needs
# (20.04 has only 4.0). Packages built here need no newer glibc than 2.35, so they load on Ubuntu 22.04 and later,
# Debian 12 and later, Fedora 36 and later, and rolling distros. The base is pinned by digest (pulled 21 Dec 2026);
# the apt packages are the 22.04 archive's current ones at image build time.
FROM docker.io/library/ubuntu:22.04@sha256:9040fa528ca1bf83869d9572c53fa2047335e980ac5606774b369d3363d97591
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential ca-certificates curl file pkg-config xdg-utils \
      libwebkit2gtk-4.1-dev libgtk-3-dev librsvg2-dev libayatana-appindicator3-dev libxdo-dev libssl-dev libudev-dev \
    && rm -rf /var/lib/apt/lists/*
# Rust and the Tauri CLI at the versions the app was last built with on the build machine (21 Dec 2026).
ARG RUST_VERSION=1.100.1
ARG TAURI_CLI_VERSION=2.13.0
ENV RUSTUP_HOME=/opt/rustup CARGO_HOME=/opt/cargo PATH=/opt/cargo/bin:$PATH
RUN curl -sSf -o /tmp/rustup-init https://static.rust-lang.org/rustup/dist/x86_64-unknown-linux-gnu/rustup-init \
    && chmod +x /tmp/rustup-init \
    && /tmp/rustup-init -y --no-modify-path --profile minimal --default-toolchain "$RUST_VERSION" \
    && rm /tmp/rustup-init \
    && cargo install tauri-cli --version "$TAURI_CLI_VERSION" --locked \
    && rm -rf /opt/cargo/registry /opt/cargo/git
# linuxdeploy (an AppImage itself) runs without FUSE in a container this way.
ENV APPIMAGE_EXTRACT_AND_RUN=1
