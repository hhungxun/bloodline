'use strict';

const $ = selector => document.querySelector(selector);
const all = selector => [...document.querySelectorAll(selector)];
const click = (selector, callback) => all(selector).forEach(button => {
  button.addEventListener('click', () => callback(button));
});
const press = (selector, selected) => all(selector).forEach(button => {
  button.setAttribute('aria-pressed', button === selected);
});

// Keep the directory usable with both fragment navigation and ordinary scrolling.
const menu = $('#menu');
const isOpen = () => menu.getAttribute('aria-expanded') === 'true';
const closeMenu = () => menu.setAttribute('aria-expanded', 'false');
menu.addEventListener('click', () => menu.setAttribute('aria-expanded', !isOpen()));
click('nav a', closeMenu);
document.addEventListener('click', event => {
  if (!event.target.closest('aside')) closeMenu();
});
document.addEventListener('focusin', event => {
  if (!event.target.closest('aside')) closeMenu();
});
document.addEventListener('keydown', event => {
  if (event.key === 'Escape' && isOpen()) {
    closeMenu();
    menu.focus();
  }
});
const sections = all('main section');
const jumps = all('nav a[href^="#"]');
function markSection() {
  const active = sections.filter(section => !section.hidden && section.getBoundingClientRect().top <= 135).pop();
  for (const link of jumps) {
    if (link.hash.slice(1) === active?.id) link.setAttribute('aria-current', 'location');
    else link.removeAttribute('aria-current');
  }
}
window.addEventListener('scroll', markSection, { passive: true });
markSection();

click('[data-copy]', async button => {
  const code = document.getElementById(button.dataset.copy);
  try {
    await navigator.clipboard.writeText(code.textContent);
  } catch {
    const selection = window.getSelection();
    selection.selectAllChildren(code);
    if (!document.execCommand('copy')) {
      button.textContent = 'Copy manually';
      return;
    }
    selection.removeAllRanges();
  }
  clearTimeout(button.reset);
  button.textContent = 'Copied';
  button.classList.add('copied');
  button.reset = setTimeout(() => {
    button.textContent = 'Copy';
    button.classList.remove('copied');
  }, 1800);
});

const heart = $('#heart');
if (heart) {
  const motion = window.matchMedia('(prefers-reduced-motion: reduce)');
  const readings = [
    ['pulse', '140ms'], ['layout', 'dwindle'], ['bridge', 'wlroots 0.20'],
    ['gc', 'none'], ['protocol', 'wlr-layer-shell-v1'], ['protocol', 'xdg-shell'],
    ['protocol', 'cursor-shape-v1'], ['master', '55%'], ['inner gap', '8px']
  ];
  let index = 0;
  heart.addEventListener('pointermove', event => {
    if (motion.matches || event.pointerType === 'touch') return;
    const rect = heart.getBoundingClientRect();
    const x = ((event.clientX - rect.left) / rect.width - .5) * 14;
    const y = ((event.clientY - rect.top) / rect.height - .5) * 12;
    heart.style.setProperty('--x', x + 'px');
    heart.style.setProperty('--y', y + 'px');
  });
  heart.addEventListener('pointerleave', () => {
    heart.style.removeProperty('--x');
    heart.style.removeProperty('--y');
  });
  // Native button activation covers pointer, Return and Space without double firing.
  heart.addEventListener('click', () => {
    index = (index + 1) % readings.length;
    const [field, value] = readings[index];
    $('#readout span').textContent = field + ':';
    $('#readout').lastChild.textContent = ' ' + value;
    heart.classList.remove('pulsing');
    void heart.offsetWidth;
    heart.classList.add('pulsing');
  });
  heart.addEventListener('animationend', event => {
    if (event.target === heart) heart.classList.remove('pulsing');
  });
}

