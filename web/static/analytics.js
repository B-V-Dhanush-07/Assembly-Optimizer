/* Analytics numbers, ported from gui/Analytics.cpp:
   changes per pass (counted from the pass log), rounds, and the instruction mix. */
(function (global) {
  'use strict';

  // log marker -> pass. Each marker is printed once per change (unrolling: once per loop,
  // scheduling: once per reordered block or hoisted instruction).
  const MARKERS = [
    { prefix: '========== Unreachable Block', key: 'unreach', title: 'Unreachable code' },
    { prefix: '[Constant Propagation]',       key: 'cpf',     title: 'Constant prop. & folding' },
    { prefix: '[Copy Propagation]',           key: 'cp',      title: 'Copy propagation' },
    { prefix: '[Common Subexpression',        key: 'ecs',     title: 'Common subexpressions' },
    { prefix: '[Peephole Optimization]',      key: 'po',      title: 'Peephole' },
    { prefix: '[DCE]',                        key: 'dce',     title: 'Dead code' },
    { prefix: '[Loop Invariant Code Motion]', key: 'licm',    title: 'Loop-invariant motion' },
    { prefix: '          Loop Unrolling',     key: 'lu',      title: 'Loop unrolling' },
    { prefix: '[Scheduling',                  key: 'sched',   title: 'Scheduling' },
  ];

  function passActivity(log) {
    const result = MARKERS.map(m => ({ key: m.key, title: m.title, changes: 0 }));
    for (const line of (log || '').split('\n')) {
      for (let i = 0; i < MARKERS.length; ++i)
        if (line.startsWith(MARKERS[i].prefix)) { ++result[i].changes; break; }
    }
    return result;
  }

  function rounds(log) {
    let last = 1;
    const re = /^=== Round (\d+) ===$/gm;
    let m;
    while ((m = re.exec(log || '')) !== null) last = Math.max(last, parseInt(m[1], 10));
    return last;
  }

  const KINDS = ['ALU', 'Load', 'Store', 'Mul/Div', 'Branch/Jump', 'NOP', 'Other'];
  const LABEL_RE = /^\s*[A-Za-z0-9_.$]+:\s*/;
  const LOADS = new Set(['lb','lh','lw','ld','lbu','lhu','lwu','flw','fld','lwsp','ldsp','flwsp','fldsp']);
  const STORES = new Set(['sb','sh','sw','sd','fsw','fsd','swsp','sdsp','fswsp','fsdsp']);
  const CONTROL = new Set(['j','jal','jr','jalr','ret','call','tail','beq','bne','blt','bge','bltu',
    'bgeu','beqz','bnez','blez','bgez','bltz','bgtz','bgt','ble','bgtu','bleu']);
  const OTHER = new Set(['ecall','ebreak','fence','fence.i','wfi','csrr','csrw','csrrw','csrrs','csrrc',
    'csrrwi','csrrsi','csrrci']);

  // [ALU, Load, Store, MulDiv, Control, Nop, Other]
  function instructionMix(text) {
    const mix = [0, 0, 0, 0, 0, 0, 0];
    for (let line of (text || '').split('\n')) {
      const hash = line.indexOf('#');
      if (hash >= 0) line = line.slice(0, hash);
      line = line.trim();
      let m = LABEL_RE.exec(line);
      while (m) { line = line.slice(m[0].length); m = LABEL_RE.exec(line); }
      if (!line || line.startsWith('.')) continue;
      let op = line.split(/\s+/)[0].toLowerCase();
      if (op.startsWith('c.')) op = op.slice(2);
      if (op === 'nop') ++mix[5];
      else if (LOADS.has(op)) ++mix[1];
      else if (STORES.has(op)) ++mix[2];
      else if (op.startsWith('mul') || op.startsWith('div') || op.startsWith('rem')) ++mix[3];
      else if (CONTROL.has(op)) ++mix[4];
      else if (OTHER.has(op) || op.startsWith('amo') || op.startsWith('lr.') || op.startsWith('sc.')) ++mix[6];
      else ++mix[0];
    }
    return mix;
  }

  global.Analytics = { passActivity, rounds, instructionMix, KINDS, MARKERS };
})(typeof window !== 'undefined' ? window : globalThis);
