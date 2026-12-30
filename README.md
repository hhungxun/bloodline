<p align="center">
  <img src="assets/logo.svg" alt="bloodline mark — a crimson lowercase b built from three window tiles" width="72" height="72" />
</p>

<h1 align="center">bloodline</h1>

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

## Minimal Blood Desktop Essentials

`bloodline` stays lean — only the core WM, IPC, terminal integration, launcher, file manager, status strip, and first-run guide:

| Role | Tool | Notes |
| --- | --- | --- |
| **Compositor** | **`bloodline`** | Hybrid Wayland compositor (`wlroots-0.20` bridge + pure Blood core) |
| **IPC & Replay** | **`blctl`** | Live control (`activewindow`, `keyword`, `dispatch`, `trace`, `config check`, `replay-demo`) |
| **Terminal** | **`bterm`** (preferred) | Community Blood native-UI terminal (`@anomalyco`); falls back to `$TERMINAL`, `foot`, `alacritty`, `kitty`, `xterm` |
| **File Manager** | **`bloodline-files`** | Minimal Linux Blood file manager (`list`, `find`, `preview`, `cp`, `mv`, `mkdir`, `rm`) via `std.sys.Fs` |
| **Launcher** | **`Switchblade`** (preferred) | Native Blood + Vulkan launcher ([anoma.ly/switchblade](https://anoma.ly/switchblade/)) on `Mod+P`; falls back to built-in `bloodline-launcher` |
| **Status Strip** | **`bloodline-bar`** | Live workspace & trace strip over private IPC (Waybar also works natively via `wlr-layer-shell-v1`) |
| **Onboarding** | **`bloodline-welcome`** | Interactive first-run tutorial that pops up automatically on first boot (`Mod+/`) |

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
| `Mod + P` | Open `Switchblade` launcher (falls back to `bloodline-launcher`) |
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

## Blood Top Bar (Hyprbars-Compatible)

`bloodline` includes a built-in, compositor-rendered top window bar inspired by Hyprland's `hyprbars` — fully customizable in `~/.config/bloodline/bloodline.conf`, live-configurable via `blctl keyword`, and cleanly disableable globally or per window:

```ini
bar_enabled = true                # Set false to disable globally (or run `blctl dispatch togglebar`)
bar_height = 24                   # 0..=64 px
bar_color = #141219               # Active bar background
bar_inactive_color = #0d0c10      # Inactive bar background
bar_accent_color = #ff4769        # Active crimson focus hairline
bar_text_color = #f2eef5
bar_text_inactive_color = #8a8294
bar_text_size = 10
bar_text_align = left             # left | center
bar_padding = 10
bar_button_padding = 6
bar_buttons_alignment = right     # right | left
bar_precedence_over_border = false
bar_part_of_window = true
bar_blur = false

# Clickable buttons (up to 6): color, size, icon, action [, fgcolor]
# Use `bar_buttons = none` to hide all buttons.
bar_button = #ff4769, 12, x, close
bar_button = #ffbd2e, 12, +, fullscreen
bar_button = #27c93f, 12, -, togglefloating

# Per-window disable rule (like hyprbars:no_bar):
rule = title:Picture-in-Picture|float|pin|no_bar
```

`bloodline-bar` (the terminal status strip) also respects `bar_enabled = false` unless `--force` or `--offline` is passed.

---

## Benchmarks

Measured head-to-head inside the same **Fedora 45 VM** (4 vCPU, 4 GB RAM, `wlroots 0.20.3`, VirtIO-GPU 3D `virgl` / Mesa 26.3.3, headless backend):

| Compositor | Binary Size | Cold Startup (median, 5 runs) | Idle RSS / PSS | 3-Client RSS | Raw Socket IPC (100 runs, med / p95) |
|---|---:|---:|---:|---:|---:|
| **bloodline** (Blood + C/wlroots 0.20) | **353 KB** | **961 ms** | **61.4 / 29.6 MiB** | 64.8 MiB | **0.93 ms / 1.47 ms** |
| **river 0.5.1** (Zig/wlroots 0.20) | 1,011 KB | 1,197 ms | 63.5 / 28.0 MiB | **63.6 MiB** | — |
| **sway 1.12** (C/wlroots 0.20) | 634 KB | 1,644 ms | 70.4 MiB | 75.0 MiB | 1.17 ms / 1.55 ms |
| **labwc 0.20.2** (C/wlroots 0.20) | 514 KB | 1,601 ms | 79.2 / 74.0 MiB | 86.6 MiB | — |
| **weston 15.0.2** (headless Pixman, no VirGL) | 11 KB (+ `libweston.so`) | 163 ms | 19.5 / 10.6 MiB | 19.6 MiB | — |

- **20.5% faster raw compositor IPC than Sway 1.12** (`0.93 ms` vs `1.17 ms` median) via `wl_event_loop_add_fd()` epoll wakeup and zero-relayout read-only queries.
- **Smallest binary & lowest idle RSS** among all wlroots 0.20 compositors tested.

---

## License

MIT — see [LICENSE](LICENSE).
