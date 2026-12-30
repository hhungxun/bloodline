'use strict';

const $ = selector => document.querySelector(selector);
const all = selector => [...document.querySelectorAll(selector)];
const onClick = (selector, callback) => all(selector).forEach(el => el.addEventListener('click', () => callback(el)));
const press = (selector, chosen) => all(selector).forEach(el => el.setAttribute('aria-pressed', el === chosen));

const notice = $('#notice');
let noticeTimer;
function announce(message) {
  clearTimeout(noticeTimer);
  notice.textContent = message;
  noticeTimer = setTimeout(() => { notice.textContent = ''; }, 2300);
}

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

const inspector = $('#trace');
const toggle = $('#inspect-toggle');
const layoutNames = () => $('[data-layout][aria-pressed=true]').textContent;
function updateDecision() {
  const floating = focused === pip;
  $('#subject').textContent = focused.querySelector('.title, .video-label').textContent;
  $('#decision').textContent = floating
    ? 'rule = title:Picture-in-Picture|float|pin'
    : 'No floating rule matched.';
  $('#mode').textContent = floating
    ? 'This title matches a rule in bloodline.conf. The window floats and stays pinned across workspaces.'
    : 'The window tiles in the ' + layoutNames() + ' layout.';
}
function focusWindow(client) {
  focused = client;
  if (client !== pip) front = client;
  press('.window', client);
  arrange();
  updateDecision();
}
function inspect(show) {
  inspector.hidden = !show;
  toggle.setAttribute('aria-expanded', show);
  if (show) {
    updateDecision();
    inspector.scrollIntoView({ block: 'nearest' });
  }
}
onClick('[data-layout]', button => {
  tiles.dataset.mode = button.dataset.layout;
  press('[data-layout]', button);
  arrange();
  updateDecision();
});
onClick('.window', focusWindow);
onClick('#cycle', () => {
  focusWindow(windows[(windows.indexOf(focused) + 1) % windows.length]);
  announce('Focused ' + $('#subject').textContent);
});
toggle.addEventListener('click', () => inspect(inspector.hidden));
onClick('#dismiss', () => {
  inspect(false);
  toggle.focus({ preventScroll: true });
});

// Generate the preview and the copyable config from the same values.
const presets = {
  crimson: { width: 2, active: '#ff4769', inactive: '#686270', tab: '#ff8292', showTab: true, duration: 160, pulse: 140 },
  moon: { width: 4, active: '#ef164d', inactive: '#714048', tab: '#ffba65', showTab: true, duration: 220, pulse: 180 },
  zero: { width: 0, active: '#ff4769', inactive: '#686270', tab: '#ff8292', showTab: false, duration: 120, pulse: 100 },
  fast: { width: 1, active: '#ff8292', inactive: '#484550', tab: '#ff4769', showTab: true, duration: 80, pulse: 80 }
};
const preview = $('.preview');
const samples = all('.sample');
function applyPreset(button) {
  const p = presets[button.dataset.preset];
  press('[data-preset]', button);
  for (const [name, value] of Object.entries({
    bw: p.width + 'px', active: p.active, inactive: p.inactive, tab: p.tab,
    duration: p.duration + 'ms'
  })) preview.style.setProperty('--' + name, value);
  preview.classList.toggle('no-tab', !p.showTab);
  $('#preset-code').textContent = [
    'border_width = ' + p.width,
    'border_active_color = ' + p.active,
    'border_inactive_color = ' + p.inactive,
    'border_pulse_color = ' + p.tab,
    'focus_tab = ' + p.showTab,
    'animations_enabled = true',
    'animation_duration_ms = ' + p.duration,
    'pulse_duration_ms = ' + p.pulse
  ].join('\n');
}
onClick('[data-preset]', applyPreset);
applyPreset($('[data-preset]'));

