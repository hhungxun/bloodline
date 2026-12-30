# bloodwm roadmap

**v1.0.0 means you can log into bloodwm, work across two displays, share a screen,
lock the machine, resume and keep working.** You can also ask why a window moved
and replay the answer without touching the live session.

The target is a Hyprland-class daily driver for hybrid tiling and floating workflows.
Compatibility is measured by what a user can do. Configuration syntax, dispatch
names and plugin binaries have their own contracts. [BRAND.md](BRAND.md) defines
the visual defaults and the interactions that should feel unique to bloodwm.

| Version | Phase | Release test |
| --- | --- | --- |
| [v0.1](#v01) | 1 · Current MVP | Boot the compositor and manage real windows. |
| [v0.2](#v02) | 2 · Window policy | Arrange, group, target and recover windows entirely from the keyboard. |
| [v0.3](#v03) | 3 · Desktop protocols | Use a complete desktop session with native and legacy applications. |
| [v0.4](#v04) | 4 · Visual engine | Recognize focus, preview a change and inspect the last decision. |
| [v0.5](#v05) | 5 · Control | Reload, automate and replay without restarting the session. |
| [v0.8](#v08) | 6 · Hardening | Reproduce failures in CI and install a supported login session. |
| [v1.0.0](#v100) | 6 · Stable | Publish the compatibility contract and pass every release gate. |

These are capability milestones. Only v0.1 describes the current baseline. Later
sections specify proposed work and acceptance tests. Bring tests forward with each
feature. Reserve the final phase for broader coverage, packaging and release evidence.

## Keep the boundary small

```text
wlroots / Wayland → WaylandBackend.poll_event → CompositorEvent
                                                        ↓
                          action or lifecycle event → WmState
                                                        ↓
             apply_placements ← Placement[]       WmCommand → effect handler
```

- **Blood owns decisions.** Keep focus, workspace ownership, layout, rules and
  animation sampling deterministic. Inject time as data. Keybindings, palette and
  IPC resolve to the same typed actions. A replay substitutes a recording sink for
  every effect handler.
- **The bridge owns resources.** Keep wlroots objects, listeners, buffer lifetimes,
  protocol acknowledgements and GPU handles behind the opaque `BackendHandle`.
  Pass stable IDs and copied data. Never store borrowed C strings in `WmState`.
- **Evolve both sides together.** Check sizes, alignment, offsets and tag values for
  `Rect`, `CompositorEvent` and `Placement` against [the header](c/bridge.h).
  Add explicit payload accessors for data that does not fit the flat event.
  Keep HUD draw data separate from client placements. Report native failures back
  to Blood and test teardown with queued events.

## v0.1

**Phase 1 · Current MVP** — [The manifest](package.blood) declares `0.1.0` and links
the C bridge against `wlroots-0.20`. [The extern service](ffi.blood) and
[event loop](main.blood) are wired. The project has booted on Fedora 45. The
README's bridge-enablement section predates this wiring.

- **Desktop today.** Output lifecycle, xdg-shell toplevels and popups, seat input,
  basic selection handling and scene layers for tiled, floating and fullscreen
  clients. Blood tracks workspaces 1–9, cycles focus, promotes a master and handles
  Super-drag move and resize. Master–Stack, Columns and Monocle have unit coverage.
- **Work already underway.** [Layout](layout.blood) includes an order-based
  Dwindle split. [Types](types.blood) reserve workspace 0 and carry group, pin,
  monitor and directional action data. [Rules](rules.blood) evaluates ordered,
  case-sensitive substring matches. [Core tests](wm_tests.blood) already exercise
  Dwindle, directional focus and swap, rule application, scratchpad visibility,
  group cycling and resize mode. The current map event carries an ID and floating
  hint. It cannot by itself supply a real title or app ID.
- **Baseline to preserve.** Run `blood check`, `blood test --engine vm`, `blood test`
  and `blood build`. Check the deterministic `./bloodwm --demo` summary separately
  from a nested session. In the latter, open two clients, drag one, switch workspace,
  return, toggle fullscreen, close and exit. Record toolchain and wlroots versions.

## v0.2

**Phase 2 · Window policy.** Finish the path from physical input or client metadata
to a visible placement. A new action in the enum alone cannot pass this milestone.

1. **Dwindle BSP.** Start from the existing longest-axis split, default 55∶45 with
   the configured 10–90% clamp. Persist split nodes per workspace for local inserts,
   swaps and ratio edits. Collapse empty branches. For scarce space reduce gaps
   first, then stack the unsplittable subtree with a way to cycle every member.
   Exercise zero-size areas, odd dimensions, negative origins and extreme counts.
2. **Navigation.** Prefer candidates in the requested direction that overlap the
   source on the perpendicular axis, then rank by distance and stable ID.
   Prefer the current output before crossing to its neighbor.
   Define focus, swap, resize, monitor cycling and restoration on unplug. Keep a
   floating window reachable after its output disappears.
3. **Special workspace and groups.** Use workspace 0 as a scratchpad shown on one
   monitor at a time. Remember the prior focus on dismissal. Keep pinned windows
   unique across views. A tabbed group consumes one slot. Support merge, cycle,
   detach and predictable successor selection on close.
4. **Rules.** Snapshot app ID and title at map through the bridge. Specify behavior
   for missing metadata and later title changes. Apply all matches in file order,
   keep the matched rule IDs and clamp requested sizes to usable space. Preserve
   the existing mixer, network editor and picture-in-picture defaults.
5. **Submaps.** Route key chords through a Blood binding table. Ship a resize mode
   with repeat, Esc to return and automatic reset on seat loss or lock. Keep an
   escape binding available in every mode. Retain pointer drag parity.

**Exit test.** In a nested two-output session, split four windows, adjust one split,
merge two tabs, hide and restore a scratchpad, then unplug the focused output during
resize. Every client remains reachable. Map a client titled `Picture-in-Picture`
on a large output and observe a pinned 480 × 270 float. Replay the same normalized
inputs in a core test and compare final placements, focus and commands.

## v0.3

**Phase 3 · Desktop protocols.** Land surface roles and usable areas first. Establish
the lock boundary before enabling capture. Treat optional hardware support as a
capability with a tested fallback.

| Area | Deliver | Acceptance scenario |
| --- | --- | --- |
| Shell | Layer-shell anchors, exclusive zones, keyboard interactivity, xdg-decoration negotiation, popup constraints and client move/resize/fullscreen requests | A panel reserves space, a launcher takes and returns focus, a popup stays on screen and a maximized client respects the panel. |
| XWayland | Optional lazy startup, transient relationships, override-redirect menus, activation and clipboard bridging | A legacy app opens a modal and a menu. Restart XWayland without losing native clients. |
| Seat and data | Keyboard layouts and repeat, pointer/touchpad settings, pointer constraints, relative motion, clipboard, primary selection and drag-and-drop | Copy text and drag a file between toolkits. Cancel a drag when its source exits. Exercise a game with a captured pointer. |
| Lock and idle | Session-lock, idle notification and inhibition, output power management, suspend and resume | Lock every output including newly attached ones. Kill the locker. Keep content hidden and normal input blocked until authorized recovery. |
| Sharing | Screencopy with an explicit access policy, a compatible desktop portal backend and PipeWire screen streams | Select one display in a browser, revoke access, lock during capture and disconnect the source. No locked content or stale frames leak. |
| Displays | Output management, transforms, fractional scale with viewport support, presentation timing, VRR and tearing control | Move a client across 1× and 1.5× outputs. Verify pointer alignment and crisp buffers. Check requested and effective refresh modes on hardware. |

**Exit test.** Run the table with native GTK and Qt clients and an X11 client. Record
protocol versions and unsupported combinations. Verify regular synchronized presentation
when VRR or tearing is unavailable, disallowed or rejected by the output. Require
explicit opt-in for tearing. Test that disabling XWayland leaves native workflows intact.

## v0.4

**Phase 4 · Signature UI and visual engine.** Implement [Obsidian & Crimson](BRAND.md)
as a removable set of compositor surfaces and render passes.

- **Frame path.** Start with custom GLES passes behind a renderer interface. Prototype
  the equivalent Vulkan path against the same fixtures. Ship Vulkan only when it
  passes those checks. Keep a plain scene path for unsupported renderers. Composite
  shadow, dual Kawase backdrop blur, rounded client clip, animated user-defined
  gradient border and HUD in that order. Respect popup, fullscreen and lock layers.
- **Timing.** Sample cubic Béziers in pure Blood using supplied monotonic timestamps.
  Drive frames from output presentation, including animation ticks without input.
  Retarget interrupted transitions. Track old and new damage including blur margins.
  Restore direct scanout where eligible and stop repainting static scenes.
- **Interaction.** Ship Pulse, resize HUD, spatial workspace overview and searchable
  command palette. Separate preview from committed focus. Cancel restores the prior
  selection if still valid. Support keyboard-only use, reduced motion, high contrast
  and fully opaque panels.
- **Why did it move?** Keep a bounded history of event sequence, normalized action,
  matched rule IDs and the resulting focus or geometry change. Show the same cut
  corner on the live frame and inspector row. Clear history on lock. Never retain
  client pixels, clipboard data, titles or raw key events in that history.

**Exit test.** Compare fixed-time reference frames at 1× and 1.5× for normal,
interrupted and disabled animations. Rapidly switch focus while removing a client.
Check for stale highlights, incorrect hit targets and damage trails. With effects
disabled, identify focus in grayscale and inspect the same rule decision.

## v0.5

**Phase 5 · Configuration, IPC and replay.** Give people one vocabulary for actions,
whether they use a key, a palette result or a shell script.

- **Configuration.** Parse `$XDG_CONFIG_HOME/bloodwm/bloodwm.conf` with the usual
  `~/.config` fallback into typed Blood values. Support outputs, input, bindings,
  submaps, layouts, rules, themes and motion. A Blood-native builder may emit the
  same schema offline. Keep arbitrary code out of the compositor reload path.
  Parse, validate and test output changes before committing a generation. On failure
  retain the running configuration and report the file, line and remedy.
- **Two Unix sockets per instance.** Under a private directory in
  `$XDG_RUNTIME_DIR`, use `control.sock` for requests and replies and `events.sock`
  for subscriptions. Check peers, bound message sizes and version the framing.
  Give snapshots and events sequence numbers. A slow subscriber gets a gap signal
  and can resync from a snapshot. It must never block presentation.
- **bloodctl.** Provide human-readable and JSON output, stable exit codes, capability
  discovery and commands for inspection, dispatch, validation, reload and subscription.
  Publish examples and a schema. Apply lock restrictions equally to IPC and UI.
- **Replay.** On explicit export, include a sanitized starting snapshot, schema and
  build IDs, relevant resolved settings, rule outcomes and ordered state transitions.
  Replay offline with virtual time. Compare placements and intended commands after
  each transition. Never close, spawn or inject live input. Report the first
  divergence. Redacted traces reproduce policy after matching. Use synthetic metadata
  fixtures to test matching itself.

Proposed CLI smoke test, with the subscription running in another terminal.

```sh
bloodctl subscribe focus
bloodctl windows --json
bloodctl dispatch focus right
bloodctl config check
bloodctl reload
bloodctl trace export session.json
bloodctl replay session.json
```

**Exit test.** Break a binding during reload and verify the old binding still works.
Correct it and observe one committed generation. Compare the same action through
the keyboard, palette and CLI. Disconnect a slow subscriber, resync and replay a
redacted trace offline with identical logical results.

## v0.8

**Phase 6 · Release candidate preparation.** Freeze the action vocabulary and trace
format. Pin a supported Blood toolchain and wlroots ABI for reproducible builds.
Publish what was proved, what was sampled and what ran on hardware.

### Verification plan

Add Blood's `pkg/verify` as a test dependency. Start with independent finite models
and compare transitions against `WmState`. Keep the models small enough to explore
fully. For example, use two outputs, two ordinary workspaces plus workspace 0 and
three client IDs. Split focus, group and output lifecycle into separate models if
needed. Publish exact domains, transitions, exclusions and verdicts for each.

| Invariant | Evidence required |
| --- | --- |
| Focus is absent or names one live, visible, eligible window. A removed client cannot remain focused or dragged. | Explore map, unmap, hide, focus and drag interleavings. Check implementation conformance. |
| A group has one active member. Each visible client ID appears at most once, including pinned and special windows. | Explore merge, detach, close, scratchpad and output removal. Require reachable witnesses for each case. |
| Fullscreen uses the output rectangle. Ordinary tiled slots stay within usable bounds and do not overlap when a split fits. | Generate sizes, offsets, gaps and ratios. Test Monocle and explicit overflow stacks under their own overlap policy. |
| A surviving client can regain focus after output removal and a valid mode can always be exited. | Check liveness with an available output and permitted recovery actions. State fairness assumptions. |
| Equal snapshots and inputs produce equal placements and effect requests. | Compare VM, native and offline replay results. Shrink failures and keep minimized traces as regressions. |

Require `.Proved` for the finite models claimed as proofs. Label `.Bounded` and
`.Sampled` results separately. Investigate `.Unknown` and block on `.Violated`.
Run seeded property campaigns on larger states and inject faults such as stale
focus to ensure the tests detect them. Blood's ownership and effect checks cover
the typed core. C, drivers and real protocol timing need independent evidence.

### Integration and distribution

- **Every change.** Run Blood checks, VM and native suites, ABI assertions and a
  headless wlroots session with scripted Wayland clients. Assert configure/ack,
  focus, scene visibility, selection, lock, teardown and clean shutdown. Run the C
  bridge under address and undefined-behavior sanitizers in CI.
- **Nightly and release candidates.** Rotate seeds, exercise nested sessions,
  compare renderer fixtures and stress client churn, output removal, IPC pressure
  and suspend. Use physical DRM devices for direct scanout, VRR, tearing, mixed
  refresh and resume. Archive sanitized failures with build and driver versions.
- **Packaging.** Install `bloodwm`, `bloodctl`, a Wayland session `.desktop` entry,
  portal configuration, example config and manuals. Test direct login and optional
  systemd user / uwsm startup, environment propagation and logout cleanup. Include
  recovery instructions for bad configuration and a missing renderer.
- **Extensions.** Start with out-of-process subscribers and typed commands over
  versioned IPC. Document permission scope and lifecycle. No native plugin ABI in
  v1. A crashed extension must leave focus, input and rendering intact.

**Exit test.** Install a candidate on a clean Fedora system. Log in, exercise the
desktop matrix, kill an extension, log out and log in again. Reproduce a seeded
policy failure from a CI artifact and show the corrected build passes it.

## v1.0.0

**Phase 6 · Stable release.** Tag only when every item below has linked evidence for
the same release candidate. The thresholds below are proposed release targets.

- [ ] **Daily use.** Pass every earlier exit test and the v0.3 scenario table on
  the published support matrix, including a single-output laptop and a mixed-scale
  dual-output setup. Complete an editor, browser, call with screen sharing, X11
  application, game, lock, suspend and resume workflow without restarting bloodwm.
- [ ] **Signature experience.** Demonstrate Pulse, overview, HUD, palette and
  inspector with default styling and with motion and blur disabled. An exported
  picture-in-picture trace replays offline with zero live effects and no private data.
- [ ] **Correctness.** Publish finite-model verdicts and coverage, pass the CI suite
  and at least 10,000 generated action sequences per release candidate. Keep a
  regression for each previously reported invariant violation.
- [ ] **Reliability.** Complete a 24-hour headless churn run and an eight-hour
  hardware session per supported GPU family with zero compositor crashes, hangs,
  sanitizer findings or lock bypasses. Resolve all known release-blocking defects.
- [ ] **Rendering.** On named reference hardware at 60 and 120 Hz, keep p95
  compositor frame work below one refresh interval during a scripted five-minute
  workspace and resize run with defaults. Publish dropped frames and timing method.
  Verify zero animation-driven redraws over 60 seconds on a static desktop.
- [ ] **Compatibility.** Publish supported protocol, GPU, driver and toolchain
  versions, optional feature fallbacks, IPC v1 and configuration migration policy.
  Test an upgrade from v0.8 with an existing config and external subscriber.
- [ ] **Delivery.** Verify clean install, session discovery, logout and rollback.
  Ship checksums, release notes, known limitations, setup and troubleshooting
  guides, a binding reference and a README capture from the released build.

A release note can say “zero crashes in the published soak suite” when the evidence
supports it. Keep that claim tied to the tested build, workload and hardware.
