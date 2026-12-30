'use strict';

const $ = selector => document.querySelector(selector);
const all = selector => [...document.querySelectorAll(selector)];
const onClick = (selector, callback) => all(selector).forEach(el => el.addEventListener('click', () => callback(el)));
const press = (selector, chosen) => all(selector).forEach(el => el.setAttribute('aria-pressed', el === chosen));

const menu = $('#menu');
function setMenu(open) {
  menu.setAttribute('aria-expanded', open);
  $('#navigation').classList.toggle('open', open);
}
onClick('#menu', () => setMenu(menu.getAttribute('aria-expanded') !== 'true'));
document.addEventListener('click', event => {
  if (!menu.contains(event.target)) setMenu(false);
});

const sections = all('main section');
const navLinks = all('nav a');
function markSection() {
  const active = sections.filter(section => section.getBoundingClientRect().top <= innerHeight * .35).pop();
  const hash = '#' + (active || sections[0]).id;
  for (const link of navLinks) {
    if (link.hash === hash) link.setAttribute('aria-current', 'location');
    else link.removeAttribute('aria-current');
  }
}
window.addEventListener('scroll', markSection, { passive: true });
markSection();

// Compute placements in logical pixels like layout.blood, including the remainder
// on the first children. The pinned client stays outside the tiling tree.
const tiles = $('.tiles');
const clients = all('.tiles .window');
const windows = all('.window');
const pip = $('.pip');
const gap = 8;
let focused = pip;
let front = clients[0];

function arrange() {
  const mode = tiles.dataset.mode;
  let width = tiles.clientWidth, height = tiles.clientHeight, x = 0, y = 0;
  clients.forEach((client, index) => {
    let w = width, h = height;
    const remaining = clients.length - index;
    if (remaining > 1 && mode !== 'monocle') {
      const splitX = mode === 'columns' || (mode === 'master' ? !index : width >= height);
      const equal = mode === 'columns' || (mode === 'master' && index > 0);
      const size = splitX ? width : height;
      const cut = equal
        ? Math.ceil((size - (remaining - 1) * gap) / remaining)
        : Math.floor((size - gap) * .55);
      if (splitX) w = cut;
      else h = cut;
    }
    Object.assign(client.style, {
      left: x + 'px', top: y + 'px', width: w + 'px', height: h + 'px'
    });
    client.hidden = mode === 'monocle' && client !== front;
    if (w < width) { x += w + gap; width -= w + gap; }
    if (h < height) { y += h + gap; height -= h + gap; }
  });
}
new ResizeObserver(arrange).observe(tiles);
arrange();

onClick('[data-layout]', button => {
  tiles.dataset.mode = button.dataset.layout;
  press('[data-layout]', button);
  arrange();
  $('#announce').textContent = button.textContent + ' layout';
});

function focusWindow(client) {
  focused = client;
  if (client !== pip) {
    front = client;
    if (!inspector.hidden) inspect(false);
  }
  press('.window', client);
  arrange();
  for (const item of windows) item.classList.remove('pulsing');
  // Restart the one-shot highlight, including repeated clicks on the same client.
  void client.offsetWidth;
  client.classList.add('pulsing');
  $('#announce').textContent = client.getAttribute('aria-label');
}
onClick('.window', focusWindow);
onClick('#cycle', () => focusWindow(windows[(windows.indexOf(focused) + 1) % windows.length]));

const inspector = $('#trace');
const toggle = $('#inspect-toggle');
function inspect(show) {
  toggle.setAttribute('aria-pressed', show);
  inspector.hidden = !show;
  if (show) {
    focusWindow(pip);
    $('#announce').textContent = 'Picture-in-Picture. Matched title rule 03. Mode tiled to floating. 480 by 270. Pinned.';
  }
}
onClick('#inspect-toggle', () => inspect(inspector.hidden));
onClick('#dismiss', () => { inspect(false); toggle.focus({ preventScroll: true }); });

