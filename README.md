<p align="center">
  <img src="assets/logo.svg" alt="bloodline mark — a crimson lowercase b built from three window tiles" width="72" height="72" />
</p>

<h1 align="center">bloodline</h1>

<p align="center"><strong>Focus leaves a trace.</strong></p>

<p align="center">
  A hybrid (tiling + floating) Wayland window manager written in <a href="https://blood-lang.org/">Blood</a> on top of a thin <code>wlroots-0.20</code> C FFI bridge.
</p>

<p align="center">
  <a href="https://hhungxun.github.io/bloodline/">Website</a> ·
  <a href="BRAND.md">Brand &amp; Visual Identity</a> ·
  <a href="ROADMAP.md">v1.0 Roadmap</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="CONTRIBUTING.md">Contributing</a>
</p>

---

## Why bloodline?

* **Deterministic, memory-safe core:** All window policy, layouts, workspaces, window rules, groups, submaps, animations, and decision traces live in pure Blood ([wm.blood](wm.blood), [layout.blood](layout.blood), [rules.blood](rules.blood), [anim.blood](anim.blood), [trace.blood](trace.blood)) — no GC pauses, no C memory corruption in WM state, and verified with both unit tests and `pkg/verify` property proofs ([verify_tests.blood](verify_tests.blood)).
* **Thin `wlroots-0.20` bridge:** Hardware, Wayland protocols (`xdg-shell`, `wlr-layer-shell-v1` with exclusive zones for Waybar/Fuzzel/Mako/Swaybg, `cursor-shape-v1`, `xdg-decoration`, `xdg-output`, `xdg-activation`, `primary-selection`, `fractional-scale`, `viewporter`, `gamma-control`, `relative-pointer`, `tearing-control`, `idle-inhibit`/`notify`), live crimson Pulse border blending, and scene-graph rendering stay isolated behind an effect-tracked `extern service` ([ffi.blood](ffi.blood), [c/bridge.c](c/bridge.c)) using a flat `@repr(C)` ABI guarded by compile-time `_Static_assert` checks.
* **Obsidian & Crimson identity:** Built around a single recognizable gesture — a 45°-cut focus tab, a 140 ms one-shot crimson **Pulse** on keyboard focus, and inspectable, replayable window decisions. See [BRAND.md](BRAND.md).

## Blood Ecosystem Integration (Don't Reinvent the Wheel)

