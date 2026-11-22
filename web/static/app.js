/* asmopt web front end: router, playground, results, Kites runner. Plain JS, no build step. */
(function () {
  'use strict';

  // ================================================================ helpers
  const $ = (sel, root) => (root || document).querySelector(sel);
  const $$ = (sel, root) => Array.from((root || document).querySelectorAll(sel));
  const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const num = v => (typeof v === 'number' && isFinite(v)) ? v : 0;

  function fmtCount(v) {
    const r = Math.round(num(v));
    return (r < 0 ? '-' : '') + Math.abs(r).toLocaleString('en-US');
  }
  // same steps as CycleEstimator::formatTime
  function fmtTime(us) {
    us = num(us);
    if (us < 1) return (us * 1000).toFixed(1) + ' ns';
    if (us < 1000) return us.toFixed(2) + ' µs';
    if (us < 1e6) return (us / 1000).toFixed(2) + ' ms';
    return (us / 1e6).toFixed(2) + ' s';
  }
  function fmtPct(before, after) {
    if (before <= 0 || Math.round(after - before) === 0) return '';
    const p = 100 * (after - before) / before;
    return (p > 0 ? '+' : '') + p.toFixed(1) + '%';
  }
  function plural(n, word, many) { return `${n} ${n === 1 ? word : (many || word + 's')}`; }

  const store = {
    get(key, fallback) {
      try { const v = localStorage.getItem('asmopt.' + key); return v == null ? fallback : JSON.parse(v); } catch (e) { return fallback; }
    },
    set(key, value) {
      try { localStorage.setItem('asmopt.' + key, JSON.stringify(value)); } catch (e) { /* private mode, quota: ignore */ }
    },
  };

  function toast(msg, isError) {
    const host = $('#toast-host');
    const el = document.createElement('div');
    el.className = 'toast' + (isError ? ' err' : '');
    el.textContent = msg;
    host.appendChild(el);
    setTimeout(() => el.remove(), isError ? 6000 : 3000);
  }

  function debounce(fn, ms) {
    let t = 0;
    return (...args) => { clearTimeout(t); t = setTimeout(() => fn(...args), ms); };
  }

  // ================================================================ API
  class ApiError extends Error {
    constructor(message, kind) { super(message); this.kind = kind; }   // kind: 'network' | 'http' | 'timeout' | 'abort'
  }

  async function api(path, body, opts) {
    opts = opts || {};
    const ctrl = new AbortController();
    const limit = opts.timeoutMs || 30000;
    let timedOut = false;
    const timer = setTimeout(() => { timedOut = true; ctrl.abort(); }, limit);
    if (opts.signal) opts.signal.addEventListener('abort', () => ctrl.abort());
    let res;
    try {
      res = await fetch(path, body === undefined ? { signal: ctrl.signal } : {
        method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body), signal: ctrl.signal,
      });
    } catch (e) {
      clearTimeout(timer);
      if (timedOut) throw new ApiError(`The server did not answer within ${Math.round(limit / 1000)} s.`, 'timeout');
      if (e.name === 'AbortError') throw new ApiError('Cancelled.', 'abort');
      throw new ApiError('Cannot reach the asmopt server. Is it running?', 'network');
    }
    clearTimeout(timer);
    let data = null;
    const text = await res.text();
    try { data = text ? JSON.parse(text) : null; } catch (e) { data = null; }
    if (!res.ok) {
      const msg = (data && data.error) || `HTTP ${res.status} ${res.statusText}`;
      throw new ApiError(msg, 'http');
    }
    if (data == null) throw new ApiError('The server sent an answer that is not JSON.', 'http');
    return data;
  }

  // ================================================================ theme
  const THEMES = ['auto', 'light', 'dark'];
  function applyTheme(mode) {
    const root = document.documentElement;
    if (mode === 'light' || mode === 'dark') root.setAttribute('data-theme', mode);
    else root.removeAttribute('data-theme');
    const btn = $('#theme-toggle');
    btn.dataset.mode = mode;
    const label = { auto: 'Theme: follow system', light: 'Theme: light', dark: 'Theme: dark' }[mode];
    btn.title = label + ' (click to change)';
    btn.setAttribute('aria-label', label + '. Click to change.');
  }
  function initTheme() {
    let mode = 'auto';
    try { mode = localStorage.getItem('asmopt.theme') || 'auto'; } catch (e) { /* ignore */ }
    if (!THEMES.includes(mode)) mode = 'auto';
    applyTheme(mode);
    $('#theme-toggle').addEventListener('click', () => {
      const next = THEMES[(THEMES.indexOf($('#theme-toggle').dataset.mode) + 1) % THEMES.length];
      applyTheme(next);
      try { if (next === 'auto') localStorage.removeItem('asmopt.theme'); else localStorage.setItem('asmopt.theme', next); } catch (e) { /* ignore */ }
      redrawCharts();
    });
    if (window.matchMedia) {
      const mq = window.matchMedia('(prefers-color-scheme: dark)');
      const on = () => redrawCharts();
      if (mq.addEventListener) mq.addEventListener('change', on); else if (mq.addListener) mq.addListener(on);
    }
  }

  // ================================================================ modal
  let modalReturn = null;
  function openModal(title, content, wide) {
    const modal = $('#modal');
    $('#modal-title').textContent = title;
    const body = $('#modal-body');
    body.innerHTML = '';
    if (typeof content === 'string') body.innerHTML = content;
    else if (content instanceof Node) body.appendChild(content);
    $('.modal-box', modal).classList.toggle('wide', !!wide);
    modalReturn = document.activeElement;
    modal.hidden = false;
    document.body.style.overflow = 'hidden';
    $('.modal-head [data-close]', modal).focus();
  }
  function closeModal() {
    const modal = $('#modal');
    if (modal.hidden) return;
    modal.hidden = true;
    document.body.style.overflow = '';
    if (modalReturn && modalReturn.focus) modalReturn.focus();
  }
  function templateModal(title, id) {
    openModal(title, document.importNode($('#' + id).content, true));
  }
  function initModal() {
    $('#modal').addEventListener('click', e => { if (e.target.closest('[data-close]')) closeModal(); });
    document.addEventListener('keydown', e => {
      if (e.key === 'Escape') closeModal();
      if (e.key === 'Tab' && !$('#modal').hidden) {   // keep focus inside the dialog
        const f = $$('#modal button, #modal a[href], #modal input, #modal select, #modal textarea, #modal [tabindex]:not([tabindex="-1"])').filter(x => !x.disabled && x.offsetParent);
        if (!f.length) return;
        if (e.shiftKey && document.activeElement === f[0]) { e.preventDefault(); f[f.length - 1].focus(); }
        else if (!e.shiftKey && document.activeElement === f[f.length - 1]) { e.preventDefault(); f[0].focus(); }
      }
    });
    document.addEventListener('click', e => {
      const b = e.target.closest('[data-modal]');
      if (!b) return;
      if (b.dataset.modal === 'cpu') templateModal('Target processors', 'tpl-explain-cpu');
      if (b.dataset.modal === 'cycles') templateModal('How the cycle estimate works', 'tpl-explain-cycles');
    });
  }

  // ================================================================ router
  const ROUTES = ['home', 'playground', 'kites', 'docs', 'about'];
  function route() {
    const hash = location.hash.replace(/^#\/?/, '');
    const [page, sub] = hash.split('/');
    const name = page === '' ? 'home' : (ROUTES.includes(page) ? page : 'notfound');
    $$('.page').forEach(p => { p.hidden = p.dataset.page !== name; });
    $$('.nav a').forEach(a => a.classList.toggle('active', a.dataset.route === name));
    const titles = { home: 'RISC-V Assembly Optimizer', playground: 'Playground', kites: 'Kites runner', docs: 'Docs', about: 'About', notfound: 'Not found' };
    document.title = `asmopt · ${titles[name]}`;
    if (name === 'docs' && sub) {
      const target = document.getElementById('docs-' + sub);
      if (target) { requestAnimationFrame(() => target.scrollIntoView({ block: 'start' })); return; }
    }
    window.scrollTo(0, 0);
    if (name === 'playground') { syncEditor(pgEditor); redrawCharts(); }
    if (name === 'kites') syncEditor(krEditor);
  }

  // ================================================================ code editor (textarea + line numbers)
  function makeEditor(root, onChange) {
    const ta = $('textarea', root), gutter = $('.editor-gutter', root);
    const ed = { root, ta, gutter, lines: -1, onChange, fileName: '' };
    ta.addEventListener('input', () => { syncEditor(ed); if (onChange) onChange(); });
    ta.addEventListener('scroll', () => { gutter.scrollTop = ta.scrollTop; });
    ta.addEventListener('keydown', e => {
      if (e.key === 'Tab' && !e.ctrlKey && !e.metaKey && !e.altKey && !e.shiftKey) {
        e.preventDefault();
        insertText(ta, '    ');
      }
    });
    // drag and drop of a file
    let depth = 0;
    root.addEventListener('dragenter', e => { if (hasFiles(e)) { e.preventDefault(); depth++; root.classList.add('dragging'); } });
    root.addEventListener('dragover', e => { if (hasFiles(e)) { e.preventDefault(); e.dataTransfer.dropEffect = 'copy'; } });
    root.addEventListener('dragleave', () => { depth = Math.max(0, depth - 1); if (!depth) root.classList.remove('dragging'); });
    root.addEventListener('drop', e => {
      if (!hasFiles(e)) return;
      e.preventDefault();
      depth = 0;
      root.classList.remove('dragging');
      const file = e.dataTransfer.files[0];
      if (file) loadFile(ed, file);
    });
    syncEditor(ed);
    return ed;
  }
  function hasFiles(e) { return e.dataTransfer && Array.from(e.dataTransfer.types || []).includes('Files'); }
  function insertText(ta, text) {
    const s = ta.selectionStart, end = ta.selectionEnd;
    if (document.execCommand && document.execCommand('insertText', false, text)) return;   // keeps undo
    ta.setRangeText(text, s, end, 'end');
    ta.dispatchEvent(new Event('input'));
  }
  function syncEditor(ed) {
    if (!ed) return;
    const n = ed.ta.value.split('\n').length;
    if (n !== ed.lines) {
      ed.lines = n;
      let s = '';
      for (let i = 1; i <= n; ++i) s += i + '\n';
      ed.gutter.textContent = s;
      ed.gutter.style.width = Math.max(40, String(n).length * 8 + 20) + 'px';
    }
    ed.gutter.scrollTop = ed.ta.scrollTop;
  }
  function setEditorText(ed, text, fileName) {
    ed.ta.value = text;
    ed.ta.scrollTop = 0;
    ed.fileName = fileName || '';
    syncEditor(ed);
    if (ed.onChange) ed.onChange();
  }
  function loadFile(ed, file) {
    if (file.size > 2 * 1024 * 1024) { toast(`${file.name} is too large (over 2 MB).`, true); return; }
    const reader = new FileReader();
    reader.onload = () => { setEditorText(ed, String(reader.result).replace(/\r\n?/g, '\n'), file.name); toast(`Loaded ${file.name}`); };
    reader.onerror = () => toast(`Could not read ${file.name}.`, true);
    reader.readAsText(file);
  }

  // ================================================================ server info
  const FALLBACK = {
    passes: [
      { key: 'unreach', title: 'Remove unreachable code' },
      { key: 'cpf', title: 'Constant propagation and folding' },
      { key: 'cp', title: 'Copy propagation' },
      { key: 'ecs', title: 'Common subexpression elimination' },
      { key: 'po', title: 'Peephole optimization' },
      { key: 'dce', title: 'Dead code elimination' },
      { key: 'licm', title: 'Loop-invariant code motion' },
      { key: 'lu', title: 'Loop unrolling' },
      { key: 'sched', title: 'Instruction scheduling' },
      { key: 'schedx', title: 'Scheduling across branches' },
    ],
    cpus: [
      { key: 'fwd', name: '5-stage pipeline with forwarding' },
      { key: 'nofwd', name: '5-stage pipeline without forwarding' },
    ],
    vms: [
      { key: 'single-cycle', label: 'Single-cycle' },
      { key: 'fwd', label: '5-stage with forwarding' },
      { key: 'nofwd', label: '5-stage without forwarding' },
    ],
    kites: { found: false, path: '' },
    examples: [],
  };
  let info = null;          // last good /api/info
  let serverUp = null;      // null = unknown

  async function loadInfo() {
    const dot = $('#server-status');
    try {
      const data = await api('/api/info', undefined, { timeoutMs: 8000 });
      info = Object.assign({}, FALLBACK, data);
      serverUp = true;
    } catch (e) {
      serverUp = false;
      info = info || FALLBACK;
    }
    const kitesFound = !!(info.kites && info.kites.found);
    dot.classList.remove('ok', 'warn', 'down');
    if (!serverUp) {
      dot.classList.add('down');
      $('.status-text', dot).textContent = 'Server offline';
      dot.title = 'Cannot reach the asmopt server.';
    } else if (!kitesFound) {
      dot.classList.add('warn');
      $('.status-text', dot).textContent = 'Kites missing';
      dot.title = 'Server running; kites-cli was not found, so the equivalence check cannot run.';
    } else {
      dot.classList.add('ok');
      $('.status-text', dot).textContent = 'Ready';
      dot.title = 'Server running · Kites: ' + (info.kites.path || 'found');
    }
    $('#server-banner').hidden = serverUp !== false;
    $('#kites-banner').hidden = !serverUp || kitesFound;
    $('#kites-banner-2').hidden = !serverUp || kitesFound;
    $('#cli-banner').hidden = !(serverUp && info.cli && info.cli.found === false);
    renderPassList();
    fillVmSelect($('#opt-vm'), state.opts.vm);
    updateSummaries();
    fillVmSelect($('#kr-vm'), store.get('kr.vm', 'single-cycle'));
    fillExamples($('#example-select'));
    fillExamples($('#kr-example'));
    return serverUp;
  }

  function fillVmSelect(sel, value) {
    sel.innerHTML = info.vms.map(v => `<option value="${esc(v.key)}">${esc(v.label || v.key)}</option>`).join('');
    if (info.vms.some(v => v.key === value)) sel.value = value;
  }
  function fillExamples(sel) {
    const list = info.examples || [];
    const isTest = n => n.startsWith('tests/');
    const opt = n => `<option value="${esc(n)}">${esc(n.replace(/^(tests|examples)\//, ''))}</option>`;
    const tests = list.filter(isTest), plain = list.filter(n => !isTest(n));
    sel.innerHTML = `<option value="">${list.length ? 'Load an example…' : (serverUp ? 'No examples' : 'Examples (server offline)')}</option>` +
      (plain.length ? `<optgroup label="Examples">${plain.map(opt).join('')}</optgroup>` : '') +
      (tests.length ? `<optgroup label="Pass tests">${tests.map(opt).join('')}</optgroup>` : '');
    sel.disabled = !list.length;
  }
  async function loadExample(name, ed) {
    if (!name) return;
    try {
      const data = await api('/api/example?name=' + encodeURIComponent(name));
      setEditorText(ed, data.source || '', data.name || name);
      toast(`Loaded example ${name}`);
    } catch (e) {
      toast(`Could not load ${name}: ${e.message}`, true);
    }
  }

  // ================================================================ playground state
  const DEFAULT_OPTS = {
    passes: 'all', cpu: 'fwd', clock: 100, loopIters: 10, check: 'none', vm: 'single-cycle',
    regs: 'ret', regsCustom: '', timeout: 10,
  };
  const state = {
    opts: Object.assign({}, DEFAULT_OPTS, store.get('opts', {})),
    result: null,       // last /api/optimize answer + what was sent
    running: null,      // AbortController while a run is going
  };
  let pgEditor = null, krEditor = null;

  function passKeys() { return info.passes.map(p => p.key); }
  function allKeys() { return passKeys().filter(k => k !== 'schedx'); }

  function renderPassList() {
    const box = $('#pass-list');
    const selected = selectedPasses();
    box.innerHTML = info.passes.map(p => `
      <label class="check" title="${esc(p.desc || p.title)}">
        <input type="checkbox" value="${esc(p.key)}" ${selected.includes(p.key) ? 'checked' : ''}>
        <span>${esc(p.title)}<span class="pk">${esc(p.key)}</span>${p.key === 'schedx' ? ' <span class="muted small">(not in all)</span>' : ''}</span>
      </label>`).join('');
    syncAllToggle();
  }
  function selectedPasses() {
    const p = state.opts.passes;
    if (p === 'all') return allKeys();
    return Array.isArray(p) ? p.filter(k => passKeys().includes(k)) : [];
  }
  function syncAllToggle() {
    const sel = $$('#pass-list input:checked').map(i => i.value);
    const all = allKeys();
    const every = all.every(k => sel.includes(k));
    const some = all.some(k => sel.includes(k));
    const t = $('#pass-all');
    t.checked = every;
    t.indeterminate = !every && some;
  }
  function readPassesFromUi() {
    const sel = $$('#pass-list input:checked').map(i => i.value);
    const all = allKeys();
    const isAll = all.every(k => sel.includes(k)) && !sel.includes('schedx');
    state.opts.passes = isAll ? 'all' : sel;
  }

  function writeOptsToUi() {
    const o = state.opts;
    $$('input[name="cpu"]').forEach(r => { r.checked = r.value === o.cpu; });
    $$('input[name="check"]').forEach(r => { r.checked = r.value === o.check; });
    $('#opt-clock').value = o.clock;
    $('#opt-loops').value = o.loopIters;
    $('#opt-regs').value = o.regs;
    $('#opt-regs-custom').value = o.regsCustom;
    $('#opt-timeout').value = o.timeout;
    if (info) { renderPassList(); $('#opt-vm').value = o.vm; }
    syncOptionUi();
  }
  function readOptsFromUi() {
    const o = state.opts;
    readPassesFromUi();
    o.cpu = ($('input[name="cpu"]:checked') || {}).value || 'fwd';
    o.check = ($('input[name="check"]:checked') || {}).value || 'none';
    o.clock = parseFloat($('#opt-clock').value);
    o.loopIters = parseInt($('#opt-loops').value, 10);
    o.vm = $('#opt-vm').value || o.vm;
    o.regs = $('#opt-regs').value;
    o.regsCustom = $('#opt-regs-custom').value;
    o.timeout = parseInt($('#opt-timeout').value, 10);
    syncOptionUi();
    store.set('opts', o);
  }
  function syncOptionUi() {
    const o = state.opts;
    $('#regs-custom-field').hidden = o.regs !== 'custom';
    $('.check-opts').classList.toggle('dim', o.check === 'none');
    updateSummaries();
  }

  // one-line summaries shown in the group headers (and the slim bar when the panel is collapsed)
  function summaries() {
    const o = state.opts;
    const sel = selectedPasses();
    let passes;
    if (o.passes === 'all') passes = `all (${sel.length})`;
    else if (!sel.length) passes = 'none · copy only';
    else if (allKeys().every(k => sel.includes(k))) passes = `all + schedx (${sel.length})`;
    else passes = sel.length <= 3 ? `${sel.join(', ')} (${sel.length})` : `${sel.length} selected`;
    const clock = isFinite(o.clock) ? `${o.clock} MHz` : '? MHz';
    const cpu = `${o.cpu === 'nofwd' ? 'No forwarding' : 'With forwarding'} · ${clock} · ${isFinite(o.loopIters) ? o.loopIters : '?'} loops`;
    const regs = o.regs === 'ret' ? 'a0,a1' : o.regs === 'all' ? 'all regs' : (regsValue() || 'custom');
    const check = o.check === 'none' ? 'Check: off' : `Check: ${o.check === 'final' ? 'at the end' : 'every pass'} · ${o.vm === 'single-cycle' ? 'single-cycle' : '5-stage ' + o.vm} · ${regs}`;
    const short = `${passes} · ${o.cpu} · ${clock} · ${check.replace('Check: ', 'check ')}`;
    return { passes: `Passes · ${passes}`, cpu, check, short };
  }
  function updateSummaries() {
    const sm = summaries();
    $$('.og-sum').forEach(el => { el.textContent = sm[el.dataset.sum]; });
    $('#opts-summary').textContent = sm.short;
  }

  // collapsible groups and the whole panel; remembered in localStorage
  function initCollapsing() {
    const collapsed = store.get('collapsed', {});
    const setGroup = (sec, closed) => {
      sec.classList.toggle('closed', closed);
      $('.og-head', sec).setAttribute('aria-expanded', closed ? 'false' : 'true');
    };
    $$('.og').forEach(sec => {
      setGroup(sec, !!collapsed[sec.dataset.group]);
      $('.og-head', sec).addEventListener('click', () => {
        const closed = !sec.classList.contains('closed');
        setGroup(sec, closed);
        collapsed[sec.dataset.group] = closed;
        store.set('collapsed', collapsed);
      });
    });
    const setPanel = closed => {
      $('#options').classList.toggle('closed', closed);
      $('.pg-grid').classList.toggle('opts-closed', closed);
      $('#opts-toggle').setAttribute('aria-expanded', closed ? 'false' : 'true');
    };
    setPanel(!!collapsed.panel);
    $('#opts-toggle').addEventListener('click', () => {
      collapsed.panel = !$('#options').classList.contains('closed');
      setPanel(collapsed.panel);
      store.set('collapsed', collapsed);
    });
  }

  // a floating Optimize button whenever the real one is scrolled out of view
  function initFab() {
    const fab = document.createElement('button');
    fab.type = 'button';
    fab.className = 'fab';
    fab.id = 'fab-optimize';
    fab.hidden = true;
    fab.innerHTML = '<svg viewBox="0 0 24 24" width="16" height="16" aria-hidden="true"><path d="M13 2L4 14h7l-1 8 9-12h-7z" fill="currentColor"/></svg><span>Optimize</span>';
    fab.addEventListener('click', () => optimize());
    document.body.appendChild(fab);
    let visible = true;
    const update = () => {
      const onPg = location.hash.replace(/^#\/?/, '').split('/')[0] === 'playground';
      fab.hidden = !onPg || visible;
      fab.classList.toggle('loading', !!state.running);
      $('span', fab).textContent = state.running ? 'Cancel' : 'Optimize';
    };
    if (window.IntersectionObserver) {
      new IntersectionObserver(entries => { visible = entries[0].isIntersecting; update(); }).observe($('#btn-optimize'));
    }
    window.addEventListener('hashchange', update);
    state.updateFab = update;
  }

  const REG_RE = /^(x([0-9]|[12][0-9]|3[01])|zero|ra|sp|gp|tp|fp|t[0-6]|s([0-9]|1[01])|a[0-7])$/;
  function validateOpts() {
    const o = state.opts, problems = [];
    const mark = (id, bad) => { $(id).closest('.field').classList.toggle('invalid', bad); if (bad) problems.push(id); };
    mark('#opt-clock', !(o.clock > 0 && o.clock <= 100000));
    mark('#opt-loops', !(Number.isInteger(o.loopIters) && o.loopIters >= 1 && o.loopIters <= 100000));
    mark('#opt-timeout', !(Number.isInteger(o.timeout) && o.timeout >= 1 && o.timeout <= 600));
    let regsBad = false;
    if (o.regs === 'custom') {
      const list = o.regsCustom.replace(/\s+/g, '').toLowerCase().split(',').filter(Boolean);
      regsBad = !list.length || !list.every(r => REG_RE.test(r));
    }
    mark('#opt-regs-custom', regsBad);
    return problems;
  }
  function regsValue() {
    const o = state.opts;
    if (o.regs === 'custom') return o.regsCustom.replace(/\s+/g, '').toLowerCase().split(',').filter(Boolean).join(',');
    return o.regs;
  }

  function initOptions() {
    writeOptsToUi();
    const onChange = () => readOptsFromUi();
    $('.options').addEventListener('change', e => {
      if (e.target.id === 'pass-all') {
        const on = e.target.checked;
        // "all" = every pass except schedx; schedx keeps its own tick when turning all on
        $$('#pass-list input').forEach(i => { if (i.value !== 'schedx' || !on) i.checked = on; });
        syncAllToggle();
      } else if (e.target.closest('#pass-list')) {
        syncAllToggle();
      }
      onChange();
    });
    $('.options').addEventListener('input', debounce(onChange, 150));
    $('#opt-reset').addEventListener('click', () => {
      state.opts = Object.assign({}, DEFAULT_OPTS);
      writeOptsToUi();
      store.set('opts', state.opts);
      $$('.field.invalid').forEach(f => f.classList.remove('invalid'));
    });
  }

  // ================================================================ optimize
  async function optimize() {
    if (state.running) { state.running.abort(); return; }   // second press cancels
    readOptsFromUi();
    const source = pgEditor.ta.value;
    if (!source.trim()) { toast('The editor is empty: paste some RISC-V assembly or load an example first.', true); pgEditor.ta.focus(); return; }
    if (validateOpts().length) { toast('Some options are not valid (marked in red).', true); return; }
    const o = state.opts;
    const body = {
      source, passes: o.passes === 'all' ? 'all' : o.passes, cpu: o.cpu, clock: o.clock, loopIters: o.loopIters,
      check: o.check, vm: o.vm, regs: regsValue(), timeout: o.timeout,
    };
    const btn = $('#btn-optimize');
    const ctrl = new AbortController();
    state.running = ctrl;
    btn.classList.add('loading');
    const label = $('.btn-label', btn);
    const t0 = performance.now();
    const tick = setInterval(() => { label.textContent = `Optimizing… ${((performance.now() - t0) / 1000).toFixed(0)} s · cancel`; }, 500);
    label.textContent = 'Optimizing…';
    if (state.updateFab) state.updateFab();
    setSummary(`<span class="muted">Running the optimizer${o.check !== 'none' ? ' and the Kites check' : ''}…</span>`);
    // generous client limit: Kites may run once per changing pass, each up to 'timeout' s
    const limit = o.check === 'each' ? Math.max(180, o.timeout * 60) * 1000 : o.check === 'final' ? Math.max(90, o.timeout * 4) * 1000 : 90000;
    try {
      const res = await api('/api/optimize', body, { timeoutMs: limit, signal: ctrl.signal });
      const ms = performance.now() - t0;
      state.result = { req: body, res, ms, passesRun: o.passes === 'all' ? allKeys() : o.passes.slice() };
      renderResults();
      if (serverUp === false) loadInfo();
    } catch (e) {
      if (e.kind === 'abort') { setSummary('<span class="muted">Cancelled.</span>'); }
      else {
        if (e.kind === 'network') { serverUp = false; loadInfo(); }
        state.result = null;
        renderRequestError(e);
      }
    } finally {
      clearInterval(tick);
      state.running = null;
      btn.classList.remove('loading');
      label.textContent = 'Optimize';
      if (state.updateFab) state.updateFab();
    }
  }

  function setSummary(html) { $('#run-summary').innerHTML = html; }

  function renderRequestError(e) {
    const title = e.kind === 'network' ? 'The server is not reachable' : e.kind === 'timeout' ? 'The request timed out' : 'The request failed';
    const hint = e.kind === 'network' ? 'Start the server and try again.'
      : e.kind === 'timeout' ? 'A Kites run may be stuck in a loop. Lower the time-out, use "At the end" instead of "After every pass", or turn the check off.'
      : '';
    setSummary(`<span class="pill bad">✗ ${esc(title)}</span>`);
    const html = `<div class="error-box"><b>${esc(title)}.</b> ${hint}<pre>${esc(e.message)}</pre></div>`;
    ['changes', 'cycles', 'analytics', 'equiv', 'log'].forEach(k => { $(`[data-panel="${k}"]`).innerHTML = html; });
    $('#btn-download').disabled = true;
    $('#kr-from-out').disabled = true;
    $('#equiv-badge').hidden = true;
  }

  // ================================================================ results
  let diffCache = null;

  function renderResults() {
    const r = state.result;
    if (!r) return;
    const res = r.res;
    $('#btn-download').disabled = !(res.ok && res.output);
    $('#kr-from-out').disabled = !(res.ok && res.output);
    diffCache = computeDiff(res);
    renderSummary();
    renderChanges();
    renderCycles();
    renderAnalytics();
    renderEquivalence();
    renderLog();
  }

  function computeDiff(res) {
    const input = (res.input != null ? res.input : state.result.req.source).split('\n');
    const outText = res.output || '';
    const out = outText.split('\n');
    let offset = 0;
    let cut = out;
    if (out.length && out[0].startsWith('# Optimized by')) { cut = out.slice(1); offset = 1; }   // the header is not a change
    const d = res.ok && outText ? DiffUtil.diffLines(input, cut, offset) : null;
    return { input, output: out, offset, diff: d };
  }

  function equivVerdict(res) {
    const req = state.result.req;
    if (req.check === 'none') return null;
    if (req.check === 'each' && Array.isArray(res.steps)) {
      if (res.failedPass) return 'bad';
      const rep = res.equivalence;
      if (!rep && res.exitCode === 2) return 'warn';   // the check itself could not run (message in res.error)
      if (rep && !rep.ran) return 'warn';
      if (rep && !rep.equivalent) return 'bad';
      return res.steps.every(s => s.equivalent) ? 'good' : 'bad';
    }
    const rep = res.equivalence;
    if (!rep || !rep.ran) return 'warn';
    return rep.equivalent ? 'good' : 'bad';
  }

  function renderSummary() {
    const { res, ms } = state.result;
    const parts = [];
    if (!res.ok) {
      parts.push(`<span class="pill bad">✗ Optimizer error</span><span>${esc(res.error || 'The optimizer failed.')}</span>`);
    } else if (!res.output) {
      parts.push(`<span class="pill warn">No output written</span><span>${res.failedPass ? `The check stopped at pass <b>${esc(res.failedPass)}</b>, so no optimized file was produced.` : esc(res.error || 'The optimizer produced no output.')}</span>`);
      const v = equivVerdict(res);
      if (v) parts.push(`<span class="pill ${v}">${v === 'good' ? '✓ Equivalent' : v === 'bad' ? '✗ Not equivalent' : '⚠ Check could not run'}</span>`);
      parts.push(`<span class="muted small">${(ms / 1000).toFixed(2)} s</span>`);
    } else {
      const d = diffCache.diff;
      const iBefore = DiffUtil.countInstructions(diffCache.input.join('\n'));
      const iAfter = DiffUtil.countInstructions(diffCache.output.join('\n'));
      parts.push(`<span class="pill good">✓ Optimized</span>`);
      parts.push(`<span><b>${iBefore}</b> → <b>${iAfter}</b> instructions${iBefore ? ` <span class="muted">(${fmtPct(iBefore, iAfter) || 'no change'})</span>` : ''}</span>`);
      if (d && !d.skipped) parts.push(`<span>${esc(DiffUtil.summary(d) || 'no line changed')}</span>`);
      const c = res.cycles;
      if (c && c.before && c.after && c.before.ok && c.after.ok) {
        const sp = num(c.speedup) || (c.after.cycles > 0 ? c.before.cycles / c.after.cycles : 0);
        const cls = sp > 1.0005 ? 'good' : sp < 0.9995 ? 'bad' : '';
        parts.push(`<span class="pill ${cls}">${sp >= 1 ? sp.toFixed(2) + '× faster' : (1 / sp).toFixed(2) + '× slower'}</span>`);
      }
      const v = equivVerdict(res);
      if (v) parts.push(`<span class="pill ${v}">${v === 'good' ? '✓ Equivalent' : v === 'bad' ? '✗ Not equivalent' : '⚠ Check could not run'}</span>`);
      parts.push(`<span class="muted small">${(ms / 1000).toFixed(2)} s</span>`);
    }
    setSummary(parts.join(''));
    const badge = $('#equiv-badge');
    const v = res.ok ? equivVerdict(res) : null;
    badge.hidden = !v;
    badge.className = 'tab-badge ' + (v || '');
    badge.title = v === 'good' ? 'Equivalent' : v === 'bad' ? 'Not equivalent' : 'Could not run';
  }

  // ---------------------------------------------------------------- (a) changes
  function renderChanges() {
    const panel = $('[data-panel="changes"]');
    const { res } = state.result;
    if (!res.ok) {
      panel.innerHTML = `<div class="error-box"><b>The optimizer reported an error</b> (exit code ${esc(res.exitCode)}).<pre>${esc(res.error || '')}</pre>${res.log ? '<p class="small" style="margin:8px 0 0">See the <b>Log</b> tab for the full output.</p>' : ''}</div>`;
      return;
    }
    if (!res.output) {
      panel.innerHTML = `<div class="banner banner-warn"><div><b>No optimized output.</b> ${res.failedPass
        ? `With the check after every pass, a pass that breaks equivalence stops the run and no output is written. Pass <b>${esc(res.failedPass)}</b> broke it: the <b>Equivalence</b> tab shows its code.`
        : esc(res.error || 'The optimizer produced no output.')}</div></div>`;
      return;
    }
    const { input, output, diff } = diffCache;
    const marksIn = new Map(), marksOut = new Map();
    if (diff && !diff.skipped) {
      diff.input.forEach(m => marksIn.set(m.line, m));
      diff.output.forEach(m => marksOut.set(m.line, m));
    }
    const legend = [['removed', 'Removed', '−', 'only in the input'], ['changed', 'Changed', '~N', 'rewritten in place'],
      ['moved', 'Moved', '→N / ←N', 'same line, new position'], ['added', 'Added', '+', 'new in the output']]
      .map(([k, n, t, d]) => `<span class="lg"><span class="swatch sw-${k}"></span><b>${n}</b> <code>${t}</code> <span class="muted">${d}${diff && !diff.skipped ? ` · ${diff[k]}` : ''}</span></span>`).join('');
    const pane = (lines, marks, inInput, title) => {
      let html = '';
      for (let i = 0; i < lines.length; ++i) {
        const m = marks.get(i);
        const isHeader = !inInput && i === 0 && diffCache.offset === 1;
        const cls = ['dl'];
        if (m) cls.push('k-' + m.kind);
        if (m && m.partner >= 0) cls.push('jump');
        if (isHeader) cls.push('header-line');
        const tipText = m ? DiffUtil.tip(m, inInput) : isHeader ? 'Header added by the optimizer (not counted as a change)' : '';
        html += `<div class="${cls.join(' ')}" data-line="${i}"${m && m.partner >= 0 ? ` data-partner="${m.partner}"` : ''}${tipText ? ` title="${esc(tipText)}"` : ''}>` +
          `<span class="ln">${i + 1}</span><span class="tg">${m ? esc(DiffUtil.tag(m, inInput)) : ''}</span><span class="tx">${esc(lines[i]) || ' '}</span></div>`;
      }
      return `<div class="dpane"><div class="dpane-head"><span>${title}</span><span>${plural(lines.length, 'line')}</span></div>` +
        `<div class="dpane-body" data-side="${inInput ? 'in' : 'out'}">${html}</div></div>`;
    };
    let note = '';
    if (diff && diff.skipped) note = '<div class="banner banner-warn"><div>The files are too large to compare line by line, so no line is coloured.</div></div>';
    else if (diff && !diff.removed && !diff.changed && !diff.moved && !diff.added) note = '<div class="banner banner-ok"><div><b>No line changed.</b> The optimizer found nothing to improve with the selected passes.</div></div>';
    panel.innerHTML = `${note}<div class="diff-toolbar"><div class="legend">${legend}</div>
      <span class="muted small">Click a <b>~N</b> or <b>→N</b> line to jump to its partner.</span></div>
      <div class="diff">${pane(input, marksIn, true, 'Input')}${pane(output, marksOut, false, 'Optimized output')}</div>`;
  }

  function jumpTo(side, line) {
    const body = $(`.dpane-body[data-side="${side}"]`);
    if (!body) return;
    const el = $(`.dl[data-line="${line}"]`, body);
    if (!el) return;
    body.scrollTop = el.offsetTop - body.clientHeight / 2 + el.offsetHeight / 2;
    // on narrow screens the panes are stacked: bring the pane into view too
    const rect = body.getBoundingClientRect();
    if (rect.top < 60 || rect.bottom > window.innerHeight) body.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
    el.classList.remove('flash');
    void el.offsetWidth;
    el.classList.add('flash');
  }

  // ---------------------------------------------------------------- (b) cycles
  let blockView = 'after';
  function renderCycles() {
    const panel = $('[data-panel="cycles"]');
    const { res, req } = state.result;
    const how = `<button class="info-link" type="button" data-modal="cycles">ⓘ How is this estimated?</button>`;
    const c = res.cycles;
    if (!res.ok || !c || !c.before || !c.after) {
      panel.innerHTML = `<div class="headline"><div class="headline-main muted">${!res.ok ? 'No estimate: the optimizer failed.' : !res.output ? 'No estimate: no optimized output was written.' : 'No cycle estimate came back.'}</div>${how}</div>`;
      return;
    }
    const b = c.before, a = c.after;
    if (!b.ok || !a.ok) {
      panel.innerHTML = `<div class="headline"><div class="headline-main"><span class="bad">Estimate failed:</span> ${esc(!b.ok ? b.error : a.error)}</div>${how}</div>`;
      return;
    }
    const sp = num(c.speedup) || (a.cycles > 0 ? b.cycles / a.cycles : 0);
    const saved = b.cycles - a.cycles;
    let head;
    if (Math.round(saved) === 0) head = '<b>No change</b> in estimated cycles';
    else if (saved > 0) head = `<span class="good">${sp.toFixed(2)}× faster</span> · ${fmtCount(saved)} fewer cycles (${(-100 * saved / b.cycles).toFixed(1)}%)`;
    else head = `<span class="bad">${(1 / sp).toFixed(2)}× slower</span> · ${fmtCount(-saved)} more cycles (+${(-100 * saved / b.cycles).toFixed(1)}%)`;

    const rows = [
      ['Instructions in the file', 'Lines of real instructions (NOPs included)', b.staticInstructions, a.staticInstructions, true, 0],
      ['Executed instructions', "Every block's instructions × how often it runs", b.executed, a.executed, true, 0],
      ['Stall cycles', 'Cycles the pipeline waits for an operand', b.stallCycles, a.stallCycles, true, 0],
      ['Branch / jump penalty', '2 flushed cycles per taken branch or jump', b.branchPenalty, a.branchPenalty, true, 0],
      ['Pipeline fill', 'Cycles before the first instruction completes', b.fill, a.fill, false, 0],
      ['Total cycles', 'Executed + stalls + penalty + fill', b.cycles, a.cycles, true, 0],
      ['CPI', 'Cycles per executed instruction (1.00 is the best an in-order pipeline can do)', b.cpi, a.cpi, false, 2],
      [`Time @ ${a.clockMHz} MHz`, 'Total cycles ÷ clock', b.microseconds, a.microseconds, true, -1],
    ];
    const value = (v, dec) => dec < 0 ? fmtTime(v) : dec > 0 ? num(v).toFixed(dec) : fmtCount(v);
    let body = '';
    for (const [name, tip, bv, av, percent, dec] of rows) {
      const d = num(av) - num(bv);
      let change = '–', cls = '';
      if (Math.abs(d) > (dec === 2 ? 0.005 : dec < 0 ? 0.0005 : 0.5)) {
        if (dec < 0) change = (d > 0 ? '+' : '−') + fmtTime(Math.abs(d));
        else if (dec > 0) change = (d > 0 ? '+' : '') + d.toFixed(2);
        else change = (d > 0 ? '+' : '') + fmtCount(d);
        if (percent && bv > 0) change += ` (${(d > 0 ? '+' : '') + (100 * d / bv).toFixed(1)}%)`;
        cls = d < 0 ? 'delta-good' : 'delta-bad';
      }
      body += `<tr class="${name === 'Total cycles' ? 'strong' : ''}"><td title="${esc(tip)}">${esc(name)}</td><td class="num">${value(bv, dec)}</td><td class="num">${value(av, dec)}</td><td class="num ${cls}">${change}</td></tr>`;
    }
    body += `<tr><td>Speed-up</td><td class="num">–</td><td class="num">–</td><td class="num ${sp > 1.0005 ? 'delta-good' : sp < 0.9995 ? 'delta-bad' : ''}"><b>${sp.toFixed(2)}×</b></td></tr>`;

    const meta = `Timed on <b>${esc(a.processor || req.cpu)}</b> · unknown loops run ${esc(a.loopIterations)}× · ` +
      `${plural(num(a.loops), 'loop')} found, ${num(a.knownTripCounts)} with an exact trip count` +
      (num(b.nops) || num(a.nops) ? ` · NOPs ${num(b.nops)} → ${num(a.nops)}` : '');

    panel.innerHTML = `<div class="headline"><div class="headline-main">${head}</div>${how}</div>
      <p class="meta-line">${meta}</p>
      <div class="cycles-grid">
        <div><h3>Before vs after</h3><div class="table-wrap"><table class="tbl">
          <thead><tr><th>Estimate</th><th class="num">Before</th><th class="num">After</th><th class="num">Change</th></tr></thead>
          <tbody>${body}</tbody></table></div></div>
        <div><div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:8px">
            <h3 style="margin:0">Per block, busiest first</h3>
            <div class="seg" style="margin:0;width:150px" role="radiogroup" aria-label="Which program">
              <label><input type="radio" name="blockview" value="before" ${blockView === 'before' ? 'checked' : ''}><span>Before</span></label>
              <label><input type="radio" name="blockview" value="after" ${blockView === 'after' ? 'checked' : ''}><span>After</span></label>
            </div></div>
          <div id="block-table"></div></div>
      </div>`;
    renderBlocks();
  }
  function renderBlocks() {
    const host = $('#block-table');
    if (!host || !state.result) return;
    const est = state.result.res.cycles[blockView];
    const list = (est.blocks || []).slice().sort((x, y) => y.cycles - x.cycles);   // stable in modern engines
    if (!list.length) { host.innerHTML = '<p class="muted">No blocks.</p>'; return; }
    const rows = list.map(blk => {
      let name = esc(blk.name || `block ${blk.id}`);
      if (blk.loopDepth > 0) name += ` <span class="muted small">(loop${blk.loopDepth > 1 ? ' ×' + blk.loopDepth : ''})</span>`;
      if (!blk.runs) name += ' <span class="muted small">(never runs)</span>';
      return `<tr><td class="mono">${name}</td><td class="num">${fmtCount(blk.runs)}</td><td class="num">${num(blk.instructions)}</td><td class="num">${num(blk.stalls)}</td><td class="num">${fmtCount(blk.cycles)}</td></tr>`;
    }).join('');
    host.innerHTML = `<div class="table-wrap" title="runs = estimated executions, stalls = cycles one execution waits for operands, cycles = runs × (instructions + stalls)"><table class="tbl">
      <thead><tr><th>Block (${blockView})</th><th class="num">Runs</th><th class="num">Instr.</th><th class="num">Stalls</th><th class="num">Cycles</th></tr></thead>
      <tbody>${rows}</tbody></table></div>`;
  }

  // ---------------------------------------------------------------- (c) analytics
  function chartWidth(el) { return Math.max(240, Math.floor((el && el.clientWidth) || 480)); }

  function renderAnalytics() {
    const panel = $('[data-panel="analytics"]');
    const { res, req, passesRun } = state.result;
    if (!res.ok || !res.output) { panel.innerHTML = `<div class="empty">No analytics: ${res.ok ? 'no optimized output was written' : 'the optimizer failed'}.</div>`; return; }
    const iBefore = DiffUtil.countInstructions(diffCache.input.join('\n'));
    const iAfter = DiffUtil.countInstructions(diffCache.output.join('\n'));
    const c = res.cycles;
    const haveCycles = !!(c && c.before && c.after && c.before.ok && c.after.ok);
    const acts = Analytics.passActivity(res.log || '');
    const rounds = Analytics.rounds(res.log || '');
    const active = acts.filter(p => p.changes > 0).length;

    // never colour alone: an arrow and words go with the colour. 'up' = the number going up is good.
    const tile = (head, value, cap, delta, good, tip, up) =>
      `<div class="tile" title="${esc(tip || '')}"><div class="t-head">${head}</div><div class="t-value">${value}</div>` +
      `<div class="t-delta ${good > 0 ? 'good' : good < 0 ? 'bad' : ''}">${delta ? (good ? ((good > 0) !== !!up ? '▼ ' : '▲ ') : '') + delta : '&nbsp;'}</div><div class="t-cap">${cap}</div></div>`;
    const removedPct = iBefore ? 100 * (iBefore - iAfter) / iBefore : 0;
    let tiles = tile('Instructions removed', `${removedPct.toFixed(1)}%`, `${iBefore} → ${iAfter} in the file`,
      fmtPct(iBefore, iAfter), iAfter < iBefore ? 1 : iAfter > iBefore ? -1 : 0, 'Instructions in the file before and after optimizing');
    if (haveCycles) {
      const b = c.before, a = c.after;
      const sp = num(c.speedup) || (a.cycles > 0 ? b.cycles / a.cycles : 0);
      const savedPct = b.cycles ? 100 * (b.cycles - a.cycles) / b.cycles : 0;
      const sign = (x, y) => y < x - 0.5 ? 1 : y > x + 0.5 ? -1 : 0;
      tiles += tile('Cycles saved', `${savedPct.toFixed(1)}%`, `${fmtCount(b.cycles)} → ${fmtCount(a.cycles)} cycles`,
        fmtPct(b.cycles, a.cycles), sign(b.cycles, a.cycles), `Estimated cycles on ${a.processor}`);
      tiles += tile('Speed-up', `${sp.toFixed(2)}×`, `${fmtTime(b.microseconds)} → ${fmtTime(a.microseconds)} @ ${a.clockMHz} MHz`,
        sp > 1.0005 ? 'faster' : sp < 0.9995 ? 'slower' : '', sign(b.cycles, a.cycles), 'Estimated run time = cycles ÷ clock', true);
      tiles += tile('Stalls removed', fmtCount(b.stallCycles - a.stallCycles), `${fmtCount(b.stallCycles)} → ${fmtCount(a.stallCycles)} stall cycles`,
        fmtPct(b.stallCycles, a.stallCycles), sign(b.stallCycles, a.stallCycles), 'Cycles lost waiting for operands');
    } else {
      tiles += tile('Cycles saved', '–', 'no estimate', '', 0) + tile('Speed-up', '–', 'no estimate', '', 0) + tile('Stalls removed', '–', 'no estimate', '', 0);
    }
    tiles += tile('Rounds', String(rounds), `${active} of ${passesRun.length} ticked passes changed code`, '', 0,
      'How many rounds the pass sequence ran until the code stopped changing (max 10)');

    panel.innerHTML = `<div class="tiles">${tiles}</div>
      <div class="charts">
        <div class="chart-card span2"><h3>Cycle breakdown</h3><div class="sub">Where the estimated cycles go, before and after (hover a segment for the numbers)</div><div data-chart="breakdown"></div></div>
        <div class="chart-card"><h3>Before vs after</h3><div class="sub">Each row on its own scale; hover a bar for the numbers</div>
          <div class="chart-legend"><span><i style="background:var(--ch-before)"></i>Before</span><span><i style="background:var(--ch-after)"></i>After</span></div><div data-chart="paired"></div></div>
        <div class="chart-card"><h3>Changes per pass</h3><div class="sub">How many changes each pass reported in the pass log (all rounds)</div><div data-chart="passes"></div></div>
        <div class="chart-card span2"><h3>Instruction mix</h3><div class="sub">What kind of instructions the program is made of</div><div data-chart="mix"></div></div>
      </div>`;
    drawAnalyticsCharts();
  }

  const MIX_COLORS = ['var(--ch-1)', 'var(--ch-2)', 'var(--ch-3)', 'var(--ch-4)', 'var(--ch-5)', 'var(--ch-6)', 'var(--ch-7)'];
  const BREAK_NAMES = ['Executed', 'Stalls', 'Branch penalty', 'Fill'];
  const BREAK_COLORS = ['var(--ch-1)', 'var(--ch-2)', 'var(--ch-4)', 'var(--ch-7)'];

  function drawAnalyticsCharts() {
    if (!state.result || !state.result.res.ok || !state.result.res.output) return;
    const panel = $('[data-panel="analytics"]');
    if (panel.hidden || !panel.offsetParent) return;   // drawn when the tab is shown (needs a width)
    const { res, passesRun } = state.result;
    const c = res.cycles;
    const haveCycles = !!(c && c.before && c.after && c.before.ok && c.after.ok);
    const iBefore = DiffUtil.countInstructions(diffCache.input.join('\n'));
    const iAfter = DiffUtil.countInstructions(diffCache.output.join('\n'));

    const bd = $('[data-chart="breakdown"]', panel);
    if (bd) {
      if (haveCycles) {
        const b = c.before, a = c.after;
        const bv = [b.executed, b.stallCycles, b.branchPenalty, b.fill].map(num);
        const av = [a.executed, a.stallCycles, a.branchPenalty, a.fill].map(num);
        bd.innerHTML = Charts.legend(BREAK_NAMES, BREAK_COLORS, k => bv[k] || av[k]) +
          Charts.stacked(BREAK_NAMES, bv, av, BREAK_COLORS, chartWidth(bd), 'cycles');
      } else bd.innerHTML = '<p class="muted">No cycle estimate.</p>';
    }

    const pr = $('[data-chart="paired"]', panel);
    if (pr) {
      const rows = [{ label: 'Instructions in file', before: iBefore, after: iAfter }];
      if (haveCycles) {
        const b = c.before, a = c.after;
        rows.push({ label: 'Executed instructions', before: num(b.executed), after: num(a.executed) });
        rows.push({ label: 'Stall cycles', before: num(b.stallCycles), after: num(a.stallCycles) });
        rows.push({ label: 'Branch penalty', before: num(b.branchPenalty), after: num(a.branchPenalty) });
        rows.push({ label: 'Total cycles', before: num(b.cycles), after: num(a.cycles) });
        rows.push({ label: 'CPI', before: num(b.cpi), after: num(a.cpi), beforeText: num(b.cpi).toFixed(2), afterText: num(a.cpi).toFixed(2) });
        rows.push({ label: 'Run time', before: num(b.microseconds), after: num(a.microseconds), beforeText: fmtTime(b.microseconds), afterText: fmtTime(a.microseconds) });
      }
      pr.innerHTML = Charts.paired(rows, chartWidth(pr));
    }

    const ps = $('[data-chart="passes"]', panel);
    if (ps) {
      const acts = Analytics.passActivity(res.log || '');
      const ran = new Set(passesRun);
      if (ran.has('schedx')) ran.add('sched');   // schedx logs as scheduling
      const rows = acts.map(p => ({ label: p.title, value: p.changes, note: ran.has(p.key) ? '' : 'not selected' }));
      ps.innerHTML = Charts.single(rows, chartWidth(ps), 'change(s)');
    }

    const mx = $('[data-chart="mix"]', panel);
    if (mx) {
      const mb = Analytics.instructionMix(diffCache.input.join('\n'));
      const ma = Analytics.instructionMix(diffCache.output.join('\n'));
      mx.innerHTML = Charts.legend(Analytics.KINDS, MIX_COLORS, k => mb[k] || ma[k]) +
        Charts.stacked(Analytics.KINDS, mb, ma, MIX_COLORS, chartWidth(mx), 'instructions');
    }
  }
  const redrawCharts = debounce(() => drawAnalyticsCharts(), 60);

  // ---------------------------------------------------------------- (d) equivalence
  const ABI = ['zero', 'ra', 'sp', 'gp', 'tp', 't0', 't1', 't2', 's0/fp', 's1', 'a0', 'a1', 'a2', 'a3', 'a4', 'a5', 'a6', 'a7',
    's2', 's3', 's4', 's5', 's6', 's7', 's8', 's9', 's10', 's11', 't3', 't4', 't5', 't6'];

  function signedDec(hex) {
    if (typeof hex !== 'string' || !/^0x[0-9a-f]+$/i.test(hex)) return '';
    try {
      const v = BigInt(hex);
      const bits = hex.length - 2 > 8 ? 64 : 32;
      return BigInt.asIntN(bits, v).toString();
    } catch (e) { return ''; }
  }
  function isZero(hex) { return typeof hex === 'string' && /^0x0*$/i.test(hex); }

  function regTable(regsA, regsB, compared, opts) {
    // regsB undefined -> single program (Kites runner)
    const single = regsB === undefined;
    const compSet = new Set((compared || []).map(s => { const m = /x(\d+)/.exec(s); return m ? 'x' + m[1] : s; }));
    let rows = '';
    for (let i = 0; i < 32; ++i) {
      const x = 'x' + i;
      const a = regsA ? regsA[x] : undefined;
      const b = single ? undefined : (regsB ? regsB[x] : undefined);
      const mismatch = !single && a !== undefined && b !== undefined && String(a).toLowerCase() !== String(b).toLowerCase();
      const zero = single ? isZero(a) : isZero(a) && isZero(b);
      if (opts && opts.onlyInteresting && !mismatch && zero && !compSet.has(x)) continue;
      const cls = [mismatch ? 'mismatch' : '', compSet.has(x) ? 'compared' : '', zero ? 'zero' : 'nonzero'].join(' ');
      const cell = v => v === undefined ? '<td class="num mono muted val">–</td><td class="num mono muted"></td>'
        : `<td class="num mono val">${esc(v)}</td><td class="num mono muted">${esc(signedDec(v))}</td>`;
      rows += `<tr class="${cls}"><td class="mono"><b>${ABI[i]}</b></td><td class="mono muted">${x}</td>${cell(a)}${single ? '' : cell(b)}` +
        `${single ? '' : `<td>${mismatch ? (compSet.has(x) ? '<b style="color:var(--bad)">differs</b>' : '<span class="muted">differs (not compared)</span>') : ''}</td>`}</tr>`;
    }
    const head = single
      ? '<tr><th>ABI</th><th>Reg</th><th class="num">Value</th><th class="num">Signed</th></tr>'
      : '<tr><th>ABI</th><th>Reg</th><th class="num">Original</th><th class="num">Signed</th><th class="num">Optimized</th><th class="num">Signed</th><th></th></tr>';
    return `<div class="table-wrap regs-tbl"><table class="tbl">${'<thead>' + head + '</thead>'}<tbody>${rows || '<tr><td colspan="7" class="muted">Nothing to show.</td></tr>'}</tbody></table></div>`;
  }

  function renderEquivalence() {
    const panel = $('[data-panel="equiv"]');
    const { res, req } = state.result;
    if (req.check === 'none') {
      const disabled = !(info && info.kites && info.kites.found);
      panel.innerHTML = `<div class="empty"><p>The Kites equivalence check was off for this run.</p>
        <p><button class="btn btn-primary" type="button" data-action="check-final" ${disabled ? 'disabled' : ''}>Run again with the check at the end</button>
        <button class="btn" type="button" data-action="check-each" ${disabled ? 'disabled' : ''}>… after every pass</button></p>
        ${disabled ? '<p class="small">Kites simulator not found: the equivalence check is off.</p>' : ''}</div>`;
      return;
    }
    if (!res.ok && !res.equivalence && !res.steps) {
      panel.innerHTML = '<div class="empty">The optimizer failed before the check could run. See the <b>Changes</b> tab.</div>';
      return;
    }
    const rep = res.equivalence;
    const verdict = equivVerdict(res);
    let html = '';

    // verdict badge
    let title, summary;
    if (verdict === 'good') {
      title = 'Equivalent';
      summary = req.check === 'each' && res.steps ? (res.steps.length ? `The code matched the original after every one of ${plural(res.steps.length, 'step')}.` : 'No pass changed the code.') : (rep && rep.summary) || '';
    } else if (verdict === 'bad') {
      title = 'NOT equivalent';
      summary = res.failedPass ? `Pass <b>${esc(res.failedPass)}</b> broke equivalence${failedRound(res) ? ` in round ${failedRound(res)}` : ''}. ${esc(rep && rep.summary || '')}` : esc(rep && rep.summary || '');
    } else {
      title = 'Could not run';
      summary = esc((rep && rep.summary) || res.error || 'Kites could not run the programs.');
      if (/time ?out|timed out/i.test(JSON.stringify(rep || res.error || ''))) summary += ' <span class="muted">(A run hit the time-out: the program may loop forever, or needs a longer time-out.)</span>';
      if (!(info && info.kites && info.kites.found)) summary += ' Kites simulator not found.';
    }
    const icon = verdict === 'good' ? '✓' : verdict === 'bad' ? '✗' : '!';
    html += `<div class="verdict ${verdict}"><div class="v-icon" aria-hidden="true">${icon}</div><div><div class="v-title">${title}</div>
      <div class="v-sum">${verdict === 'good' ? esc(summary) : summary}</div>
      <div class="small muted">VM: ${esc(vmLabel(req.vm))}${rep && rep.vm ? ` (<code>${esc(rep.vm)}</code>)` : ''} · registers: ${esc(req.regs)} · time-out ${esc(req.timeout)} s · exit code ${esc(res.exitCode)}</div></div></div>`;

    // timeline for "after every pass"
    if (req.check === 'each' && Array.isArray(res.steps)) {
      if (!res.steps.length) html += verdict === 'good' ? '<p class="muted">No pass changed the code, so there was nothing to check after a pass.</p>' : '';
      else {
        let lastRound = null, items = '';
        res.steps.forEach((s, i) => {
          if (s.round !== lastRound) { items += `<li class="round-sep" aria-hidden="true" style="border:0;background:none;padding:0">Round ${esc(s.round)}</li>`; lastRound = s.round; }
          const fail = !s.equivalent;
          items += `<li class="${fail ? 'fail' : 'ok'}" title="${esc(s.summary || '')}"><span class="r">${i + 1}.</span><code>${esc(s.pass)}</code><span class="m">${fail ? '✗' : '✓'}</span></li>`;
        });
        html += `<div class="timeline-wrap"><h3 class="small" style="color:var(--text-2)">Steps (round, pass, result)</h3><ul class="timeline">${items}</ul></div>`;
      }
      if (res.failedPass && res.failedCode) {
        html += `<div class="eq-section"><h3>Code right after <code>${esc(res.failedPass)}</code></h3>
          <div style="display:flex;gap:8px;margin-bottom:6px;flex-wrap:wrap"><button class="btn btn-sm" type="button" data-action="show-failed">Open full screen</button>
          <button class="btn btn-sm" type="button" data-action="dl-failed">Download</button>
          <button class="btn btn-sm" type="button" data-action="run-failed">Run on Kites</button></div>
          <pre class="output" style="max-height:340px">${numbered(res.failedCode)}</pre></div>`;
      }
    }

    if (rep) {
      const list = (items, cls) => items && items.length ? `<ul class="eq-list ${cls || ''}">${items.map(d => `<li>${esc(d)}</li>`).join('')}</ul>` : '<p class="muted small">None.</p>';
      html += `<div class="eq-grid">
        <div class="eq-section"><h3>Differences</h3>${list(rep.differences, 'diffs')}</div>
        <div class="eq-section"><h3>Notes</h3>${list(rep.notes)}</div></div>`;
      html += `<div class="eq-section"><h3>Compared registers</h3>${rep.compared && rep.compared.length
        ? `<div class="chips">${rep.compared.map(r => `<span class="chip">${esc(r)}</span>`).join('')}</div>` : '<p class="muted small">None.</p>'}</div>`;
      const o = rep.original || {}, p = rep.optimized || {};
      const errs = [o.error ? `<div class="error-box" style="margin-bottom:8px"><b>Original:</b> ${esc(o.error)}</div>` : '',
        p.error ? `<div class="error-box" style="margin-bottom:8px"><b>Optimized:</b> ${esc(p.error)}</div>` : ''].join('');
      if (errs) html += `<div class="eq-section">${errs}</div>`;
      if (o.registers || p.registers) {
        html += `<div class="eq-section"><div style="display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap">
          <h3>Registers at the end</h3><label class="regs-filter"><input type="checkbox" id="eq-only"> Only non-zero, compared or different</label></div>
          <div id="eq-regs">${regTable(o.registers, p.registers || null, rep.compared)}</div>
          <p class="small muted">● = compared register. A red row has a different value at the end.</p></div>`;
      }
      html += `<div class="eq-grid">
        <div class="eq-section"><h3>Program output: original</h3><pre class="output">${esc(o.output || '') || '<span class="muted">(no output)</span>'}</pre></div>
        <div class="eq-section"><h3>Program output: optimized</h3><pre class="output">${esc(p.output || '') || '<span class="muted">(no output)</span>'}</pre></div></div>`;
    }
    panel.innerHTML = html;
    const only = $('#eq-only', panel);
    if (only) only.addEventListener('change', () => {
      $('#eq-regs').innerHTML = regTable(rep.original && rep.original.registers, (rep.optimized && rep.optimized.registers) || null, rep.compared, { onlyInteresting: only.checked });
    });
  }
  function failedRound(res) {
    const s = (res.steps || []).find(x => !x.equivalent);
    return s ? s.round : '';
  }
  function numbered(code) {
    const lines = code.split('\n');
    const w = String(lines.length).length;
    return lines.map((l, i) => `<span class="muted">${String(i + 1).padStart(w, ' ')}</span>  ${esc(l)}`).join('\n');
  }
  function vmLabel(key) {
    const v = (info ? info.vms : FALLBACK.vms).find(x => x.key === key);
    return v ? v.label : key;
  }

  // ---------------------------------------------------------------- (e) log
  function highlightLog(log) {
    return log.split('\n').map(l => {
      const e = esc(l);
      if (/^=== Round \d+ ===$/.test(l)) return `<span class="lg-round">${e}</span>`;
      if (/^\[[^\]]+\]/.test(l) || /^=+ Unreachable Block/.test(l) || /^ {10}Loop Unrolling/.test(l)) return `<span class="lg-pass">${e}</span>`;
      if (/^-{8,}$|^={8,}$/.test(l)) return `<span class="lg-sep">${e}</span>`;
      return e;
    }).join('\n');
  }
  function renderLog() {
    const panel = $('[data-panel="log"]');
    const { res } = state.result;
    const log = res.log || '';
    panel.innerHTML = `<div class="diff-toolbar"><span class="muted small">${plural(log ? log.split('\n').length : 0, 'line')} · ${plural(Analytics.rounds(log), 'round')}</span>
      <span style="display:flex;gap:6px"><button class="btn btn-sm" type="button" data-action="copy-log">Copy</button><button class="btn btn-sm" type="button" data-action="log-full">Full screen</button></span></div>
      ${log ? `<pre class="log">${highlightLog(log)}</pre>` : '<div class="empty">The optimizer printed nothing.</div>'}
      ${!res.ok && res.error ? `<div class="error-box" style="margin-top:10px"><b>Error</b><pre>${esc(res.error)}</pre></div>` : ''}`;
  }

  // ---------------------------------------------------------------- tabs
  function selectTab(name, focus) {
    $$('.tab').forEach(t => {
      const on = t.dataset.tab === name;
      t.setAttribute('aria-selected', on ? 'true' : 'false');
      t.tabIndex = on ? 0 : -1;
      if (on && focus) t.focus();
    });
    $$('.tab-panel').forEach(p => { p.hidden = p.dataset.panel !== name; });
    store.set('tab', name);
    if (name === 'analytics') drawAnalyticsCharts();
  }
  function initTabs() {
    $('.tabs').addEventListener('click', e => { const t = e.target.closest('.tab'); if (t) selectTab(t.dataset.tab); });
    $('.tabs').addEventListener('keydown', e => {
      const tabs = $$('.tab');
      const i = tabs.findIndex(t => t.getAttribute('aria-selected') === 'true');
      let j = -1;
      if (e.key === 'ArrowRight') j = (i + 1) % tabs.length;
      else if (e.key === 'ArrowLeft') j = (i - 1 + tabs.length) % tabs.length;
      else if (e.key === 'Home') j = 0;
      else if (e.key === 'End') j = tabs.length - 1;
      if (j >= 0) { e.preventDefault(); selectTab(tabs[j].dataset.tab, true); }
    });
    const saved = store.get('tab', 'changes');
    selectTab($$('.tab').some(t => t.dataset.tab === saved) ? saved : 'changes');
    $$('.tab-panel').forEach(p => { if (!p.innerHTML.trim()) p.innerHTML = '<div class="empty">Press <b>Optimize</b> (or <kbd>Ctrl</kbd>+<kbd>Enter</kbd>) to see the results here.</div>'; });
  }

  // ---------------------------------------------------------------- downloads, copy
  function download(name, text) {
    const blob = new Blob([text], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }
  function outName(suffix) {
    const base = (pgEditor.fileName || 'program.s').replace(/\.(s|S|asm|txt)$/, '');
    return `${base}${suffix}.s`;
  }
  async function copyText(text) {
    try { await navigator.clipboard.writeText(text); toast('Copied'); }
    catch (e) {
      const ta = document.createElement('textarea');
      ta.value = text; document.body.appendChild(ta); ta.select();
      try { document.execCommand('copy'); toast('Copied'); } catch (e2) { toast('Could not copy.', true); }
      ta.remove();
    }
  }

  // ================================================================ Kites runner
  async function runKites() {
    const src = krEditor.ta.value;
    const resultEl = $('#kr-result');
    if (!src.trim()) { toast('Nothing to run: the program is empty.', true); return; }
    const timeout = parseInt($('#kr-timeout').value, 10);
    if (!(timeout >= 1 && timeout <= 600)) { toast('Time-out must be 1–600 seconds.', true); return; }
    const vm = $('#kr-vm').value;
    store.set('kr.vm', vm);
    store.set('kr.timeout', timeout);
    const btn = $('#kr-run');
    btn.disabled = true;
    btn.textContent = 'Running…';
    resultEl.innerHTML = '<div class="empty">Running on Kites…</div>';
    try {
      const res = await api('/api/kites/run', { source: src, vm, timeout }, { timeoutMs: (timeout + 30) * 1000 });
      const ok = !!res.ok;
      const timedOut = !ok && /time ?out|timed out/i.test(res.error || '');
      let html = `<div class="verdict ${ok ? 'good' : timedOut ? 'warn' : 'bad'}" style="margin-bottom:12px"><div class="v-icon" aria-hidden="true">${ok ? '✓' : '!'}</div>
        <div><div class="v-title">${ok ? 'Finished' : timedOut ? 'Timed out' : 'Failed'}</div>
        <div class="v-sum">${ok ? `Ran on ${esc(vmLabel(vm))}${res.vm ? ` (<code>${esc(res.vm)}</code>)` : ''}.` : esc(res.error || 'Kites could not run the program.')}</div>
        ${timedOut ? '<div class="small muted">The program may loop forever; try a longer time-out if it is just slow.</div>' : ''}</div></div>`;
      html += `<h3>Program output</h3><pre class="output">${esc(res.output || '') || '<span class="muted">(no output)</span>'}</pre>`;
      if (res.registers && Object.keys(res.registers).length) {
        html += `<div style="display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:8px"><h3>Registers</h3>
          <label class="regs-filter"><input type="checkbox" id="kr-only"> Only non-zero</label></div><div id="kr-regs">${regTable(res.registers, undefined, [])}</div>
          <p class="small muted">Non-zero registers are in bold.</p>`;
      }
      resultEl.innerHTML = html;
      const only = $('#kr-only');
      if (only) only.addEventListener('change', () => { $('#kr-regs').innerHTML = regTable(res.registers, undefined, [], { onlyInteresting: only.checked }); });
    } catch (e) {
      if (e.kind === 'network') { serverUp = false; loadInfo(); }
      resultEl.innerHTML = `<div class="error-box"><b>${e.kind === 'network' ? 'The server is not reachable.' : e.kind === 'timeout' ? 'The request timed out.' : 'The run failed.'}</b><pre>${esc(e.message)}</pre></div>`;
    } finally {
      btn.disabled = false;
      btn.textContent = 'Run on Kites';
    }
  }

  // ================================================================ wiring
  function init() {
    initTheme();
    initModal();
    Charts.installTips(document.body);

    const saveSource = debounce(() => {
      store.set('source', pgEditor.ta.value);
      store.set('fileName', pgEditor.fileName);
    }, 300);
    const updateInfo = () => {
      const t = pgEditor.ta.value;
      const lines = t ? t.split('\n').length : 0;
      $('#editor-info').textContent = `${plural(lines, 'line')} · ${plural(DiffUtil.countInstructions(t), 'instruction')}`;
      $('#editor-file').textContent = pgEditor.fileName || '';
      saveSource();
    };
    pgEditor = makeEditor($('#editor'), debounce(updateInfo, 120));
    krEditor = makeEditor($('#kr-editor'), debounce(() => store.set('kr.source', krEditor.ta.value), 300));
    pgEditor.ta.value = store.get('source', '');
    pgEditor.fileName = store.get('fileName', '');
    krEditor.ta.value = store.get('kr.source', '');
    $('#kr-timeout').value = store.get('kr.timeout', 10);
    syncEditor(pgEditor); syncEditor(krEditor); updateInfo();

    info = FALLBACK;
    initOptions();
    initCollapsing();
    initFab();
    initTabs();

    $('#example-select').addEventListener('change', e => { loadExample(e.target.value, pgEditor); e.target.value = ''; });
    $('#kr-example').addEventListener('change', e => { loadExample(e.target.value, krEditor); e.target.value = ''; });
    $('#btn-upload').addEventListener('click', () => $('#file-input').click());
    $('#file-input').addEventListener('change', e => { const f = e.target.files[0]; if (f) loadFile(pgEditor, f); e.target.value = ''; });
    $('#btn-clear').addEventListener('click', () => { setEditorText(pgEditor, '', ''); pgEditor.ta.focus(); });
    $('#btn-optimize').addEventListener('click', optimize);
    $('#btn-download').addEventListener('click', () => {
      if (state.result && state.result.res.output) download(outName('.opt'), state.result.res.output);
    });
    $('#kr-run').addEventListener('click', runKites);
    $('#kr-from-pg').addEventListener('click', () => setEditorText(krEditor, pgEditor.ta.value, pgEditor.fileName));
    $('#kr-from-out').addEventListener('click', () => { if (state.result) setEditorText(krEditor, state.result.res.output || '', outName('.opt')); });

    // results: jump between diff partners, buttons inside panels
    $('#results').addEventListener('click', e => {
      const line = e.target.closest('.dl.jump');
      if (line) {
        const side = line.closest('.dpane-body').dataset.side;
        jumpTo(side === 'in' ? 'out' : 'in', parseInt(line.dataset.partner, 10));
        line.classList.remove('flash'); void line.offsetWidth; line.classList.add('flash');
        return;
      }
      const act = e.target.closest('[data-action]');
      if (!act || !state.result) return;
      const res = state.result.res;
      switch (act.dataset.action) {
        case 'check-final': case 'check-each':
          $$('input[name="check"]').forEach(r => { r.checked = r.value === (act.dataset.action === 'check-final' ? 'final' : 'each'); });
          readOptsFromUi();
          optimize();
          break;
        case 'show-failed': {
          const pre = document.createElement('pre');
          pre.className = 'log';
          pre.innerHTML = numbered(res.failedCode || '');
          openModal(`Code after ${res.failedPass}`, pre, true);
          break;
        }
        case 'dl-failed': download(outName(`.broken-${res.failedPass}-r${failedRound(res)}`), res.failedCode || ''); break;
        case 'run-failed': setEditorText(krEditor, res.failedCode || '', outName(`.broken-${res.failedPass}`)); location.hash = '#/kites'; break;
        case 'copy-log': copyText(res.log || ''); break;
        case 'log-full': {
          const pre = document.createElement('pre');
          pre.className = 'log';
          pre.innerHTML = highlightLog(res.log || '');
          openModal('Optimizer log', pre, true);
          break;
        }
      }
    });
    $('#results').addEventListener('change', e => {
      if (e.target.name === 'blockview') { blockView = e.target.value; renderBlocks(); }
    });
    document.addEventListener('click', e => {
      if (e.target.closest('[data-action="retry-info"]')) loadInfo().then(up => toast(up ? 'Connected to the server.' : 'Still cannot reach the server.', !up));
    });

    // Ctrl/Cmd+Enter
    document.addEventListener('keydown', e => {
      if (e.key === 'Enter' && (e.ctrlKey || e.metaKey)) {
        const page = (location.hash.replace(/^#\/?/, '').split('/')[0]) || 'home';
        if (page === 'kites') { e.preventDefault(); if (!$('#kr-run').disabled) runKites(); }
        else if (page === 'playground') { e.preventDefault(); if (!state.running) optimize(); }
      }
    });

    if (window.ResizeObserver) new ResizeObserver(redrawCharts).observe($('#results'));
    else window.addEventListener('resize', redrawCharts);

    window.addEventListener('hashchange', route);
    route();
    loadInfo().then(() => {
      // first visit: start with an example so the page is not empty
      if (!pgEditor.ta.value.trim() && info.examples && info.examples.length) {
        const first = info.examples.find(n => /(^|\/)workflow\.s$/.test(n)) || info.examples[0];
        loadExample(first, pgEditor);
      }
    });
    // keep the status fresh while the server is down
    setInterval(() => { if (serverUp === false && !document.hidden) loadInfo(); }, 15000);
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init); else init();
})();
