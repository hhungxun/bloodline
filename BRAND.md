# bloodline

![The bloodline mark, a lowercase b built from three tiles](assets/logo.svg)

A hybrid Wayland window manager written in Blood. Tile an editor, float a mixer, send a
terminal to the scratchpad. When a window lands somewhere unexpected, point at it and
see which decision put it there.

This is the design target for [v1.0](ROADMAP.md#v100). The mark is ready to use.
The compositor UI, inspector and shortcuts below are proposals.

## The recognizable moment

Open a picture-in-picture video. A small floating window appears. Its upper-left corner
catches the light once. Hold **Super+I** and the same corner appears beside a line of
history. The matching rule explains both the window's size and why it followed you to
another workspace. Release the keys and the history disappears. The video never loses focus.

That connection between a visible edge and a decision is the identity. Call the finish
**Obsidian & Crimson** and the one-shot focus animation **Pulse**. Both can be turned
off. The cut corner and the explanation still work.

### What people remember

| Project | What sticks | Lesson for bloodline |
| --- | --- | --- |
| [Hyprland](https://github.com/hyprwm/Hyprland#readme) | Neon gradients, fluid motion and a playful, mascot-friendly culture make customization visible. | Spend the brightest pixels on the instant focus changes. |
| [niri](https://github.com/niri-wm/niri#readme) | A strip of columns gives the overview and everyday navigation the same spatial logic. | Keep windows in their actual positions when zooming out. |
| [Sway](https://swaywm.org/) | i3 habits and configuration carry over to Wayland. | Show the actual binding next to each action, including remaps. |
| [river](https://isaacfreund.com/software/river/) | The restraint of river-classic's dynamic tiling lives on in a project that now separates compositor and window manager. | Give every built-in surface an off switch and expose its data to external tools. |

## The mark

[The SVG](assets/logo.svg) is a Master–Stack arrangement drawn as a lowercase **b**.
On a 16-unit grid the master rises three units above the stack. Two quarter circles
make the bowl. A one-unit gutter separates the three windows. Cut two units off the
master's top-left corner at 45°. Repeat that cut on the focus indicator.

- Use the supplied dark tile at 16, 32 or 64 px. Leave at least one stack tile's width
  (¼ of the icon) clear on each side in a lockup.
- For stencil or single-ink use, omit the backplate and fill all three paths with
  the same ink. Preserve the open gutters. Never put the gradient across the gaps.
- Set **bloodline** in lowercase, one weight and one color. Keep **Blood** capitalized
  for the language. Use `blctl` for the command-line tool.

## The desktop at rest

The wallpaper and clients supply the color. Chrome is near-black with a faint violet
cast. Only the window that will receive the next keystroke gets the complete crimson
frame. Inactive windows recede to a hairline. Urgency gets an amber diamond and a
text label in the overview, never a competing pulse.

### Color

All colors are sRGB. Eight-digit values use `#RRGGBBAA`. Composite glass over the
blurred backdrop, then paint strokes, icons and type at full opacity.

| Token | Value | Use |
| --- | --- | --- |
| `surface.base` | `#101015` | Backplate, overview canvas, dark keyline against light clients |
| `surface.raised` | `#1C1B22` | Opaque HUD, command results and every no-blur fallback |
| `surface.glass` | `#1C1B22E6` | HUD and palette only, one layer of tinted glass |
| `border.hairline` | `#484550` | Decorative dividers |
| `border.inactive` | `#686270` | Unfocused frame |
| `border.active` | `#FF8292` 0% → `#FF4769` 35% → `#EF164D` 100% | Upper left to lower right, anchored to the window |
| `focus.solid` | `#FF4769` | Cut corner, selected row marker, solid frame fallback |
| `urgent` | `#FFBA65` | Attention diamond, warning label |
| `text.primary` | `#F7F4F5` | Labels, titles and commands |
| `text.secondary` | `#BDB6C0` | Hints, bindings and timestamps |
| `control.edge` | `#847D8D` | Required control outlines on raised surfaces |

Use base-colored type on solid crimson buttons. Primary and secondary text on opaque
raised surfaces measure about 15.6∶1 and 8.6∶1 respectively. Test glass over white,
black and a busy wallpaper. Fall back to opaque where text drops below 4.5∶1 or a
necessary indicator below 3∶1. High contrast uses opaque surfaces, a solid frame
with a dark keyline, and visible selection glyphs. Custom palettes keep those cues.

### Type and geometry

| Element | Default |
| --- | --- |
| Wordmark | Space Grotesk Bold, tracking −0.035 em |
| UI | Inter Medium 14/20, headings Semibold 18/24, fallback system sans-serif |
| IDs, keycaps and coordinates | IBM Plex Mono Medium 12/18, tabular numbers, fallback monospace |
| Layout | 8 logical px inner and outer gaps, one master at 55%, matching `LayoutConfig` |
| Frame | Reserve 2 logical px inside each placement. Paint both on focus, one physical pixel when inactive. Focus changes never resize the client. |
| Corners | 8 logical px on windows, 12 on panels, 4 on keycaps. Square and unframed in fullscreen. |
| Panels | 4 px spacing grid, 16 px inset, 36 px rows, 8 px between icon and label |
| Depth | Floating windows and panels only. Black at 28%, offset (0, 6), 18 px blur. One three-level dual Kawase backdrop for glass. |

Scale type with user preferences. Snap shared edges once per output after scaling.
Keep client decoration ownership explicit. Avoid a second titlebar or clipping a
client's own controls. Draw the focus indicator in compositor chrome.

### Pulse

The permanent indicator is a **12 × 4 logical px** tab on the top edge, with its
left end cut at 45°. Start it just beyond the corner radius. Use the upper two pixels
of the outer gap as needed. With no clearance, draw it flush inside the frame.
The tab identifies focus in grayscale and survives a theme change.

| Trigger | Duration | Cubic Bézier (x1, y1, x2, y2) | Behavior |
| --- | ---: | --- | --- |
| New keyboard focus | 140 ms | (0.16, 1, 0.30, 1) | Set the tab immediately. A 24 px highlight travels from the cut along the top edge and fades. |
| Tile, swap, group | 160 ms | (0.22, 1, 0.36, 1) | Move between rectangles. Keep shared edges together. |
| Overview in / out | 200 / 140 ms | (0.33, 0, 0.20, 1) | Zoom around the active output. Reverse from the current transform. |
| HUD and palette | 100 ms | (0.20, 0, 0, 1) | Fade with at most 4 px vertical travel. |

Never animate pointer tracking. Retarget from the displayed frame, cancel stale
highlights on rapid navigation and stop requesting frames at rest. Reduced motion
sets every duration to zero. No idle heartbeat, flashing urgency or focus sound.

## One decision, four views

Proposed default bindings are remappable. Each view reads the same committed state.
The desktop frame marks keyboard focus. A hollow cursor marks an uncommitted choice.

| Surface | Interaction | What stays visible |
| --- | --- | --- |
| HUD | Enter the resize submap. Dismiss with Esc. | A compact strip at bottom center shows mode, current dimensions and bound keys. It persists until mode exit. |
| Overview | Super+Tab, arrows to preview, Enter to commit, Esc to cancel. | Each output keeps its geometry. Numbered workspaces show actual placements, tab counts and a separate scratchpad tray. |
| Command palette | Super+P, type an action, Enter to run. | A 560 px panel clamped to the output shows command, target and live binding. Disabled rows explain why. Confirm session exit. |
| Inspector | Hold Super+I for a read-only peek. Open **Inspect window** from the palette to step through history. | Anchor to the nearest free edge. Show the causing action or rule, changed fields and event number. Keep the selected client visible. |

A trace entry should fit in a bug report. For the existing picture-in-picture rule,
a proposed redacted inspector view reads like this.

```text
#0184   Window mapped                         win 27
        Matched title rule 03                 defaults
        Mode         tiled → floating
        Size         480 × 270
        Pinned       yes
        [←] Previous    [→] Next    [Esc] Live
```

Keep recent decisions in a bounded in-memory history. Omit titles, raw keys, clipboard
contents and pixels. Export only on request. Replay uses recorded decisions on a
detached state with all effects disabled. Label historical views **Replay** and show
the event number. Locking clears history and dismisses every surface.

## README art direction

Lead with the mark, wordmark, and a direct one-sentence description of what bloodline does. Follow with one sentence
describing the hybrid Wayland desktop and a link to the current release status.

Use one 16∶9 frame. Put an editor on the left, two terminals on the right and a
floating picture-in-picture window over the lower split. Align the inspector's cut
tab with the focused frame. Leave the opposite half quiet enough to read the layout.
Show the same scene in a short optional capture with one focus change and one
inspection. Supply a still and descriptive alt text. Label mockups as concepts until
the compositor can produce the shot.

**Voice.** Name the action, target and consequence. “Rule 03 pinned this window.”
“Line 18 has an unknown action. Previous bindings kept.” Reserve reliability claims
for published results. Blood's ownership checks and typed effects help isolate policy.
A model can establish a property within stated bounds. A crash-free run describes a
specific build and workload. Neither establishes that the C bridge or GPU cannot fail.