function setupPlayground() {
  const tiles = $('.tiles');
  const clients = all('.tiles .window');
  const pip = $('#pip');
  let focused = clients[0];
  let front = focused;

  // Follow layout.blood's long-axis BSP splits and distribute remainder pixels
  // to the first clients. The pinned player never participates in a split.
  function arrange() {
    const mode = tiles.dataset.mode;
    const gap = 8;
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

  function inspect(client) {
    focused = client;
    if (client !== pip) front = client;
    press('.window', client);
    arrange();
    $('#subject').textContent = $('.window[aria-pressed=true] .title').textContent;
    $('#decision').textContent = client === pip
      ? 'rule = title:Picture-in-Picture|float|pin'
      : 'app_id:' + client.dataset.app + ' → no matching rule → tile (' + tiles.dataset.mode + ')';
  }

  new ResizeObserver(arrange).observe(tiles);
  click('.window', inspect);
  click('[data-layout]', button => {
    tiles.dataset.mode = button.dataset.layout;
    press('[data-layout]', button);
    inspect(focused);
  });
  click('#pip-toggle', button => {
    pip.hidden = !pip.hidden;
    button.setAttribute('aria-pressed', !pip.hidden);
    inspect(pip.hidden ? front : pip);
  });
  click('#next', () => {
    const order = pip.hidden ? clients : [...clients, pip];
    inspect(order[(order.indexOf(focused) + 1) % order.length]);
  });
  inspect(focused);
}

function setupPresets() {
  const presets = {
    crimson: { width: 2, active: '#ff4769', inactive: '#686270', tab: '#ff8292', duration: 160, pulse: 140 },
    moon: { width: 4, active: '#ef164d', inactive: '#714048', tab: '#ffba65', duration: 220, pulse: 180 },
    zero: { width: 0, active: '#ff4769', inactive: '#686270', tab: '#ff8292', duration: 120, pulse: 100 },
    fast: { width: 1, active: '#ff8292', inactive: '#484550', tab: '#ff4769', duration: 80, pulse: 80 }
  };
  const preview = $('.preview');
  function applyPreset(button) {
    const p = presets[button.dataset.preset];
    press('[data-preset]', button);
    for (const [key, value] of Object.entries({
      bw: p.width + 'px', active: p.active, inactive: p.inactive, tab: p.tab,
      duration: p.duration + 'ms', pulse: p.pulse + 'ms'
    })) preview.style.setProperty('--' + key, value);
    preview.classList.toggle('no-tab', !p.width);
    $('#preset-code').textContent = [
      'border_width = ' + p.width,
      'border_active_color = ' + p.active,
      'border_inactive_color = ' + p.inactive,
      'border_pulse_color = ' + p.tab,
      'focus_tab = ' + Boolean(p.width),
      'animations_enabled = true',
      'animation_duration_ms = ' + p.duration,
      'pulse_duration_ms = ' + p.pulse
    ].join('\n');
    press('.sample', $('.sample[aria-pressed=false]'));
  }
  click('[data-preset]', applyPreset);
  click('.sample', button => press('.sample', button));
  applyPreset($('[data-preset]'));
}

function setupReference() {
  const search = $('#search');
  const entries = all('.rows dt').map(term => {
    const definition = term.nextElementSibling;
    const heading = term.closest('section').querySelector('h2');
    const text = [heading, term, definition].map(node => node.textContent).join(' ').toLowerCase();
    return { term, definition, text };
  });

  function filter() {
    const terms = search.value.toLowerCase().trim().split(/\s+/);
    let count = 0;
    for (const { term, definition, text } of entries) {
      term.hidden = definition.hidden = !terms.every(word => text.includes(word));
      if (!term.hidden) count++;
    }
    sections.forEach(section => { section.hidden = !section.querySelector('dt:not([hidden])'); });
    $('#count').textContent = count + ' / ' + entries.length;
    $('#empty').hidden = count > 0;
    $('#clear').hidden = search.value.length === 0;
    markSection();
  }
  function reset() {
    search.value = '';
    filter();
  }
  search.addEventListener('input', filter);
  click('#clear', () => { reset(); search.focus(); });
  click('nav a[href^="#"]', reset);
  document.addEventListener('keydown', event => {
    if (event.key === 'Escape' && document.activeElement === search) {
      if (search.value) reset();
      else search.blur();
    }
    if (event.key === '/' && !event.ctrlKey && !event.altKey && !event.metaKey && event.target !== search) {
      event.preventDefault();
      closeMenu();
      search.focus();
      search.select();
      search.scrollIntoView({ block: 'center' });
    }
  });
  filter();
  if (location.hash === '#search') search.focus();
}

if ($('.tiles')) setupPlayground();
if ($('.preview')) setupPresets();
if ($('#search')) setupReference();
