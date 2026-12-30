# Changelog

All notable changes to **bloodline** are documented in this file.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/).

## [1.0.0-rc.1] — 2026-12-30

### Added
- **Hybrid Wayland compositor (`bloodline`)** built in Blood on a thin `wlroots-0.20` C FFI bridge (`c/bridge.c`, `ffi.blood`) with compile-time `_Static_assert` ABI verification.
- **Four tiling layouts**: Dwindle BSP, Master–Stack, Columns, and Monocle, plus floating, fullscreen, pinned windows, tabbed window groups, modal resize submap, and directional focus/swap.
- **Multi-monitor & workspace management**: independent outputs, dynamic workspaces (`1..=99`), Hyprland-style cross-monitor workspace switching, and special scratchpad workspace (`0`).
- **Obsidian & Crimson identity**: scene-graph borders with 45°-cut focus tab, 140 ms cubic-bézier **Pulse** animator (`anim.blood`), and redacted **Decision Trace** inspector + deterministic offline replay (`trace.blood`).
- **Declarative config & live reload** (`config.blood`, `bloodline.conf`) with `exec-once` startup execution and `blctl config check`.
- **Private Unix-socket IPC (`blctl`)** under `$XDG_RUNTIME_DIR/bloodline/<display>.sock` (`0700`) with `SO_PEERCRED` UID checks and JSON responses.
- **Blood-native desktop companions**: `bloodline-launcher` (ranked fuzzy app & Blood ecosystem palette), `bloodline-files` (typed `std.sys.Fs` file manager), and `bloodline-bar` (live IPC workspace & trace HUD).
- **Community Blood ecosystem integration**: prefers `bterm` (Blood native terminal), integrates `Fleam`, `Bloodshot`, `Blood Transfusion`, `Blood Browser`, and `BloodWhite` in the launcher.
- **Property-based verification** (`verify_tests.blood` via `pkg/verify`) alongside 22 VM + 23 native unit tests.
- **Distribution packaging & session integration**: `systemd` user units, `bloodline-session` launcher, `xdg-desktop-portal` config (`bloodline-portals.conf`), `PKGBUILD`, Fedora RPM `.spec`, man pages, GitHub Actions CI, and GitHub Pages gothic editorial site (`site/`).
