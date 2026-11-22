/* Hand-made SVG charts (no library). Each function returns an SVG string drawn for a given
   pixel width; app.js re-draws on resize. Hover text comes from data-tip attributes. */
(function (global) {
  'use strict';

  const esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const fmt = v => Math.round(v).toLocaleString('en-US');

  // bar with a rounded data end (right), square at the baseline
  function bar(x, y, w, h, fill, tip) {
    if (w <= 0.5) return '';
    const r = Math.min(4, w / 2, h / 2);
    const d = `M${x},${y}H${x + w - r}Q${x + w},${y} ${x + w},${y + r}V${y + h - r}Q${x + w},${y + h} ${x + w - r},${y + h}H${x}Z`;
    return `<path class="hit" d="${d}" fill="${fill}"${tip ? ` data-tip="${esc(tip)}"` : ''}/>`;
  }

  function measure(text, size) { return String(text).length * (size || 12) * 0.56; }

  function labelW(width, labels) {
    const longest = Math.max(40, ...labels.map(l => measure(l)));
    return Math.min(Math.max(70, longest + 12), Math.max(80, width * 0.34));
  }

  function clip(text, px) {
    const max = Math.max(3, Math.floor(px / (12 * 0.56)));
    return text.length > max ? text.slice(0, max - 1) + '…' : text;
  }

  function pct(before, after) {
    if (before <= 0 || Math.round(after - before) === 0) return '';
    const p = 100 * (after - before) / before;
    return (p > 0 ? '+' : '') + p.toFixed(1) + '%';
  }

  /* Paired before/after bars, each row on its own scale.
     rows: [{label, before, after, beforeText?, afterText?}] */
  function paired(rows, width) {
    if (!rows.length) return '<p class="muted">Nothing to show.</p>';
    const lw = labelW(width, rows.map(r => r.label));
    const valueW = Math.min(150, width * 0.3);
    const plotW = Math.max(40, width - lw - valueW - 8);
    const rowH = 36;
    let y = 0, out = '';
    for (const r of rows) {
      const m = Math.max(1e-9, r.before, r.after);
      const bt = r.beforeText != null ? r.beforeText : fmt(r.before);
      const at = r.afterText != null ? r.afterText : fmt(r.after);
      const ch = pct(r.before, r.after);
      const tip = `${r.label}\nbefore: ${bt}\nafter: ${at}\n${ch ? 'change: ' + ch : 'no change'}`;
      const w1 = plotW * r.before / m, w2 = plotW * r.after / m;
      out += `<text x="0" y="${y + 18}">${esc(clip(r.label, lw - 8))}</text>`;
      out += `<rect x="${lw}" y="${y}" width="${plotW + valueW}" height="${rowH - 6}" fill="transparent" class="hit" data-tip="${esc(tip)}"/>`;
      out += bar(lw, y + 3, w1, 11, 'var(--ch-before)', tip);
      out += bar(lw, y + 16, w2, 11, 'var(--ch-after)', tip);
      out += `<text class="mutedt" x="${lw + w1 + 6}" y="${y + 12.5}" font-size="11">${esc(bt)}</text>`;
      out += `<text x="${lw + w2 + 6}" y="${y + 25.5}" font-size="11">${esc(at)}${ch ? ' (' + ch + ')' : ''}</text>`;
      y += rowH;
    }
    return `<svg class="chart" viewBox="0 0 ${width} ${y}" width="${width}" height="${y}" role="img" aria-label="Before and after bars">${out}</svg>`;
  }

  /* Horizontal stacked bars: rows "Before" and "After", one segment per category.
     names: category names, data: {before:[...], after:[...]}, colors: css colours */
  function stacked(names, before, after, colors, width, unit) {
    const rowsData = [['Before', before], ['After', after]];
    const totals = rowsData.map(r => r[1].reduce((a, b) => a + b, 0));
    const maxTotal = Math.max(1, ...totals);
    const lw = 62, valueW = 80;
    const plotW = Math.max(40, width - lw - valueW);
    let y = 0, out = '';
    rowsData.forEach(([name, data], r) => {
      out += `<text x="0" y="${y + 17}">${name}</text>`;
      let x = lw;
      data.forEach((v, k) => {
        if (!v) return;
        const w = plotW * v / maxTotal;
        const segW = Math.max(1, w - 2);   // 2px surface gap between segments
        const tip = `${names[k]} (${name})\n${fmt(v)} of ${fmt(totals[r])} ${unit} (${(100 * v / Math.max(1, totals[r])).toFixed(1)}%)`;
        out += `<rect class="hit" x="${x}" y="${y + 2}" width="${segW}" height="22" rx="2" fill="${colors[k]}" data-tip="${esc(tip)}"/>`;
        const label = fmt(v);
        if (measure(label, 11) + 8 < segW) out += `<text class="inbar" x="${x + segW / 2}" y="${y + 17}" text-anchor="middle" pointer-events="none">${label}</text>`;
        x += w;
      });
      out += `<text class="mutedt" x="${x + 6}" y="${y + 17}">${fmt(totals[r])}</text>`;
      y += 34;
    });
    return `<svg class="chart" viewBox="0 0 ${width} ${y}" width="${width}" height="${y}" role="img" aria-label="Stacked bars, before and after">${out}</svg>`;
  }

  function legend(names, colors, keep) {
    return '<div class="chart-legend">' + names.map((n, k) => keep && !keep(k) ? '' :
      `<span><i style="background:${colors[k]}"></i>${esc(n)}</span>`).join('') + '</div>';
  }

  /* One bar per row. rows: [{label, value, note?}] */
  function single(rows, width, unitWord) {
    if (!rows.length) return '<p class="muted">Nothing to show.</p>';
    const lw = labelW(width, rows.map(r => r.label));
    const valueW = 50;
    const plotW = Math.max(40, width - lw - valueW);
    const max = Math.max(1, ...rows.map(r => r.value));
    let y = 0, out = '';
    for (const r of rows) {
      const w = plotW * r.value / max;
      const tip = `${r.label}: ${fmt(r.value)} ${unitWord}${r.note ? '\n' + r.note : ''}`;
      out += `<rect x="0" y="${y}" width="${width}" height="22" fill="transparent" class="hit" data-tip="${esc(tip)}"/>`;
      out += `<text x="0" y="${y + 15}" ${r.value ? '' : 'class="mutedt"'}>${esc(clip(r.label, lw - 8))}</text>`;
      out += bar(lw, y + 5, w, 12, 'var(--ch-after)', tip);
      out += `<text x="${lw + w + 6}" y="${y + 15}" ${r.value ? '' : 'class="mutedt"'}>${fmt(r.value)}</text>`;
      y += 25;
    }
    return `<svg class="chart" viewBox="0 0 ${width} ${y}" width="${width}" height="${y}" role="img" aria-label="Bar chart">${out}</svg>`;
  }

  // one floating tool tip for every chart
  let tipEl = null;
  function installTips(root) {
    if (!tipEl) {
      tipEl = document.createElement('div');
      tipEl.className = 'chart-tip';
      tipEl.hidden = true;
      document.body.appendChild(tipEl);
    }
    root.addEventListener('mousemove', e => {
      const t = e.target.closest && e.target.closest('[data-tip]');
      if (!t || !root.contains(t)) { tipEl.hidden = true; return; }
      tipEl.textContent = t.getAttribute('data-tip');
      tipEl.hidden = false;
      const pad = 14, w = tipEl.offsetWidth, h = tipEl.offsetHeight;
      let x = e.clientX + pad, y = e.clientY + pad;
      if (x + w > window.innerWidth - 8) x = e.clientX - w - pad;
      if (y + h > window.innerHeight - 8) y = e.clientY - h - pad;
      tipEl.style.left = x + 'px';
      tipEl.style.top = y + 'px';
    });
    root.addEventListener('mouseleave', () => { if (tipEl) tipEl.hidden = true; });
  }

  global.Charts = { paired, stacked, single, legend, installTips, fmt, pct };
})(typeof window !== 'undefined' ? window : globalThis);