const milestones = [
  ['v0.1', 'Working compositor', 'Boot nested, headless or on a TTY. Tile and float real Wayland windows, switch workspaces and move focus between clients.'],
  ['v0.2', 'Window policy', 'Split four windows, adjust a branch, group tabs and restore a scratchpad. Keep every client reachable when a display disconnects.'],
  ['v0.3', 'Desktop protocols', 'Run native and X11 apps together. Test clipboard sharing, mixed-scale displays, screen capture, session lock and resume.'],
  ['v0.4', 'Visual engine', 'Trace a focus change from the cut corner to the rule that caused it. Verify the overview, palette and inspector with motion disabled.'],
  ['v0.5', 'Configuration, IPC and replay', 'Reload settings without losing the previous configuration on error. Export a redacted trace and replay decisions offline without affecting live windows.'],
  ['v0.8', 'Release hardening', 'Check focus and placement invariants, reproduce failures in CI and test a packaged login session on a clean Fedora system.'],
  ['v1.0.0', 'Stable release', 'Publish the compatibility contract and release evidence for a full workday across two displays, including sharing, locking, resuming and replay.']
];
for (const [index, [version, title, description]] of milestones.entries()) {
  const item = document.createElement('details');
  item.dataset.status = index === 0 ? 'current' : 'planned';
  item.open = index === 0;
  item.innerHTML = '<summary><code>' + version + '</code>' + title +
    '<span class="eyebrow">' + (index === 0 ? 'Baseline' : 'Target') + '</span></summary><p>' + description + '</p>';
  $('#milestones').append(item);
}
onClick('[data-filter]', button => {
  press('[data-filter]', button);
  for (const item of all('#milestones details')) {
    item.hidden = button.dataset.filter !== 'all' && item.dataset.status !== button.dataset.filter;
  }
});

const bindings = [
  ['Open terminal', 'Mod + Return'], ['Close window', 'Mod + Q'],
  ['Cycle focus', 'Mod + J / K / Tab'], ['Toggle floating', 'Mod + Space'],
  ['Toggle fullscreen', 'Mod + F'], ['Promote to master', 'Mod + M'],
  ['Shrink / grow master', 'Mod + H / L'], ['Switch workspace', 'Mod + 1–9'],
  ['Move to workspace', 'Mod + Shift + 1–9'], ['Focus next monitor', 'Mod + O'],
  ['Move / resize', 'Mod + LMB / RMB drag'], ['Quit bloodline', 'Mod + Esc'], ['Alternate quit', 'Mod + Shift + E']
];
for (const [action, binding] of bindings) {
  $('#bindings').insertAdjacentHTML('beforeend', '<dt>' + action + '</dt><dd><kbd>' + binding + '</kbd></dd>');
}

const drawer = $('dialog');
function showPage(page) {
  $('#install').hidden = page !== 'install';
  $('#keys').hidden = page !== 'keys';
  press('.drawer-head [data-page]', $('.drawer-head [data-page="' + page + '"]'));
  if (!drawer.open) drawer.showModal();
  $('.drawer-head [aria-pressed=true]').focus();
  drawer.scrollTop = 0;
}
onClick('[data-open]', button => showPage(button.dataset.open));
onClick('[data-page]', button => showPage(button.dataset.page));
onClick('#close-drawer', () => drawer.close());
drawer.addEventListener('click', event => {
  if (event.target === drawer) drawer.close();
});

let copyReset;
onClick('#copy-command', async button => {
  const label = button.querySelector('span');
  const commands = $('#commands');
  try {
    await navigator.clipboard.writeText(commands.textContent);
    label.textContent = 'Copied';
  } catch {
    // Some browsers restrict async clipboard access on file:// pages.
    const range = document.createRange();
    range.selectNodeContents(commands);
    const selection = getSelection();
    selection.removeAllRanges();
    selection.addRange(range);
    let copied = false;
    try { copied = document.execCommand('copy'); } catch { /* Leave the commands selected. */ }
    if (copied) {
      selection.removeAllRanges();
      label.textContent = 'Copied';
    } else label.textContent = 'Selected — copy manually';
  }
  clearTimeout(copyReset);
  copyReset = setTimeout(() => { label.textContent = 'Copy'; }, 2400);
});

document.addEventListener('keydown', event => {
  if (drawer.open || event.repeat) return;
  if (event.key === 'Escape') {
    if (menu.getAttribute('aria-expanded') === 'true') {
      setMenu(false);
      menu.focus();
    } else if (!inspector.hidden) {
      inspect(false);
      toggle.focus({ preventScroll: true });
    }
  }
  if (event.metaKey && !event.altKey && !event.ctrlKey && !event.shiftKey && event.key.toLowerCase() === 'i') {
    event.preventDefault();
    inspect(inspector.hidden);
    if (!inspector.hidden) $('.desktop').scrollIntoView({ block: 'center' });
  }
});