`bloodline` integrates directly with existing tools from the [Made with Blood](https://madewithblood.com/) community and only ships Linux companions where a Wayland-native Blood tool does not yet exist:

| Role | Tool | Source / Notes |
| --- | --- | --- |
| **Terminal** | **`bterm`** (preferred first in `Mod+Return` & launcher) | Community Blood native-UI terminal (`@anomalyco`); falls back to `$TERMINAL`, `foot`, `alacritty`, `kitty`, etc. |
| **Code Editor** | **`Fleam`** | Native code editor written in Blood (`@anartz`, in `bloodline-launcher`) |
| **Browser** | **`Blood Browser`** | Headless Blood browser (`context-dot-dev/blood-browser`, in `bloodline-launcher`) |
| **Media & Utilities** | **`Bloodshot`**, **`Blood Transfusion`**, **`BloodWhite`** | Blood film studio, file drop, and system cleaner (in `bloodline-launcher`) |
| **CLI Suite** | **`bgrep`**, **`bfd`**, **`bjq`**, **`bmd`**, **`bdu`**, **`bbat`**, **`bcsv`** | High-speed Blood CLI tools |
| **Pure-Blood Wayland** | **`bwl`** / **`argos`** (`@ribelo`) | Future roadmap reference for replacing C protocol glue with pure-Blood Wayland wire codecs |
| **Compositor & IPC** | **`bloodline`**, **`blctl`** | Core compositor + private per-display Unix-socket IPC controller |
| **Linux Companions** | **`bloodline-launcher`**, **`bloodline-files`**, **`bloodline-bar`** | Fill the current Linux/Wayland gap (existing Blood file managers like `VeinExplorer` and `WinBlood` are Windows-only) |

## Architecture

* [types.blood](types.blood) — `@repr(C)` `Rect`, `Placement`, `CompositorEvent`, plus `Monitor`, `Window`, `WindowRule`, `DragState`, `Action`
* [layout.blood](layout.blood) — Dwindle (BSP), Master–Stack, Columns, and Monocle tiling algorithms
* [rules.blood](rules.blood) — Declarative window-rule matching & defaults (`pavucontrol`, `nm-connection-editor`, `Picture-in-Picture`)
* [wm.blood](wm.blood) — Pure `WmState` state machine (multi-monitor, dynamic & special workspaces, groups, submaps, drag/resize)
* [anim.blood](anim.blood) & [trace.blood](trace.blood) — 140 ms cubic-bézier **Pulse** animator and redacted decision-trace inspector / deterministic replay
* [config.blood](config.blood) & [ipc.blood](ipc.blood) — Live-reloadable config parser (`bloodline.conf`) and JSON IPC protocol
* [wm_tests.blood](wm_tests.blood) & [verify_tests.blood](verify_tests.blood) — Unit tests + `pkg/verify` property proofs
* [ffi.blood](ffi.blood), [c/bridge.h](c/bridge.h), [c/bridge.c](c/bridge.c) — `wlroots-0.20` / `wayland-server` compositor shim
* [packaging/](packaging/) — `bloodline-session`, `bloodline.desktop`, `bloodline-portals.conf`, `systemd` user units, Arch `PKGBUILD`, Fedora `bloodline.spec`
* [docs/man/](docs/man/) — `bloodline(1)` and `blctl(1)` man pages
* [site/](site/) — Self-contained gothic editorial website deployed to GitHub Pages

## Quick Install (One Line)

```bash
curl -fsSL https://hhungxun.github.io/bloodline/install.sh | sh
bloodline
```

* Installs Blood (if missing), builds all 6 binaries into `~/.local/bin` (no `sudo` required), and seeds `~/.config/bloodline/bloodline.conf`.
* On your **first launch**, **`bloodline-welcome`** pops up automatically in your terminal with an interactive keybind & live `blctl trace` tutorial.
* Saving `~/.config/bloodline/bloodline.conf` **automatically live-reloads** layouts, gaps, border width/colors, focus tab, and animation timings (just like Hyprland) without dropping windows.

## Prerequisites (Fedora)

```bash
sudo dnf install clang lld wlroots-devel wayland-protocols-devel libxkbcommon-devel pixman-devel
curl -fsSL https://blood-lang.org/install.sh | sh
export PATH="$HOME/.blood/bin:$PATH"
```

## Build, Test, Install & Run

```bash
# Typecheck, lint, test (VM & native), build all 5 binaries, and validate site/packaging
make all

# Run headless Wayland + private Unix-socket IPC smoke test
make smoke

# Install binaries, wayland-sessions entry, XDG portals, systemd units, and man pages
sudo make install

# Run nested Wayland compositor (Alt = Mod when nested, Super = Mod on TTY)
./bloodline

# Or run the pure-Blood layout summary demo without a display
./bloodline --demo
```

## Default Keybinds

(`Mod` defaults to **`Alt`** when nested inside an existing Wayland/X11 session, and **`Super`** on bare TTY. Override with `BLOODLINE_MOD=super` or `BLOODLINE_MOD=alt`.)

| Binding | Action |
| --- | --- |
| `Mod + Return` | Spawn terminal (`$TERMINAL` → `bterm` → `foot` → `alacritty` → `kitty` → `xterm`) |
| `Mod + P` | Open `bloodline-launcher` command palette |
| `Mod + D` | Cycle layouts (`Dwindle BSP` → `Master–Stack` → `Columns` → `Monocle`) |
| `Mod + Arrows` / `Mod + Shift + Arrows` | Directional focus / swap |
| `Mod + S` / `Mod + Shift + S` | Toggle special scratchpad / move window to scratchpad |
| `Mod + G` / `Mod + N` | Toggle tabbed window group / cycle tabs |
| `Mod + R` | Enter modal resize submap (`Esc` to exit) |
| `Mod + Shift + C` | Manually reload `bloodline.conf` (also auto-reloads on save) |
| `Mod + /` | Re-open `bloodline-welcome` interactive tutorial |
| `Mod + Q` | Close focused window |
| `Mod + J` / `Mod + K` / `Mod + Tab` | Cycle focus |
| `Mod + Space` | Toggle floating |
| `Mod + F` | Toggle fullscreen |
| `Mod + M` | Promote focused window to master |
| `Mod + H` / `Mod + L` | Shrink / grow master split |
| `Mod + 1..9` | Switch workspace |
| `Mod + Shift + 1..9` | Move focused window to workspace |
| `Mod + O` | Focus next monitor |
| `Mod + LMB` / `Mod + RMB` drag | Move / resize window |
| `Mod + Esc` or `Mod + Shift + E` | Quit `bloodline` |

## License

MIT — see [LICENSE](LICENSE).
