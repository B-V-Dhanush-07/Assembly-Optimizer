/* Line diff of the input and the optimized output.
   A faithful port of gui/DiffUtil.cpp:

   Every line that differs gets one of four kinds:
     removed  only in the input: the optimizer deleted it
     changed  rewritten in place: input line X became output line Y (different text)
     moved    the same text is in both, but at another position; 'partner' is where it went
     added    only in the output: a new line (unrolling, a rewrite, ...)

   1. LCS on the normalised lines: the longest run of lines that stayed in order.
   2. Every input line outside the LCS whose exact text is also outside the LCS in the output
      was reordered: pair them up as "moved" (first free copy, in order).
   3. What is left of the deleted / inserted lines near the same place (same gap between two
      LCS lines, or one gap apart) that look like one instruction rewritten is "changed"
      (similarity score of at least 3).
   4. Anything still unpaired is "removed" (input) or "added" (output). */
(function (global) {
  'use strict';

  const LABEL_RE = /^\s*[A-Za-z0-9_.$]+:\s*/;

  // QString::simplified(): trim and collapse inner white space to one space
  function simplified(s) { return s.replace(/\s+/g, ' ').trim(); }

  function stripLine(line) {
    const hash = line.indexOf('#');
    if (hash >= 0) line = line.slice(0, hash);
    line = line.trim();
    let m = LABEL_RE.exec(line);
    while (m) { line = line.slice(m[0].length); m = LABEL_RE.exec(line); }
    return line;
  }

  function countInstructions(text) {
    let count = 0;
    for (const raw of text.split('\n')) {
      const line = stripLine(raw);
      if (!line || line.startsWith('.')) continue;
      ++count;
    }
    return count;
  }

  // "add a0, a1, t0  # x" -> ["add", "a0", "a1", "t0"]; labels in front are dropped
  function tokens(line) {
    let code = line;
    const hash = code.indexOf('#');
    if (hash >= 0) code = code.slice(0, hash);
    const colon = code.lastIndexOf(':');
    if (colon >= 0) code = code.slice(colon + 1);
    return code.split(/[^A-Za-z0-9_.]+/).filter(t => t.length > 0);
  }

  // destination +3, mnemonic +2, +1 for every other shared operand. 0 = nothing in common.
  function similarity(x, y) {
    const a = tokens(x), b = tokens(y);
    if (!a.length || !b.length) return 0;
    let score = 0;
    if (a[0] === b[0]) score += 2;
    if (a.length > 1 && b.length > 1 && a[1] === b[1]) score += 3;
    const rest = b.slice(1);
    for (let i = 2; i < a.length; ++i) if (rest.includes(a[i])) ++score;
    return score;
  }

  /* rawA: input lines, rawB: output lines, bOffset: added to output line numbers.
     Returns { input: [mark], output: [mark], removed, changed, moved, added, skipped }
     mark = { line (0-based in its pane), kind, partner (0-based in the other pane or -1), partnerText } */
  function diffLines(rawA, rawB, bOffset) {
    const d = { input: [], output: [], removed: 0, changed: 0, moved: 0, added: 0, skipped: false };
    const a = rawA.map(simplified), b = rawB.map(simplified);

    let pre = 0;
    while (pre < a.length && pre < b.length && a[pre] === b[pre]) ++pre;
    let suf = 0;
    while (suf < a.length - pre && suf < b.length - pre &&
           a[a.length - 1 - suf] === b[b.length - 1 - suf]) ++suf;

    const n = a.length - pre - suf;
    const m = b.length - pre - suf;
    if (n * m > 9000000) { d.skipped = true; return d; }

    const W = m + 1;
    const lcs = new Int32Array((n + 1) * W);
    for (let i = n - 1; i >= 0; --i) {
      for (let j = m - 1; j >= 0; --j) {
        if (a[pre + i] === b[pre + j]) lcs[i * W + j] = lcs[(i + 1) * W + j + 1] + 1;
        else lcs[i * W + j] = Math.max(lcs[(i + 1) * W + j], lcs[i * W + j + 1]);
      }
    }

    const deleted = [], inserted = [];
    let i = 0, j = 0, gap = 0;
    while (i < n || j < m) {
      if (i < n && j < m && a[pre + i] === b[pre + j]) {
        ++i; ++j; ++gap;
      } else if (j >= m || (i < n && lcs[(i + 1) * W + j] >= lcs[i * W + j + 1])) {
        if (a[pre + i] !== '') deleted.push({ line: pre + i, gap, used: false });
        ++i;
      } else {
        if (b[pre + j] !== '') inserted.push({ line: pre + j, gap, used: false });
        ++j;
      }
    }

    function addPair(kind, la, lb) {
      d.input.push({ line: la, kind, partner: lb + bOffset, partnerText: rawB[lb].trim() });
      d.output.push({ line: lb + bOffset, kind, partner: la, partnerText: rawA[la].trim() });
    }

    // 2. moved: same text on both sides
    const freeInserted = new Map();
    inserted.forEach((ins, k) => {
      const key = b[ins.line];
      if (!freeInserted.has(key)) freeInserted.set(key, []);
      freeInserted.get(key).push(k);
    });
    for (const del of deleted) {
      const q = freeInserted.get(a[del.line]);
      if (!q || !q.length) continue;
      const ins = inserted[q.shift()];
      del.used = ins.used = true;
      addPair('moved', del.line, ins.line);
      ++d.moved;
    }

    // 3. changed: same instruction rewritten, first inside the same gap, then one gap apart
    for (let maxGapDistance = 0; maxGapDistance <= 1; ++maxGapDistance) {
      const needed = 3;
      for (const del of deleted) {
        if (del.used) continue;
        let best = -1, bestScore = needed - 1;
        for (let c = 0; c < inserted.length; ++c) {
          const ins = inserted[c];
          if (ins.used || Math.abs(ins.gap - del.gap) > maxGapDistance) continue;
          const score = similarity(a[del.line], b[ins.line]);
          if (score > bestScore) { bestScore = score; best = c; }
        }
        if (best < 0) continue;
        const ins = inserted[best];
        del.used = ins.used = true;
        addPair('changed', del.line, ins.line);
        ++d.changed;
      }
    }

    // 4. the rest
    for (const del of deleted)
      if (!del.used) { d.input.push({ line: del.line, kind: 'removed', partner: -1, partnerText: '' }); ++d.removed; }
    for (const ins of inserted)
      if (!ins.used) { d.output.push({ line: ins.line + bOffset, kind: 'added', partner: -1, partnerText: '' }); ++d.added; }
    return d;
  }

  const NAMES = { removed: 'Removed', changed: 'Changed', moved: 'Moved', added: 'Added' };

  function tag(mark, inInput) {
    const other = String(mark.partner + 1);
    switch (mark.kind) {
      case 'removed': return '−';
      case 'added': return '+';
      case 'changed': return '~' + other;
      case 'moved': return (inInput ? '→' : '←') + other;
    }
    return '';
  }

  function tip(mark, inInput) {
    const other = mark.partner + 1;
    switch (mark.kind) {
      case 'removed': return 'Removed: this line is not in the optimized output.';
      case 'added': return 'Added: a new line that is not in the input (unrolling, a rewrite, ...).';
      case 'changed': return (inInput ? `Changed: rewritten as output line ${other}: ` : `Changed: rewritten from input line ${other}: `) +
        mark.partnerText + '\nClick to jump there.';
      case 'moved': return (inInput ? `Moved: same instruction, reordered: it is now output line ${other}.`
                                    : `Moved: same instruction, reordered: it was input line ${other}.`) + '\nClick to jump there.';
    }
    return '';
  }

  function summary(d) {
    const parts = [];
    if (d.removed) parts.push(`${d.removed} removed`);
    if (d.changed) parts.push(`${d.changed} changed`);
    if (d.moved) parts.push(`${d.moved} moved`);
    if (d.added) parts.push(`${d.added} added`);
    return parts.join(' · ');
  }

  global.DiffUtil = { diffLines, countInstructions, similarity, tokens, tag, tip, summary, NAMES, stripLine };
})(typeof window !== 'undefined' ? window : globalThis);
