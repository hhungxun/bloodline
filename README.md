<p align="center">
  <img src="assets/logo.svg" alt="bloodline mark — a crimson lowercase b built from three window tiles" width="72" height="72" />
</p>

<h1 align="center">bloodline</h1>

<p align="center"><strong>Focus leaves a trace.</strong></p>

<p align="center">
  A hybrid (tiling + floating) Wayland window manager written in <a href="https://blood-lang.org/">Blood</a> on top of a thin <code>wlroots-0.20</code> C FFI bridge.
</p>

<p align="center">
  <a href="BRAND.md">Brand &amp; Visual Identity</a> ·
  <a href="ROADMAP.md">v1.0 Roadmap</a>
</p>

---

## Why bloodline?

* **Deterministic, memory-safe core:** All window policy, layouts, workspaces, window rules, groups, and submaps live in pure Blood ([wm.blood](wm.blood), [layout.blood](layout.blood), [rules.blood](rules.blood)) — no GC pauses, no C memory corruption in WM state, and every transition is unit-tested on both Blood's VM and native runner.
* **Thin `wlroots-0.20` bridge:** Hardware, Wayland protocols, and scene-graph rendering stay isolated behind an effect-tracked `extern service` ([ffi.blood](ffi.blood), [c/bridge.c](c/bridge.c)) using a flat `@repr(C)` event/placement ABI.
* **Obsidian & Crimson identity:** Built around a single recognizable gesture — a 45°-cut focus tab, a one-shot crimson **Pulse** on keyboard focus, and inspectable, replayable window decisions. See [BRAND.md](BRAND.md) and [ROADMAP.md](ROADMAP.md).

## Current Status (`v0.1` + Phase 2 Core)

* **Working Wayland compositor (`wlroots-0.20`):** Boots nested in Wayland/X11, headless (`WLR_BACKENDS=headless`), or on TTY/DRM with `wlr_scene` tiled/floating/fullscreen layers, `xdg-shell` toplevels & popups, seat keyboard (`xkbcommon`) & pointer/cursor support.
* **Hybrid layouts:** Master–Stack, Dwindle (BSP), Columns, and Monocle with configurable inner/outer gaps.
* **Multi-monitor & workspaces:** Independent outputs, dynamic workspaces (`1..=99`), Hyprland-style cross-monitor workspace switching, and special scratchpad workspace (`0`).
* **Window policy:** Directional focus & swap, interactive `Mod+LMB` move / `Mod+RMB` resize, declarative window rules (auto-float, size, center, pin), tabbed window groups, and modal resize submap.

## Blood-Native Desktop Suite

Everything in `bloodline` is written in Blood (zero Python/shell glue, shared `Obsidian & Crimson` theme and IPC types):

* **`bloodline`** ([main.blood](main.blood)) — Hybrid Wayland compositor (`wlroots-0.20` C FFI bridge, Obsidian & Crimson borders + focus tab, `xdg-decoration`, `primary-selection`, `data-control`, `screencopy`, `idle-notify`/`inhibit`, `fractional-scale`, `output-management`, `tearing-control`, `session-lock`, Pulse animator, redacted decision trace).
* **`blctl`** ([ctl.blood](ctl.blood)) — Live Unix-socket IPC controller, config validator (`blctl config check`), and offline deterministic trace replayer (`blctl replay-demo`).
* **`bloodline-launcher`** ([launcher.blood](launcher.blood)) — Fuzzy command palette & XDG `.desktop` app launcher with built-in Blood ecosystem entries (`Bloodshot`, `Blood Transfusion`, `Blood Browser`, and live WM actions).
* **`bloodline-files`** ([files.blood](files.blood)) — Pure Blood file manager (`list`, `find`, `preview`, `cp`, `mv`, `mkdir`, `rm`) using Blood's typed `std.sys.Fs` effect.
* **`bloodline-bar`** ([bar.blood](bar.blood)) — Obsidian & Crimson workspace strip and decision-trace HUD connected to `bloodline` over IPC.
* **`site/`** — Gothic editorial landing site (`site/index.html`) with interactive Dwindle/Master–Stack/Pulse/Inspector demos.

## Architecture

* [types.blood](types.blood) — `@repr(C)` `Rect`, `Placement`, `CompositorEvent`, plus `Monitor`, `Window`, `WindowRule`, `DragState`, `Action`
* [layout.blood](layout.blood) — Master–Stack, Dwindle (BSP), Columns, and Monocle tiling algorithms
* [rules.blood](rules.blood) — Declarative window-rule matching & defaults (`pavucontrol`, `nm-connection-editor`, `Picture-in-Picture`)
* [wm.blood](wm.blood) — Pure `WmState` state machine (multi-monitor, workspaces, scratchpad, groups, submaps, drag/resize)
* [wm_tests.blood](wm_tests.blood) — Unit tests covering layouts, multi-monitor, drag/resize, rules, groups, scratchpad, and submaps
* [ffi.blood](ffi.blood) — Effect-tracked `extern service WaylandBackend`
* [c/bridge.h](c/bridge.h) & [c/bridge.c](c/bridge.c) — `wlroots-0.20` / `wayland-server` compositor shim
* [main.blood](main.blood) — Compositor event loop and `--demo` mode

## Prerequisites (Fedora)

```bash
sudo dnf install clang lld wlroots-devel wayland-protocols-devel
export PATH="$HOME/.blood/bin:$PATH"
```

## Build, Test & Run

```bash
# Typecheck, lint, test (VM & native), and build
blood check
blood lint
blood test --engine vm
blood test
blood build

# Run nested Wayland compositor (uses Alt as Mod when nested, Super on TTY)
./bloodline

# Or run the pure-Blood layout summary demo without a display
./bloodline --demo

# Headless smoke test
WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 ./bloodline
```

## Default Keybinds

(`Mod` defaults to **`Alt`** when nested inside an existing Wayland/X11 session, and **`Super`** on bare TTY. Override with `BLOODLINE_MOD=super` or `BLOODLINE_MOD=alt`.)

| Binding | Action |
| --- | --- |
| `Mod + Return` | Spawn terminal (`foot` / `alacritty` / `kitty` / `ptyxis` / `xterm`) |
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