function resetSamples() {
  for (const sample of samples) {
    sample.style.left = '';
    sample.style.top = '';
  }
}
function moveSample(sample, left, top) {
  sample.style.left = Math.max(0, Math.min(preview.clientWidth - sample.offsetWidth, left)) + 'px';
  sample.style.top = Math.max(6, Math.min(preview.clientHeight - sample.offsetHeight, top)) + 'px';
}
onClick('#reset', resetSamples);
new ResizeObserver(resetSamples).observe(preview);
for (const sample of samples) {
  let drag;
  function activate() {
    press('.sample', sample);
  }
  sample.addEventListener('click', event => {
    if (!event.detail) activate();
  });
  sample.addEventListener('pointerdown', event => {
    if (!event.isPrimary || event.button !== 0) return;
    activate();
    drag = { x: event.clientX - sample.offsetLeft, y: event.clientY - sample.offsetTop };
    sample.setPointerCapture(event.pointerId);
    sample.classList.add('dragging');
  });
  sample.addEventListener('pointermove', event => {
    if (drag && sample.hasPointerCapture(event.pointerId)) {
      moveSample(sample, event.clientX - drag.x, event.clientY - drag.y);
    }
  });
  sample.addEventListener('lostpointercapture', () => {
    drag = null;
    sample.classList.remove('dragging');
  });
  sample.addEventListener('keydown', event => {
    const delta = { ArrowUp: [0,-16], ArrowDown: [0,16], ArrowLeft: [-16,0], ArrowRight: [16,0] }[event.key];
    if (!delta) return;
    event.preventDefault();
    activate();
    moveSample(sample, sample.offsetLeft + delta[0], sample.offsetTop + delta[1]);
  });
}

// Installation and reference
onClick('[data-copy]', async button => {
  const source = document.getElementById(button.dataset.copy);
  try {
    await navigator.clipboard.writeText(source.textContent);
    announce(button.dataset.copy === 'command' ? 'Installer copied' : 'Config copied');
  } catch {
    const range = document.createRange();
    range.selectNodeContents(source);
    const selection = getSelection();
    selection.removeAllRanges();
    selection.addRange(range);
    announce('Text selected. Use your device’s Copy command.');
  }
});

const bindings = [
  ['Open terminal (bterm)', 'Mod+Return'], ['App launcher', 'Mod+P'],
  ['Cycle layout', 'Mod+D'], ['Directional focus', 'Mod+Arrows'], ['Swap windows', 'Mod+Shift+Arrows'],
  ['Close window', 'Mod+Q'], ['Cycle focus', 'Mod+J / K / Tab'],
  ['Toggle floating', 'Mod+Space'], ['Toggle fullscreen', 'Mod+F'],
  ['Special scratchpad', 'Mod+S'], ['Tabbed window group', 'Mod+G / N'],
  ['Resize submap', 'Mod+R'], ['Switch / move workspace', 'Mod+1–9 / Shift'],
  ['Reload config', 'Mod+Shift+C'], ['First-run tutorial', 'Mod+/'],
  ['Move / resize', 'Mod+LMB / RMB drag'], ['Quit bloodline', 'Mod+Esc']
];
for (const [action, binding] of bindings) {
  $('#bindings').insertAdjacentHTML('beforeend', '<dt>' + action + '</dt><dd><kbd>' + binding + '</kbd></dd>');
}

const dialog = $('dialog');
onClick('.keys', () => dialog.showModal());
onClick('#close-keys', () => dialog.close());
dialog.addEventListener('click', event => {
  const box = dialog.getBoundingClientRect();
  if (event.clientX < box.left || event.clientX > box.right ||
      event.clientY < box.top || event.clientY > box.bottom) dialog.close();
});
document.addEventListener('keydown', event => {
  if (event.repeat || event.defaultPrevented || dialog.open || event.altKey || event.ctrlKey ||
      event.target.matches('input, textarea, select, [contenteditable]')) return;
  if (event.metaKey) {
    if (event.key.toLowerCase() === 'i' && $('#playground').getBoundingClientRect().top < innerHeight &&
        $('#playground').getBoundingClientRect().bottom > 0) {
      event.preventDefault();
      inspect(inspector.hidden);
    }
    return;
  }
  if (event.key === '/') {
    event.preventDefault();
    dialog.showModal();
  }
  if (event.key === 'Escape' && !inspector.hidden) inspect(false);
});
