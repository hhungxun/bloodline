const bootBloodlineSite = () => {
  'use strict';

  /* 1. Subtle gothic crimson ember canvas (disabled on reduced motion) */
  const canvas = document.getElementById('ember-canvas');
  if (canvas && !window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
    const ctx = canvas.getContext('2d');
    let w = 0, h = 0;
    const embers = Array.from({ length: 34 }, () => ({
      x: Math.random(),
      y: Math.random(),
      r: 0.8 + Math.random() * 1.8,
      vy: 0.00018 + Math.random() * 0.00035,
      vx: (Math.random() - 0.5) * 0.00014,
      a: 0.14 + Math.random() * 0.35,
    }));
    const resize = () => {
      w = canvas.width = window.innerWidth;
      h = canvas.height = window.innerHeight;
    };
    resize();
    window.addEventListener('resize', resize, { passive: true });
    const tick = () => {
      ctx.clearRect(0, 0, w, h);
      for (const e of embers) {
        e.y -= e.vy;
        e.x += e.vx;
        if (e.y < -0.02) { e.y = 1.02; e.x = Math.random(); }
        ctx.beginPath();
        ctx.arc(e.x * w, e.y * h, e.r, 0, Math.PI * 2);
        ctx.fillStyle = `rgba(255, 71, 105, ${e.a})`;
        ctx.fill();
      }
      requestAnimationFrame(tick);
    };
    requestAnimationFrame(tick);
  }

  /* 2. Copy-to-clipboard buttons */
  document.querySelectorAll('[data-copy]').forEach((btn) => {
    btn.addEventListener('click', async () => {
      const target = document.getElementById(btn.dataset.copy);
      if (!target) return;
      try {
        await navigator.clipboard.writeText(target.textContent.trim());
        const prev = btn.textContent;
        btn.textContent = 'Copied ✓';
        setTimeout(() => { btn.textContent = prev; }, 1600);
      } catch {
        btn.textContent = 'Select & Copy';
      }
    });
  });

  /* 3. Interactive Wayland Desktop Simulator */
  const wmCanvas = document.getElementById('wm-canvas');
  const barTitle = document.getElementById('bar-title');
  const barCount = document.getElementById('bar-count');
  const traceHud = document.getElementById('trace-hud');
  const traceList = document.getElementById('trace-list');
  const launcherModal = document.getElementById('launcher-modal');
  const launcherInput = document.getElementById('launcher-input');
  const launcherList = document.getElementById('launcher-list');

  let layout = 'dwindle';
  let activeWs = 1;
  let nextId = 5;
  let seq = 1;

  const windows = [
    {
      id: 1, ws: 1, title: 'Fleam — wm.blood', floating: false,
      body: `<span class="hl">namespace</span> bloodline.wm\n\n<span class="dm">/// Pure Blood WM state machine</span>\n<span class="hl">pub fn</span> <span class="pk">WmState.relayout</span>(mut s) {\n  <span class="hl">let</span> rects = layout.compute(area, n, cfg)\n  <span class="dm">// Verified by pkg/verify proofs</span>\n}`
    },
    {
      id: 2, ws: 1, title: 'bterm — bloodline-welcome', floating: false,
      body: `<span class="pk">bloodline</span> <span class="dm">— First-Run Guide</span>\n\n<span class="hl">Mod+Return</span>  spawn bterm\n<span class="hl">Mod+D</span>       cycle layout\n<span class="hl">Mod+P</span>       bloodline-launcher\n<span class="hl">Mod+S</span>       special scratchpad`
    },
    {
      id: 3, ws: 1, title: 'bloodline-files — ~/bloodline', floating: false,
      body: `<span class="pk">~/bloodline</span> <span class="dm">(std.sys.Fs)</span>\n  ▸ c/bridge.c\n  ▸ layout.blood\n  ▸ wm.blood\n  ▸ welcome.blood\n  ▸ bloodline.conf`
    },
    {
      id: 4, ws: 1, title: 'Picture-in-Picture', floating: true,
      body: `<span class="hl">● PINNED FLOATING</span>\n<span class="dm">rule: title:Picture-in-Picture</span>\n<span class="pk">480 × 270</span> · pinned across ws`
    },
    {
      id: 90, ws: 0, title: 'Scratchpad — bterm (ws 0)', floating: true,
      body: `<span class="pk">Special Scratchpad (Mod+S)</span>\n\n$ blctl ping\n<span class="hl">pong</span>\n$ blctl config check\n<span class="hl">ok: 0 errors</span>`
    },
  ];
  let focusedId = 1;
  const traces = [];

  const logTrace = (event, detail) => {
    traces.unshift({ n: seq++, event, detail, ws: activeWs });
    if (traces.length > 18) traces.pop();
    renderTrace();
  };

  const renderTrace = () => {
    if (!traceList) return;
    traceList.innerHTML = traces.map((t) =>
      `<li><strong>#${String(t.n).padStart(3, '0')} ${t.event}</strong><br>ws=${t.ws} · ${t.detail}</li>`
    ).join('');
  };

  const computeTiledRects = (count, W, H, gap, mode) => {
    const rects = [];
    if (count === 0) return rects;
    const x0 = gap, y0 = gap, w0 = W - gap * 2, h0 = H - gap * 2;
    if (mode === 'monocle' || count === 1) {
      for (let i = 0; i < count; i++) rects.push({ x: x0, y: y0, w: w0, h: h0 });
      return rects;
    }
    if (mode === 'columns') {
      const cw = (w0 - gap * (count - 1)) / count;
      for (let i = 0; i < count; i++) rects.push({ x: x0 + i * (cw + gap), y: y0, w: cw, h: h0 });
      return rects;
    }
    if (mode === 'master') {
      const mw = w0 * 0.56 - gap / 2;
      const sx = x0 + mw + gap;
      const sw = w0 - mw - gap;
      rects.push({ x: x0, y: y0, w: mw, h: h0 });
      const sh = (h0 - gap * (count - 2)) / (count - 1);
      for (let i = 1; i < count; i++) {
        rects.push({ x: sx, y: y0 + (i - 1) * (sh + gap), w: sw, h: sh });
      }
      return rects;
    }
    // Dwindle BSP
    let rx = x0, ry = y0, rw = w0, rh = h0;
    for (let i = 0; i < count; i++) {
      if (i === count - 1) {
        rects.push({ x: rx, y: ry, w: rw, h: rh });
      } else if (rw >= rh) {
        const half = (rw - gap) * 0.55;
        rects.push({ x: rx, y: ry, w: half, h: rh });
        rx += half + gap;
        rw -= half + gap;
      } else {
        const half = (rh - gap) * 0.55;
        rects.push({ x: rx, y: ry, w: rw, h: half });
        ry += half + gap;
        rh -= half + gap;
      }
    }
    return rects;
  };

  const renderDesktop = (pulseId = null) => {
    if (!wmCanvas) return;
    const W = wmCanvas.clientWidth || 960;
    const H = wmCanvas.clientHeight || 440;
    const visible = windows.filter((w) => w.ws === activeWs || (w.floating && w.id === 4 && activeWs !== 0));
    const tiled = visible.filter((w) => !w.floating);
    const rects = computeTiledRects(tiled.length, W, H, 10, layout);

    wmCanvas.innerHTML = '';
    tiled.forEach((win, i) => {
      const r = rects[i];
      wmCanvas.appendChild(makeWindowEl(win, r, pulseId === win.id));
    });

    visible.filter((w) => w.floating).forEach((win, idx) => {
      const r = win.ws === 0
        ? { x: W * 0.18, y: H * 0.16, w: W * 0.64, h: H * 0.66 }
        : { x: W - 268 - idx * 24, y: H - 156 - idx * 20, w: 250, h: 138 };
      wmCanvas.appendChild(makeWindowEl(win, r, pulseId === win.id));
    });

    const names = { dwindle: 'Dwindle BSP', master: 'Master–Stack', columns: 'Columns', monocle: 'Monocle' };
    if (barTitle) barTitle.textContent = `bloodline · ${names[layout]} · ${activeWs === 0 ? 'Scratchpad' : 'Workspace ' + activeWs}`;
    if (barCount) barCount.textContent = `${visible.length} win`;
  };

  const makeWindowEl = (win, rect, pulse) => {
    const el = document.createElement('div');
    el.className = 'wm-win' + (win.id === focusedId ? ' focused' : '') + (win.floating ? ' floating' : '') + (pulse ? ' pulsing' : '');
    el.style.left = `${rect.x}px`;
    el.style.top = `${rect.y}px`;
    el.style.width = `${Math.max(120, rect.w)}px`;
    el.style.height = `${Math.max(90, rect.h)}px`;
    el.innerHTML = `
      <span class="focus-tab"></span>
      <div class="win-head">
        <span>${win.title}</span>
        <button class="win-close" aria-label="Close ${win.title}">×</button>
      </div>
      <div class="win-body">${win.body}</div>
    `;
    el.addEventListener('click', (e) => {
      if (e.target.closest('.win-close')) {
        const idx = windows.findIndex((x) => x.id === win.id);
        if (idx >= 0) windows.splice(idx, 1);
        logTrace('window.unmapped', `closed win#${win.id}`);
        const rem = windows.find((x) => x.ws === activeWs);
        focusedId = rem ? rem.id : 0;
        renderDesktop(focusedId);
        return;
      }
      if (focusedId !== win.id) {
        focusedId = win.id;
        logTrace('focus.pulse', `focused win#${win.id} (140ms pulse)`);
        renderDesktop(win.id);
      }
    });
    return el;
  };

  // Layout buttons
  document.querySelectorAll('[data-layout]').forEach((btn) => {
    btn.addEventListener('click', () => {
      layout = btn.dataset.layout;
      document.querySelectorAll('[data-layout]').forEach((b) => b.classList.toggle('active', b === btn));
      logTrace('layout.changed', `switched to ${layout}`);
      renderDesktop(focusedId);
    });
  });

  // Workspace strip
  document.querySelectorAll('#ws-strip .ws').forEach((btn) => {
    btn.addEventListener('click', () => {
      activeWs = Number(btn.dataset.ws);
      document.querySelectorAll('#ws-strip .ws').forEach((b) => b.classList.toggle('active', b === btn));
      logTrace('workspace.switch', activeWs === 0 ? 'toggled special scratchpad' : `switched to ws ${activeWs}`);
      const first = windows.find((w) => w.ws === activeWs);
      if (first) focusedId = first.id;
      renderDesktop(focusedId);
    });
  });

  // Spawn & Float buttons
  const spawnTemplates = [
    { title: 'bterm — bgrep', body: `<span class="pk">$ bgrep "Pulse" *.blood</span>\nanim.blood:116: trigger_focus_pulse\nmain.blood:142: focus_pulse_progress` },
    { title: 'Blood Browser — blood-lang.org', body: `<span class="hl">blood-browser</span> <span class="dm">(zero Chromium)</span>\n\nRendered in 14ms · 26 MB binary` },
    { title: 'blctl — IPC monitor', body: `<span class="pk">$ blctl monitors</span>\n[{"id":1,"name":"DP-1","ws":1}]` },
  ];
  document.getElementById('btn-spawn')?.addEventListener('click', () => {
    const tpl = spawnTemplates[nextId % spawnTemplates.length];
    const id = nextId++;
    windows.push({ id, ws: activeWs === 0 ? 1 : activeWs, title: `${tpl.title} #${id}`, floating: false, body: tpl.body });
    if (activeWs === 0) activeWs = 1;
    focusedId = id;
    logTrace('window.mapped', `spawned win#${id} (${layout})`);
    renderDesktop(id);
  });

  document.getElementById('btn-float')?.addEventListener('click', () => {
    const win = windows.find((w) => w.id === focusedId);
    if (!win) return;
    win.floating = !win.floating;
    logTrace('window.mode', `win#${win.id} -> ${win.floating ? 'floating' : 'tiled'}`);
    renderDesktop(win.id);
  });

  // Decision Trace HUD
  const toggleInspector = (force) => {
    if (!traceHud) return;
    const open = typeof force === 'boolean' ? force : traceHud.hidden;
    traceHud.hidden = !open;
    document.getElementById('btn-inspector')?.classList.toggle('active', open);
  };
  document.getElementById('btn-inspector')?.addEventListener('click', () => toggleInspector());
  document.getElementById('trace-close')?.addEventListener('click', () => toggleInspector(false));

  // Launcher Command Palette
  const launcherCatalog = [
    { name: 'bterm (Blood native terminal)', cat: 'blood-ecosystem', run: () => document.getElementById('btn-spawn')?.click() },
    { name: 'Fleam (Blood code editor)', cat: 'blood-ecosystem', run: () => document.getElementById('btn-spawn')?.click() },
    { name: 'Blood Browser (headless)', cat: 'blood-ecosystem', run: () => document.getElementById('btn-spawn')?.click() },
    { name: 'Layout: Dwindle BSP', cat: 'wm-action', run: () => document.querySelector('[data-layout="dwindle"]')?.click() },
    { name: 'Layout: Master–Stack', cat: 'wm-action', run: () => document.querySelector('[data-layout="master"]')?.click() },
    { name: 'Layout: Columns', cat: 'wm-action', run: () => document.querySelector('[data-layout="columns"]')?.click() },
    { name: 'Layout: Monocle', cat: 'wm-action', run: () => document.querySelector('[data-layout="monocle"]')?.click() },
    { name: 'Inspect Decision Trace (Super+I)', cat: 'wm-action', run: () => toggleInspector(true) },
    { name: 'Toggle Special Scratchpad (Mod+S)', cat: 'wm-action', run: () => document.querySelector('[data-ws="0"]')?.click() },
  ];

  const renderLauncher = (q = '') => {
    if (!launcherList) return;
    const ql = q.toLowerCase();
    const hits = launcherCatalog.filter((c) => c.name.toLowerCase().includes(ql) || c.cat.includes(ql));
    launcherList.innerHTML = '';
    hits.forEach((item) => {
      const li = document.createElement('li');
      li.innerHTML = `<span>${item.name}</span><small>${item.cat}</small>`;
      li.addEventListener('click', () => {
        launcherModal.hidden = true;
        item.run();
      });
      launcherList.appendChild(li);
    });
  };

  const openLauncher = () => {
    if (!launcherModal) return;
    launcherModal.hidden = false;
    launcherInput.value = '';
    renderLauncher('');
    launcherInput.focus();
  };
  document.getElementById('btn-launcher')?.addEventListener('click', openLauncher);
  document.getElementById('launcher-close')?.addEventListener('click', () => { launcherModal.hidden = true; });
  launcherInput?.addEventListener('input', () => renderLauncher(launcherInput.value));
  document.addEventListener('keydown', (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') {
      e.preventDefault();
      openLauncher();
    } else if (e.key === 'Escape' && launcherModal && !launcherModal.hidden) {
      launcherModal.hidden = true;
    }
  });

  /* 4. Live Config Presets Preview */
  const presets = {
    crimson: {
      bw: '2px', active: '#ff4769', inactive: '#686270', tab: '#ff8292', showTab: true, gap: '12px', dur: '160', pulse: '140',
      code: `layout = dwindle\nouter_gap = 8\ninner_gap = 8\n\nborder_width = 2\nborder_active_color = #ff4769\nborder_inactive_color = #686270\nborder_pulse_color = #ff8292\nfocus_tab = true\n\nanimations_enabled = true\nanimation_duration_ms = 160\npulse_duration_ms = 140`
    },
    bloodmoon: {
      bw: '3px', active: '#ef164d', inactive: '#3a2430', tab: '#ffba65', showTab: true, gap: '16px', dur: '220', pulse: '180',
      code: `layout = dwindle\nouter_gap = 12\ninner_gap = 12\n\nborder_width = 3\nborder_active_color = #ef164d\nborder_inactive_color = #3a2430\nborder_pulse_color = #ffba65\nfocus_tab = true\n\nanimations_enabled = true\nanimation_duration_ms = 220\npulse_duration_ms = 180`
    },
    minimal: {
      bw: '0px', active: 'transparent', inactive: 'transparent', tab: '#ff4769', showTab: true, gap: '6px', dur: '120', pulse: '100',
      code: `layout = master\nouter_gap = 4\ninner_gap = 4\n\nborder_width = 0\nfocus_tab = true\n\nanimations_enabled = true\nanimation_duration_ms = 120\npulse_duration_ms = 100`
    },
    snappy: {
      bw: '2px', active: '#ff8292', inactive: '#484550', tab: '#ff4769', showTab: true, gap: '8px', dur: '80', pulse: '80',
      code: `layout = columns\nouter_gap = 8\ninner_gap = 8\n\nborder_width = 2\nborder_active_color = #ff8292\nborder_inactive_color = #484550\nborder_pulse_color = #ff4769\nfocus_tab = true\n\nanimations_enabled = true\nanimation_duration_ms = 80\npulse_duration_ms = 80`
    }
  };

  document.querySelectorAll('[data-preset]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const p = presets[btn.dataset.preset];
      if (!p) return;
      document.querySelectorAll('[data-preset]').forEach((b) => b.classList.toggle('active', b === btn));
      const codeEl = document.getElementById('config-preview');
      const stage = document.getElementById('config-stage');
      const winA = document.getElementById('preview-win-a');
      const winB = document.getElementById('preview-win-b');
      const tab = document.getElementById('preview-tab');
      const badge = document.getElementById('config-status');
      if (codeEl) codeEl.textContent = p.code;
      if (stage) stage.style.gap = p.gap;
      if (winA) { winA.style.borderWidth = p.bw; winA.style.borderColor = p.active; }
      if (winB) { winB.style.borderWidth = p.bw; winB.style.borderColor = p.inactive; }
      if (tab) { tab.style.display = p.showTab ? 'block' : 'none'; tab.style.background = p.tab; }
      if (badge) {
        badge.textContent = `saved · ${p.dur}ms`;
        setTimeout(() => { badge.textContent = 'auto-reloaded'; }, 1200);
      }
    });
  });

  /* 5. Install Tabs */
  document.querySelectorAll('[data-tab]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const tab = btn.dataset.tab;
      document.querySelectorAll('[data-tab]').forEach((b) => {
        const on = b === btn;
        b.classList.toggle('active', on);
        b.setAttribute('aria-selected', String(on));
      });
      ['quick', 'fedora', 'arch', 'source'].forEach((id) => {
        const el = document.getElementById(`tab-${id}`);
        if (el) el.hidden = id !== tab;
      });
    });
  });

  /* Clock & Initial Render */
  const updateClock = () => {
    const el = document.getElementById('bar-clock');
    if (el) el.textContent = new Date().toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', hour12: false });
  };
  updateClock();
  setInterval(updateClock, 30000);

  logTrace('window.mapped', 'win#4 Picture-in-Picture -> floating, pinned');
  logTrace('config.loaded', 'bloodline.conf (dwindle, 140ms pulse)');
  renderDesktop();
  window.addEventListener('resize', () => renderDesktop(), { passive: true });
};

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', bootBloodlineSite);
} else {
  bootBloodlineSite();
}
