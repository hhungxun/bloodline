'use strict';

const $ = selector => document.querySelector(selector);
const all = selector => [...document.querySelectorAll(selector)];
const onClick = (selector, callback) => all(selector).forEach(el => el.addEventListener('click', () => callback(el)));
const press = (selector, chosen) => all(selector).forEach(el => el.setAttribute('aria-pressed', el === chosen));

const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const notice = $('#notice');
let noticeTimer;
function announce(message) {
  clearTimeout(noticeTimer);
  notice.textContent = message;
  noticeTimer = setTimeout(() => { notice.textContent = ''; }, 2300);
}

// A continuous scroll with an index that also works without scripting.
const links = all('.index a');
const plates = links.map(link => $(link.hash));
function markPlate() {
  const end = window.scrollY + innerHeight >= document.documentElement.scrollHeight - 2;
  const current = end ? plates.at(-1) : plates.findLast(plate => plate.getBoundingClientRect().top <= innerHeight * .4);
  links.forEach((link, index) => {
    if (plates[index] === current) link.setAttribute('aria-current', 'location');
    else link.removeAttribute('aria-current');
  });
}
window.addEventListener('scroll', markPlate, { passive: true });
window.addEventListener('resize', markPlate);
markPlate();

const grid = $('#grid-toggle');
onClick('#grid-toggle', () => {
  const overlay = $('.blueprint');
  overlay.hidden = !overlay.hidden;
  grid.setAttribute('aria-pressed', !overlay.hidden);
});

// I · The plate and its four references.
const beat = $('#beat');
const reticle = $('.reticle');
const legend = $('#legend');
const follow = $('#follow');
const prompt = legend.textContent;
const notes = [
  ['Pure Blood · Window policy and layouts', 'Core', '#ecosystem'],
  ['140 ms · A single flash on focus', 'Try Pulse', '#playground'],
  ['Super+I · Decision trace preview', 'Inspect', '#playground'],
  ['Live reload · Save to apply changes', 'Atlas', '#config']
];
const pins = all('.pin');
const leaders = all('.leaders g');
function heartbeat() {
  if (reduced.matches) return;
  const art = $('.engraving');
  const wave = $('.wave');
  for (const el of [art, wave]) el.getAnimations().forEach(animation => animation.cancel());
  art.animate([
    { transform: 'scale(1)' }, { transform: 'scale(1.045)', offset: .2 },
    { transform: 'scale(.995)', offset: .46 }, { transform: 'scale(1.018)', offset: .6 },
    { transform: 'scale(1)' }
  ], { duration: 600, easing: 'ease-out' });
  wave.animate([{ transform: 'scale(.33)', opacity: .9 }, { transform: 'scale(1)', opacity: 0 }],
    { duration: 750, easing: 'ease-out' });
}
let selected = -1;
function annotate(index) {
  selected = index;
  press('.pin', pins[index]);
  leaders.forEach((leader, i) => leader.classList.toggle('selected', i === index));
  const note = notes[index];
  legend.textContent = note ? note[0] : prompt;
  follow.hidden = !note;
  if (note) {
    follow.textContent = note[1] + ' →';
    follow.href = note[2];
  }
  heartbeat();
}
pins.forEach((pin, i) => {
  pin.addEventListener('click', () => annotate(selected === i ? -1 : i));
  leaders[i].querySelector('rect').addEventListener('click', () => pin.click());
});
beat.addEventListener('click', () => annotate(1));
beat.addEventListener('pointermove', event => {
  if (reduced.matches || event.pointerType === 'touch') return;
  const bounds = beat.getBoundingClientRect();
  const x = (event.clientX - bounds.left) / bounds.width - .5;
  const y = (event.clientY - bounds.top) / bounds.height - .5;
  reticle.style.transform = `translate(${x * 22}px,${y * 22}px) rotate(${x * 36}deg)`;
});
beat.addEventListener('pointerleave', () => { reticle.style.transform = ''; });
follow.addEventListener('click', () => {
  if (selected === 2) {
    focusWindow(pip);
    inspect(true);
  } else if (selected === 1) {
    inspect(false);
    focusWindow(front);
  }
});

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
  $('#decision').textContent = floating ? 'Title matched rule 03 · float and pin' :
    'No floating rule matched · apply ' + layoutNames();
  $('#mode').textContent = floating ? 'Floating' : 'Tiled';
  $('#pinned').textContent = floating ? 'Yes' : 'No';
}
function pulse(element) {
  element.classList.remove('pulsing');
  void element.offsetWidth;
  element.classList.add('pulsing');
}
function focusWindow(client) {
  focused = client;
  if (client !== pip) front = client;
  press('.window', client);
  arrange();
  pulse(client);
  updateDecision();
}
function inspect(show) {
  inspector.hidden = !show;
  toggle.setAttribute('aria-expanded', show);
  if (show) updateDecision();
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

// III · Generate the preview and the copyable config from the same values.
const presets = {
  crimson: { width: 2, active: '#ff4769', inactive: '#686270', tab: '#ff8292', showTab: true, duration: 160, pulse: 140 },
  moon: { width: 4, active: '#ef164d', inactive: '#714048', tab: '#ffba65', showTab: true, duration: 220, pulse: 180 },
  zero: { width: 0, active: '#ff4769', inactive: '#686270', tab: '#ff8292', showTab: false, duration: 120, pulse: 100 },
  fast: { width: 1, active: '#ff8292', inactive: '#484550', tab: '#ff4769', showTab: true, duration: 80, pulse: 80 }
};
const atlas = $('.atlas');
const samples = all('.sample');
function applyPreset(button) {
  const p = presets[button.dataset.preset];
  press('[data-preset]', button);
  for (const [name, value] of Object.entries({
    bw: p.width + 'px', active: p.active, inactive: p.inactive, tab: p.tab,
    duration: p.duration + 'ms', pulse: p.pulse + 'ms'
  })) atlas.style.setProperty('--' + name, value);
  atlas.classList.toggle('no-tab', !p.showTab);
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
  $('.timing').textContent = p.duration + ' ms / ' + p.pulse + ' ms pulse';
  pulse($('.sample[aria-pressed=true]'));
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
  sample.style.left = Math.max(0, Math.min(atlas.clientWidth - sample.offsetWidth, left)) + 'px';
  sample.style.top = Math.max(6, Math.min(atlas.clientHeight - sample.offsetHeight, top)) + 'px';
}
onClick('#reset', resetSamples);
new ResizeObserver(resetSamples).observe(atlas);
for (const sample of samples) {
  let drag;
  function activate() {
    press('.sample', sample);
    pulse(sample);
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

// V · Installation and reference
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
  if (event.key.toLowerCase() === 'g') grid.click();
  if (event.key === '/') {
    event.preventDefault();
    dialog.showModal();
  }
  if (event.key === 'Escape') {
    if (!inspector.hidden) inspect(false);
    else if (selected !== -1) annotate(-1);
    else if (!$('.blueprint').hidden) grid.click();
  }
});
