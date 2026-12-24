# Report: appimage-portable (21 Dec 2026)

The Linux app's AppImage and .deb, built in a container on Ubuntu 22.04 so they run on more distros than the build
machine's. Branch `appimage-portable` from master 1e3423c9, draft pull request #249.

## Files
- `tools/app-portable.Containerfile` (171b80c8): the build image, Ubuntu 22.04 pinned by digest, Rust 1.100.1 and
  tauri-cli 2.13.0 (the build machine's versions), linuxdeploy without FUSE.
- `tools/build-app-portable.sh R` (171b80c8, 41ae9566): builds in a container with the 8G cap and puts the .deb and
  AppImage in `R/app/`, where `tools/publish-firmware.sh` takes them. Waits for a merge check, then the build lock.
- `tools/check-app-launch.sh FILE.AppImage LOGDIR SYSTEM...` (171b80c8, 41ae9566, e7a0b8dd, e62e5dbd): the launch check.
- `docs/release-checklist.md` 5.5 (a8107004): release builds of the app are made with the script, then checked.

## The build (coordinator, about 20:07 UTC, from e7a0b8dd's tree)
AppImage 82 MB, .deb 4 MB. Extracted (`--appimage-extract`): 174 ELF files, 201 bundled library names, GTK 3,
WebKitGTK 4.1 with its WebKitWebProcess and WebKitNetworkProcess, GStreamer core, ICU 70, libepoxy.
- Highest symbol versions needed (`objdump -T`, binary and every bundled library): GLIBC_2.35 (3 files),
  GLIBCXX_3.4.30. The floor is glibc 2.35, Ubuntu 22.04's; test.11's build needed up to GLIBC_2.44.
- Libraries it expects from the host (NEEDED of every ELF, minus what it carries): 23; besides glibc's and
  libstdc++/libgcc_s: libdrm, libEGL, libexpat, libfontconfig, libfreetype, libfribidi, libgbm, libGL, libgmp,
  libgpg-error, libcom_err, libharfbuzz, libwayland-client, libX11, libX11-xcb, libxcb, libz. Also libGLESv2.so.2,
  which the bundled libepoxy opens at run time.
- Every one is in a stock desktop's package set. Ubuntu 22.04: the closure of `apt-get install -s ubuntu-desktop`
  (Depends and Recommends, 1454 packages) and the base image. Fedora 41: the closure of
  `dnf install --assumeno @workstation-product-environment` (1855 packages) and the base image, packages found with
  `dnf repoquery --whatprovides` (libGLESv2 is `libglvnd-gles`). Scripts and lists in the job folder
  `~/.cache/tmp/appimage-portable-2/` (not committed). WebKitGTK 4.1 (`libwebkit2gtk-4.1-0`) is not in Ubuntu
  22.04's desktop set, so carrying it is needed there; Fedora Workstation has `webkit2gtk4.1`.

## Why the coordinator's check failed: the containers, not the bundle
- ubuntu:22.04 (rc 127, `libfontconfig.so.1`): the check reused its stub image `localhost/openpmr-launch-ubuntu-22.04`,
  made about 3 hours earlier by the older install line without GTK 3; the image name did not change with the line.
  So that run did not have e7a0b8dd's GTK 3 line in effect. libfontconfig1 is in the desktop set.
- fedora:41 (rc 124, `Couldn't open libGLESv2.so.2`, libepoxy's message): that image was new and had GTK 3, but
  `gtk3` does not pull in `libglvnd-gles`, which the Workstation set has.
- Fix (e62e5dbd): stub images are tagged by a hash of their install line, so a changed line makes a new image; the
  install lines add fontconfig and mesa's GL, GLES, EGL, GBM and drivers, each found in the desktop sets above:
  - Ubuntu and Debian: `xvfb xauth dbus libgtk-3-0 libfontconfig1 libgl1 libegl1 libgles2 libgbm1 libgl1-mesa-dri`
  - Fedora: `xorg-x11-server-Xvfb xorg-x11-xauth dbus-daemon which util-linux gtk3 fontconfig libglvnd-gles
    libglvnd-egl libglvnd-glx mesa-libEGL mesa-libGL mesa-libgbm mesa-dri-drivers`
  - Arch: `xorg-server-xvfb xorg-xauth dbus gtk3 fontconfig libglvnd mesa` (not checked against a package list or run)
  Only Xvfb and xauth are outside the desktop sets (the display stub). The bundle was not changed: nothing it
  expects is missing from a stock Ubuntu 22.04 or Fedora 41 desktop.

## Launch checks with e62e5dbd's script, the coordinator's AppImage, no rebuild
- ubuntu:22.04: pass, up 15 s (new stub image).
- fedora:41: pass, up 15 s (new stub image; no missing-library, GLIBC or crash line).
- host: pass, up 15 s. No container was left running.
Logs: `~/.cache/tmp/appimage-portable-2/launch/`. The old untagged image `localhost/openpmr-launch-ubuntu-22.04` and
`localhost/openpmr-launch-fedora-41` are no longer used and can go (`podman rmi`).

## Not known
- The owner's other PC: its distro, glibc version and the error it showed. The GitHub AppImage (test.11) needed
  GLIBC_2.44, so a system with an older glibc fails with it; this build needs 2.35. The error text, or the output
  of `ldd --version | head -1` there, would settle it.
- Whether a desktop with no GLES driver (some virtual machines) runs it: not checked.

## Next
1. Coordinator: the merge check, then publish this build (or a rebuild from the merged tree with
   `tools/build-app-portable.sh <R>`), and the owner tries it on the other PC.
