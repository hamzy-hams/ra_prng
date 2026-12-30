/* SPDX-License-Identifier: Apache-2.0
 *
 * RA-PRNG v1.0.0 — Interactive Multi-Family Step-by-Step Visualizer Controller
 * Renders I_2D(key, addr) + Core(T, O) stacked-binary workbenches, dynamic SVG
 * signal wires, Diff HUD bit-flip cascades, and 2D Grid / Golden KAT verification
 * for RA64, RA32, RA4x32, RA32x32-vec, and RA32-rtl.
 */
(function () {
  'use strict';

  const C = window.RAFamilyCore;
  if (!C) throw new Error('RAFamilyCore must be loaded before app.js');

  /* ===================================================================== *
   * 1. Application State                                                  *
   * ===================================================================== */
  const state = {
    memberId: 'ra64',
    coordMode: '2d',       // '2d' | 'seed64'
    inputMode: 'hex',      // 'hex' | 'utf8'
    keyText: C.MEMBERS.ra64.defaultKey,
    addrText: C.MEMBERS.ra64.defaultAddr,
    seed64Text: '0x0',
    numSteps: 16,
    currentStep: 0,        // 0 = I_2D init; 1..numSteps = Core(T, O) step
    ra64Format: 'split',   // 'split' | 'full'
    vecLane: 0,
    vecPreMix: true,
    showHex: true,
    activeView: 'algo',    // 'algo' | 'diff' | 'kat'
    hoveredPin: null,
    hoveredSig: null,
    playTimer: null,
    playSpeed: 5,
    diffKeyMask: 1n,       // bit 0 flipped by default for instant avalanche demo
    diffAddrMask: 0n,
    diffStep: 1,
    activeEdges: [],
    trace: null,
    selfTest: null
  };

  /* ===================================================================== *
   * 2. DOM References                                                     *
   * ===================================================================== */
  const $ = (id) => document.getElementById(id);
  const el = {
    memberSelect: $('member-select'),
    coordModeSelect: $('coord-mode-select'),
    inputModeSelect: $('input-mode-select'),
    encModeWrap: $('enc-mode-wrap'),
    keyWrap: $('key-wrap'),
    addrWrap: $('addr-wrap'),
    seed64Wrap: $('seed64-wrap'),
    keyInput: $('key-input'),
    addrInput: $('addr-input'),
    seed64Input: $('seed64-input'),
    btnKat0: $('btn-kat-0'),
    btnKat1234: $('btn-kat-1234'),
    ra64FmtWrap: $('ra64-fmt-wrap'),
    ra64FmtSelect: $('ra64-fmt-select'),
    vecLaneWrap: $('vec-lane-wrap'),
    vecLaneSelect: $('vec-lane-select'),
    vecPremixWrap: $('vec-premix-wrap'),
    vecPremixCheck: $('vec-premix-check'),
    stepsInput: $('steps-input'),
    btnFirst: $('btn-first'),
    btnPrev: $('btn-prev'),
    btnPlay: $('btn-play'),
    btnNext: $('btn-next'),
    btnLast: $('btn-last'),
    stepBadge: $('step-badge'),
    speedSlider: $('speed-slider'),
    btnHex: $('btn-hex'),
    selftestPill: $('selftest-pill'),
    metaBanner: $('meta-banner'),
    fourColCanvas: $('four-col-canvas'),

    memberSpecs: $('member-specs'),
    stepExplain: $('step-explain'),
    asciiFlow: $('ascii-flow'),
    outputColSub: $('output-col-sub'),
    outputTable: $('output-table'),
    workbenchTitle: $('workbench-title'),
    workbenchStageBadge: $('workbench-stage-badge'),
    workbenchStage: $('workbench-stage'),
    flowSvg: $('flow-svg'),
    wvarsDetails: $('wvars-details'),
    wvarsSummary: $('wvars-summary'),
    wvarsBody: $('wvars-body'),
    calcCanvas: $('calc-canvas'),
    stateColSub: $('state-col-sub'),
    stateInspector: $('state-inspector'),

    diffStepSelect: $('diff-step-select'),
    btnFlipK0: $('btn-flip-k0'),
    btnFlipKmsb: $('btn-flip-kmsb'),
    btnFlipA0: $('btn-flip-a0'),
    btnFlipAmsb: $('btn-flip-amsb'),
    btnDiffReset: $('btn-diff-reset'),
    diffKeyHex: $('diff-key-hex'),
    diffAddrHex: $('diff-addr-hex'),
    diffKeyStrip: $('diff-key-strip'),
    diffAddrStrip: $('diff-addr-strip'),
    diffCascadeSub: $('diff-cascade-sub'),
    diffCascadeBody: $('diff-cascade-body'),
    diffStreamMean: $('diff-stream-mean'),
    diffStreamBody: $('diff-stream-body'),

    katGlobalSummary: $('kat-global-summary'),
    katTableBody: $('kat-table-body'),
    coordGridSub: $('coord-grid-sub'),
    coordGridBody: $('coord-grid-body'),
    doubleSub: $('double-sub'),
    doubleBody: $('double-body')
  };

  /* ===================================================================== *
   * 3. Formatting & Bit-Coloring Helpers                                  *
   * ===================================================================== */
  function esc(s) {
    return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
  }

  function groupBits(b) {
    let out = '';
    for (let i = 0; i < b.length; i += 8) {
      if (i > 0) out += ' ';
      out += b.slice(i, i + 8);
    }
    return out;
  }

  function fmtBits32(val, highlight) {
    const b = C.bin32(val);
    if (!highlight) return groupBits(b);
    let html = '';
    for (let i = 0; i < 32; i++) {
      if (i > 0 && i % 8 === 0) html += ' ';
      const ch = b[i];
      if (highlight.type === 'rotl' && i >= 32 - highlight.amt) {
        html += '<span class="b-rot-wrap">' + ch + '</span>';
      } else if (highlight.type === 'shr' && i < highlight.amt) {
        html += '<span class="b-shift-zero">' + ch + '</span>';
      } else if (highlight.type === 'shl' && i >= 32 - highlight.amt) {
        html += '<span class="b-shift-zero">' + ch + '</span>';
      } else {
        html += ch;
      }
    }
    return html;
  }

  function fmtBits64(val, highlight) {
    const v = C.u64(val);
    const b = C.bin64(v);
    if (state.ra64Format === 'full') {
      let html = '';
      for (let i = 0; i < 64; i++) {
        if (i > 0 && i % 8 === 0) html += ' ';
        const ch = b[i];
        if (highlight && highlight.type === 'rotl' && i >= 64 - highlight.amt) {
          html += '<span class="b-rot-wrap">' + ch + '</span>';
        } else if (highlight && highlight.type === 'shr' && i < highlight.amt) {
          html += '<span class="b-shift-zero">' + ch + '</span>';
        } else if (highlight && highlight.type === 'shl' && i >= 64 - highlight.amt) {
          html += '<span class="b-shift-zero">' + ch + '</span>';
        } else {
          html += ch;
        }
      }
      return html;
    }
    const renderHalf = (offset) => {
      let h = '';
      for (let j = 0; j < 32; j++) {
        const i = offset + j;
        if (j > 0 && j % 8 === 0) h += ' ';
        const ch = b[i];
        if (highlight && highlight.type === 'rotl' && i >= 64 - highlight.amt) {
          h += '<span class="b-rot-wrap">' + ch + '</span>';
        } else if (highlight && highlight.type === 'shr' && i < highlight.amt) {
          h += '<span class="b-shift-zero">' + ch + '</span>';
        } else if (highlight && highlight.type === 'shl' && i >= 64 - highlight.amt) {
          h += '<span class="b-shift-zero">' + ch + '</span>';
        } else {
          h += ch;
        }
      }
      return h;
    };
    return (
      '<span class="bits-split">' +
        '<span class="bits-half"><span class="half-tag">hi</span>' + renderHalf(0) + '</span>' +
        '<span class="bits-half"><span class="half-tag">lo</span>' + renderHalf(32) + '</span>' +
      '</span>'
    );
  }

  function optHex32(val) {
    return state.showHex ? '<span class="hex-side">0x' + C.hex32(val) + '</span>' : '';
  }

  function optHex64(val) {
    return state.showHex ? '<span class="hex-side">0x' + C.hex64(val) + '</span>' : '';
  }

  function binDiffHtml(valB, diffMask, bits) {
    const bStr = bits === 64 ? C.bin64(valB) : C.bin32(valB);
    const dStr = bits === 64 ? C.bin64(diffMask) : C.bin32(diffMask);
    const renderChunk = (start, len) => {
      let html = '';
      for (let j = 0; j < len; j++) {
        const i = start + j;
        if (j > 0 && j % 8 === 0) html += ' ';
        html += dStr[i] === '1'
          ? '<span class="b-diff-one">' + bStr[i] + '</span>'
          : bStr[i];
      }
      return html;
    };
    if (bits === 64) {
      return (
        '<span class="bits-split">' +
          '<span class="bits-half"><span class="half-tag">hi</span>' + renderChunk(0, 32) + '</span>' +
          '<span class="bits-half"><span class="half-tag">lo</span>' + renderChunk(32, 32) + '</span>' +
        '</span>'
      );
    }
    return renderChunk(0, 32);
  }

  /* Stacked-binary workbench row builder */
  function opLine(opts) {
    const pinAttr = opts.pin ? ' data-pin="' + esc(opts.pin) + '"' : '';
    const sigAttr = opts.sig ? ' data-sig="' + esc(opts.sig) + '"' : '';
    const cls = ['op-line'];
    if (opts.underlined) cls.push('underlined');
    if (opts.outKind) cls.push('is-fn-out', opts.outKind);
    if (opts.sig && state.hoveredSig === opts.sig) cls.push('sig-hot');
    const pinGlyph = opts.opGlyph || '';
    const suffix = opts.suffix || '';
    return (
      '<div class="' + cls.join(' ') + '"' + pinAttr + sigAttr + '>' +
        '<span class="op-pin">' + pinGlyph + '</span>' +
        '<span class="op-label">' + opts.label + '</span>' +
        '<span class="op-bits">' + opts.bits + '</span>' +
        '<span class="op-suffix">' + suffix + '</span>' +
      '</div>'
    );
  }

  function opGroup(title, rightNote, rowsHtml) {
    return (
      '<div class="op-group">' +
        '<div class="op-header-tag"><span>' + title + '</span><span class="muted">' + (rightNote || '') + '</span></div>' +
        rowsHtml.join('') +
      '</div>'
    );
  }

  function pathDivider(cls, leftText, rightText) {
    return '<div class="path-divider ' + cls + '"><span>' + leftText + '</span><span>' + (rightText || '') + '</span></div>';
  }

  function wvarsLayout(constHdr, constItems, varsHdr, varRows) {
    const rows = constItems.map((it) => {
      const cls = 'const-row' + (it.wide ? ' is-wide' : '');
      if (it.rawHtml) {
        return '<div class="' + cls + '">' + it.rawHtml + '</div>';
      }
      const note = it.note ? ' <span class="muted">(' + esc(it.note) + ')</span>' : '';
      return '<div class="' + cls + '"><code class="' + (it.nameCls || 'c-wl') + '">' + esc(it.name) + '</code> = ' + esc(it.val) + note + '</div>';
    });
    return (
      '<div class="const-section">' +
        '<div class="wvars-subhdr">' + esc(constHdr) + '</div>' +
        '<div class="const-grid">' + rows.join('') + '</div>' +
      '</div>' +
      '<div class="vars-section">' +
        '<div class="wvars-subhdr">' + esc(varsHdr) + '</div>' +
        varRows.join('') +
      '</div>'
    );
  }

  /* ===================================================================== *
   * 4. SVG Bus Wire Router                                                *
   * ===================================================================== */
  function drawFlowWires() {
    const svg = el.flowSvg;
    const stage = el.workbenchStage;
    if (!svg || !stage) return;
    const stRect = stage.getBoundingClientRect();
    if (stRect.width < 10 || stRect.height < 10) return;

    svg.setAttribute('viewBox', '0 0 ' + stRect.width + ' ' + stRect.height);
    const ns = 'http://www.w3.org/2000/svg';
    while (svg.firstChild) svg.removeChild(svg.firstChild);

    const edges = state.activeEdges || [];
    svg.dataset.expectedCount = String(edges.length);
    if (!edges.length) {
      svg.dataset.resolvedCount = '0';
      return;
    }

    const cardRef = el.calcCanvas.querySelector('.op-group') || el.wvarsDetails;
    const cRect = cardRef ? cardRef.getBoundingClientRect() : null;
    const xCardLeft = cRect ? (cRect.left - stRect.left) : 70;
    const xCardRight = cRect ? (cRect.right - stRect.left) : (stRect.width - 58);

    const resolved = [];
    const dstTotals = Object.create(null);
    const srcLaneSets = Object.create(null);
    let maxLeftLane = 0;
    let maxRightLane = 0;

    for (let i = 0; i < edges.length; i++) {
      const e = edges[i];
      const srcEl = stage.querySelector('[data-pin="' + e.from + '"]');
      const dstEl = stage.querySelector('[data-pin="' + e.to + '"]');
      if (!srcEl || !dstEl) continue;
      const sR = srcEl.getBoundingClientRect();
      const dR = dstEl.getBoundingClientRect();
      if (sR.height === 0 || dR.height === 0) continue;
      const side = e.side || 'left';
      const lane = e.lane || 0;
      if (side === 'left' && lane > maxLeftLane) maxLeftLane = lane;
      if (side === 'right' && lane > maxRightLane) maxRightLane = lane;
      const sKey = side + ':' + e.from;
      const dKey = side + ':' + e.to;
      dstTotals[dKey] = (dstTotals[dKey] || 0) + 1;
      if (!srcLaneSets[sKey]) srcLaneSets[sKey] = [];
      if (srcLaneSets[sKey].indexOf(lane) === -1) srcLaneSets[sKey].push(lane);
      resolved.push({ e, srcEl, dstEl, sR, dR, side, lane, sKey, dKey, tKey: sKey + ':' + lane });
    }
    svg.dataset.resolvedCount = String(resolved.length);

    /* Dynamic non-colliding track spacing for left and right gutters */
    const xMaxL = xCardLeft - 12.5;
    const xMinL = 6;
    const stepL = maxLeftLane > 0 ? Math.min(9.0, Math.max(4.5, (xMaxL - xMinL) / maxLeftLane)) : 0;

    const xMinR = xCardRight + 12.5;
    const xMaxR = stRect.width - 6;
    const stepR = maxRightLane > 0 ? Math.min(9.0, Math.max(4.5, (xMaxR - xMinR) / maxRightLane)) : 0;

    const dstSeen = Object.create(null);
    const trunkBounds = Object.create(null);
    for (let i = 0; i < resolved.length; i++) {
      const it = resolved[i];
      const lanesAtSrc = srcLaneSets[it.sKey];
      const sLaneIdx = lanesAtSrc.indexOf(it.lane);
      const y1Off = lanesAtSrc.length > 1 ? (sLaneIdx - (lanesAtSrc.length - 1) * 0.5) * 4.2 : 0;
      it.y1 = (it.sR.top + it.sR.bottom) * 0.5 - stRect.top + y1Off;

      const dCount = dstTotals[it.dKey];
      const dIdx = dstSeen[it.dKey] || 0;
      dstSeen[it.dKey] = dIdx + 1;
      let fanStep = 0;
      let ah = 3.4;
      let aw = 7.2;
      if (dCount === 2) { fanStep = 5.2; ah = 2.4; aw = 6.5; }
      else if (dCount === 3) { fanStep = 4.3; ah = 1.95; aw = 6.0; }
      else if (dCount >= 4) { fanStep = 3.6; ah = 1.7; aw = 5.6; }
      it.ah = ah;
      it.aw = aw;
      it.y2 = (it.dR.top + it.dR.bottom) * 0.5 - stRect.top + (dIdx - (dCount - 1) * 0.5) * fanStep;

      let tb = trunkBounds[it.tKey];
      if (!tb) {
        tb = { minY: Math.min(it.y1, it.y2), maxY: Math.max(it.y1, it.y2), count: 1 };
        trunkBounds[it.tKey] = tb;
      } else {
        if (it.y1 < tb.minY) tb.minY = it.y1;
        if (it.y2 < tb.minY) tb.minY = it.y2;
        if (it.y1 > tb.maxY) tb.maxY = it.y1;
        if (it.y2 > tb.maxY) tb.maxY = it.y2;
        tb.count++;
      }
    }

    const pinHasDirect = !!(state.hoveredPin && resolved.some((r) => r.e.from === state.hoveredPin || r.e.to === state.hoveredPin));

    for (let i = 0; i < resolved.length; i++) {
      const it = resolved[i];
      const { e, srcEl, dstEl, sR, dR, side, lane, y1, y2, ah, aw, tKey } = it;
      const tb = trunkBounds[tKey];
      const isHot = pinHasDirect
        ? (e.from === state.hoveredPin || e.to === state.hoveredPin)
        : !!(state.hoveredSig && e.sig === state.hoveredSig);

      const g = document.createElementNS(ns, 'g');
      g.setAttribute('class', 'wire-group' + (isHot ? ' is-hot' : ''));
      const srcLbl = (srcEl.querySelector('.op-label') || srcEl).textContent.trim();
      const dstLbl = (dstEl.querySelector('.op-label') || dstEl).textContent.trim();
      const title = document.createElementNS(ns, 'title');
      title.textContent = (e.sig || 'bus') + ': ' + srcLbl + ' → ' + dstLbl;
      g.appendChild(title);

      if (side === 'left') {
        const xPort = xCardLeft;
        const xBrk = xPort - 4.8;
        const xBus = Math.max(xMinL, xMaxL - lane * stepL);
        const xRowLeft = Math.max(xPort + 1, sR.left - stRect.left);
        const xDstRowLeft = Math.max(xPort + 1, dR.left - stRect.left);

        if (xRowLeft > xPort + 1) {
          const tickS = document.createElementNS(ns, 'line');
          tickS.setAttribute('x1', xPort);
          tickS.setAttribute('y1', y1);
          tickS.setAttribute('x2', xRowLeft);
          tickS.setAttribute('y2', y1);
          tickS.setAttribute('stroke', e.color);
          tickS.setAttribute('class', 'port-tick');
          g.appendChild(tickS);
        }
        if (xDstRowLeft > xPort + 1) {
          const tickD = document.createElementNS(ns, 'line');
          tickD.setAttribute('x1', xPort);
          tickD.setAttribute('y1', y2);
          tickD.setAttribute('x2', xDstRowLeft);
          tickD.setAttribute('y2', y2);
          tickD.setAttribute('stroke', e.color);
          tickD.setAttribute('class', 'port-tick');
          g.appendChild(tickD);
        }

        const brk = document.createElementNS(ns, 'path');
        brk.setAttribute('d', 'M ' + xPort + ' ' + (y1 - 3.4) + ' L ' + xBrk + ' ' + (y1 - 3.4) + ' L ' + xBrk + ' ' + (y1 + 3.4) + ' L ' + xPort + ' ' + (y1 + 3.4));
        brk.setAttribute('stroke', e.color);
        brk.setAttribute('class', 'port-bracket');
        g.appendChild(brk);

        const mainPath = document.createElementNS(ns, 'path');
        mainPath.setAttribute('d', 'M ' + xBrk + ' ' + y1 + ' L ' + xBus + ' ' + y1 + ' L ' + xBus + ' ' + y2 + ' L ' + (xPort - aw + 0.5) + ' ' + y2);
        mainPath.setAttribute('stroke', e.color);
        mainPath.setAttribute('class', 'wire-main' + (e.carry ? ' is-carry' : ''));
        g.appendChild(mainPath);

        const dot = document.createElementNS(ns, 'circle');
        dot.setAttribute('cx', xBrk);
        dot.setAttribute('cy', y1);
        dot.setAttribute('r', '2.0');
        dot.setAttribute('fill', e.color);
        g.appendChild(dot);

        /* T-junction solder dot when bus trunk branches at an intermediate tap */
        if (tb.count > 1 && y2 > tb.minY + 1.5 && y2 < tb.maxY - 1.5) {
          const jdot = document.createElementNS(ns, 'circle');
          jdot.setAttribute('cx', xBus);
          jdot.setAttribute('cy', y2);
          jdot.setAttribute('r', '1.85');
          jdot.setAttribute('fill', e.color);
          g.appendChild(jdot);
        }

        const arrow = document.createElementNS(ns, 'polygon');
        arrow.setAttribute('points', (xPort - aw) + ',' + (y2 - ah) + ' ' + (xPort - 0.4) + ',' + y2 + ' ' + (xPort - aw) + ',' + (y2 + ah));
        arrow.setAttribute('fill', e.color);
        g.appendChild(arrow);
      } else {
        const xPort = xCardRight;
        const xBrk = xPort + 4.8;
        const xBus = Math.min(xMaxR, xMinR + lane * stepR);
        const xRowRight = Math.min(xPort - 1, sR.right - stRect.left);
        const xDstRowRight = Math.min(xPort - 1, dR.right - stRect.left);

        if (xPort > xRowRight + 1) {
          const tickS = document.createElementNS(ns, 'line');
          tickS.setAttribute('x1', xRowRight);
          tickS.setAttribute('y1', y1);
          tickS.setAttribute('x2', xPort);
          tickS.setAttribute('y2', y1);
          tickS.setAttribute('stroke', e.color);
          tickS.setAttribute('class', 'port-tick');
          g.appendChild(tickS);
        }
        if (xPort > xDstRowRight + 1) {
          const tickD = document.createElementNS(ns, 'line');
          tickD.setAttribute('x1', xDstRowRight);
          tickD.setAttribute('y1', y2);
          tickD.setAttribute('x2', xPort);
          tickD.setAttribute('y2', y2);
          tickD.setAttribute('stroke', e.color);
          tickD.setAttribute('class', 'port-tick');
          g.appendChild(tickD);
        }

        const brk = document.createElementNS(ns, 'path');
        brk.setAttribute('d', 'M ' + xPort + ' ' + (y1 - 3.4) + ' L ' + xBrk + ' ' + (y1 - 3.4) + ' L ' + xBrk + ' ' + (y1 + 3.4) + ' L ' + xPort + ' ' + (y1 + 3.4));
        brk.setAttribute('stroke', e.color);
        brk.setAttribute('class', 'port-bracket');
        g.appendChild(brk);

        const mainPath = document.createElementNS(ns, 'path');
        mainPath.setAttribute('d', 'M ' + xBrk + ' ' + y1 + ' L ' + xBus + ' ' + y1 + ' L ' + xBus + ' ' + y2 + ' L ' + (xPort + aw - 0.5) + ' ' + y2);
        mainPath.setAttribute('stroke', e.color);
        mainPath.setAttribute('class', 'wire-main is-carry');
        g.appendChild(mainPath);

        const dot = document.createElementNS(ns, 'circle');
        dot.setAttribute('cx', xBrk);
        dot.setAttribute('cy', y1);
        dot.setAttribute('r', '2.0');
        dot.setAttribute('fill', e.color);
        g.appendChild(dot);

        const arrow = document.createElementNS(ns, 'polygon');
        arrow.setAttribute('points', (xPort + aw) + ',' + (y2 - ah) + ' ' + (xPort + 0.4) + ',' + y2 + ' ' + (xPort + aw) + ',' + (y2 + ah));
        arrow.setAttribute('fill', e.color);
        g.appendChild(arrow);
      }

      svg.appendChild(g);
    }
  }

  /* ===================================================================== *
   * 5. Trace Computation                                                  *
   * ===================================================================== */
  function recomputeTrace() {
    const meta = C.MEMBERS[state.memberId];
    const opts = {
      coordMode: state.coordMode,
      numSteps: state.numSteps,
      preMix: state.vecPreMix
    };
    if (state.coordMode === 'seed64') {
      opts.seed64 = C.parseUint64(state.seed64Text, 'hex');
    } else if (meta.coordBits === 64) {
      opts.key = C.parseUint64(state.keyText, state.inputMode);
      opts.addr = C.parseUint64(state.addrText, state.inputMode);
    } else {
      opts.key = C.parseUint32(state.keyText, state.inputMode);
      opts.addr = C.parseUint32(state.addrText, state.inputMode);
    }
    state.trace = C.buildTrace(state.memberId, opts);
    if (state.currentStep > state.numSteps) state.currentStep = state.numSteps;
    if (state.diffStep > state.numSteps) state.diffStep = state.numSteps;
  }

  /* ===================================================================== *
   * 6. Member-Specific Workbench Builders (Step 0 I_2D & Step >= 1 Core)  *
   * ===================================================================== */
  function buildWorkbenchContent() {
    const tr = state.trace;
    const id = tr.memberId;
    const step = state.currentStep;
    const wvars = [];
    const blocks = [];
    const edges = [];

    const seedChip = (step === 0 && tr.coords.mode === 'seed64')
      ? [{
          wide: true,
          rawHtml: '<code class="c-key">seed64</code> = 0x' + C.hex64(tr.coords.seed64) + ' <span class="muted">→ ' + esc(tr.meta.seed64Note) + '</span>'
        }]
      : [];

    if (id === 'ra64') {
      if (step === 0) {
        const st0 = tr.seedTrace;
        const inj = st0.inj;
        wvars.push(wvarsLayout(
          'Fixed Constants',
          seedChip.concat([
            { name: 'WEYL', val: '0x9e3779b97f4a7c15', note: '⌊2⁶⁴/φ⌋' },
            { name: 'C1', val: '0xbf58476d1ce4e5b9', note: 'SplitMix64' },
            { name: 'C2', val: '0x94d049bb133111eb', note: 'SplitMix64' },
            { name: 'C3', val: '0xd6e8feb86659fd93', note: 'MoreMur mix' },
            { name: 'H0', val: '0x6a09e667f3bcc909', note: 'frac √2' },
            { name: 'H1', val: '0xbb67ae8584caa73b', note: 'frac √3' }
          ]),
          'Input Variables (2D Coordinates)',
          [
            opLine({ pin: 'in_key', sig: 'key', label: '<span class="c-key">key64</span> <span class="muted">(input)</span>', bits: fmtBits64(inj.key), suffix: optHex64(inj.key) }),
            opLine({ pin: 'in_addr', sig: 'addr', label: '<span class="c-addr">addr64</span> <span class="muted">(input)</span>', bits: fmtBits64(inj.addr), suffix: optHex64(inj.addr) })
          ]
        ));
        blocks.push(pathDivider('path-seed', 'STEP 0 · I_2D(key64, addr64) — Bijective 128-bit Coordinate Injector', 'family/ra64/ra64.h'));
        blocks.push(opGroup('1. Key & Address Entry + First 64-bit Mix', 'u0 ← key64 · v0 ← addr64', [
          opLine({ pin: 'u0', sig: 'key', label: '<span class="c-key">u0 = key64 + WEYL</span>', bits: fmtBits64(inj.u0), suffix: optHex64(inj.u0) }),
          opLine({ pin: 'v0', sig: 'addr', label: '<span class="c-addr">v0 = addr64 + C1</span>', bits: fmtBits64(inj.v0), suffix: optHex64(inj.v0) }),
          opLine({ pin: 'u1', sig: 'u1', label: '<span class="c-m">u1 = (u0^(u0&gt;&gt;30))*C1</span>', bits: fmtBits64(inj.u1), suffix: optHex64(inj.u1), outKind: 'out-m' }),
          opLine({ pin: 'v1', sig: 'addr', label: '<span class="c-addr">v1 = v0 + rotl64(u1,27)</span>', bits: fmtBits64(inj.v1), suffix: optHex64(inj.v1) }),
          opLine({ pin: 'v2', sig: 'v2', label: '<span class="c-s">v2 = (v1^(v1&gt;&gt;27))*C2</span>', bits: fmtBits64(inj.v2), suffix: optHex64(inj.v2), outKind: 'out-s' })
        ]));
        blocks.push(opGroup('2. Cross-Coupled Bijection → (u, v)', 'bijection', [
          opLine({ pin: 'u2', sig: 'u1', label: 'u2 = u1 ^ rotl64(v2,31)', bits: fmtBits64(inj.u2), suffix: optHex64(inj.u2) }),
          opLine({ pin: 'u3', sig: 'u', label: 'u3 = (u2^(u2&gt;&gt;30))*C3', bits: fmtBits64(inj.u3), suffix: optHex64(inj.u3) }),
          opLine({ pin: 'u_out', sig: 'u', label: '<span class="c-wl">u = u3 ^ (u3&gt;&gt;31)</span>', bits: fmtBits64(inj.u), suffix: optHex64(inj.u), outKind: 'out-wl' }),
          opLine({ pin: 'v_out', sig: 'v', label: '<span class="c-m">v = (v2^&gt;&gt;31)+rotl(u,23)</span>', bits: fmtBits64(inj.v), suffix: optHex64(inj.v), outKind: 'out-m' })
        ]));
        blocks.push(opGroup('3. Initial State S₀ = {w, a, b, c} → Step 1', '32 B → Step 1', [
          opLine({ pin: 'init_w', sig: 'u', label: '<span class="c-wl">w = u (Weyl ctr)</span>', bits: fmtBits64(st0.initState.w), suffix: optHex64(st0.initState.w), outKind: 'out-wl' }),
          opLine({ pin: 'init_a', sig: 'v', label: '<span class="c-m">a = v</span>', bits: fmtBits64(st0.initState.a), suffix: optHex64(st0.initState.a), outKind: 'out-m' }),
          opLine({ pin: 'init_b', sig: 'b', label: '<span class="c-s">b = u ^ (rotl(v,21)+H0)</span>', bits: fmtBits64(st0.initState.b), suffix: optHex64(st0.initState.b), outKind: 'out-s' }),
          opLine({ pin: 'init_c', sig: 'c', label: '<span class="c-cons">c = rotl(u,37) ^ (v+H1)</span>', bits: fmtBits64(st0.initState.c), suffix: optHex64(st0.initState.c), outKind: 'out-cons' })
        ]));
        edges.push(
          { from: 'in_key', to: 'u0', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'u0', to: 'u1', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'in_addr', to: 'v0', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'v0', to: 'v1', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'u1', to: 'v1', color: '#60a5fa', lane: 2, sig: 'u1' },
          { from: 'u1', to: 'u2', color: '#60a5fa', lane: 2, sig: 'u1' },
          { from: 'v2', to: 'u2', color: '#fb923c', lane: 3, sig: 'v2' },
          { from: 'v2', to: 'v_out', color: '#fb923c', lane: 3, sig: 'v2' },
          { from: 'u_out', to: 'v_out', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_w', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_b', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_c', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'v_out', to: 'init_a', color: '#4ade80', lane: 5, sig: 'v' },
          { from: 'v_out', to: 'init_b', color: '#4ade80', lane: 5, sig: 'v' },
          { from: 'v_out', to: 'init_c', color: '#4ade80', lane: 5, sig: 'v' }
        );
      } else {
        const s = tr.steps[step - 1];
        const si = s.stateIn;
        wvars.push(wvarsLayout(
          'Fixed Step Constant',
          [{ name: 'WEYL_STEP', val: '0x9e3779b97f4a7c15', note: 'odd golden-ratio increment, period 2⁶⁴', wide: true }],
          'Carry-In State Variables (from Step ' + (step - 1) + ')',
          [
            opLine({ pin: 'in_w', sig: 'w', label: '<span class="c-wl">w (Weyl 64b)</span>', bits: fmtBits64(si.w), suffix: optHex64(si.w) }),
            opLine({ pin: 'in_a', sig: 'a', label: '<span class="c-m">a</span>', bits: fmtBits64(si.a), suffix: optHex64(si.a) }),
            opLine({ pin: 'in_b', sig: 'b', label: '<span class="c-s">b</span>', bits: fmtBits64(si.b), suffix: optHex64(si.b) }),
            opLine({ pin: 'in_c', sig: 'c', label: '<span class="c-cons">c</span>', bits: fmtBits64(si.c), suffix: optHex64(si.c) })
          ]
        ));
        blocks.push(pathDivider('path-a', 'PATH A · Output Projection O(S) [One-Way → Stream]', 'Not carried · 1×u64'));
        blocks.push(opGroup('Output Mix: rotl64(a ^ c, 29) + b', 'out[' + (step - 1) + ']', [
          opLine({ pin: 'o_ac', sig: 'a', opGlyph: '^', label: '<span class="c-m">a ^ c</span>', bits: fmtBits64(s.ac), suffix: optHex64(s.ac) }),
          opLine({ pin: 'o_rot', sig: 'out', opGlyph: '↻', label: 'rotl64(a ^ c, 29)', bits: fmtBits64(s.rot29, { type: 'rotl', amt: 29 }), suffix: optHex64(s.rot29) }),
          opLine({ pin: 'o_b', sig: 'b', opGlyph: '+', label: '<span class="c-s">+ b</span>', bits: fmtBits64(si.b), suffix: optHex64(si.b), underlined: true }),
          opLine({ pin: 'o_emit', sig: 'out', opGlyph: '=', label: '<span class="out-pill">OUT u64</span><span class="emit-tag">→ Stream</span>', bits: fmtBits64(s.out), suffix: optHex64(s.out), outKind: 'out-emit' })
        ]));
        blocks.push(pathDivider('path-b', 'PATH B · State Transition T(S) [Carried → Step +1]', '0-MUL ARX + Weyl'));
        blocks.push(opGroup('Weyl Counter & Chaotic State Update', '4×u64 next', [
          opLine({ pin: 'n_w', sig: 'w', opGlyph: '+', label: '<span class="c-wl">w\' = w + WEYL_STEP</span>', bits: fmtBits64(s.wNext), suffix: optHex64(s.wNext), outKind: 'out-wl' }),
          opLine({ pin: 'n_a', sig: 'a', opGlyph: '+', label: '<span class="c-m">a\' = b + w</span>', bits: fmtBits64(s.aNext), suffix: optHex64(s.aNext), outKind: 'out-m' }),
          opLine({ pin: 'n_b', sig: 'b', opGlyph: '+', label: '<span class="c-s">b\' = c + b</span>', bits: fmtBits64(s.bNext), suffix: optHex64(s.bNext), outKind: 'out-s' }),
          opLine({ pin: 'n_arot', sig: 'c', opGlyph: '↻', label: 'rotl64(a, 17)', bits: fmtBits64(s.aRot17, { type: 'rotl', amt: 17 }), suffix: optHex64(s.aRot17), underlined: true }),
          opLine({ pin: 'n_c', sig: 'c', opGlyph: '+', label: '<span class="c-cons">c\' = c + rotl64(a, 17)</span>', bits: fmtBits64(s.cNext), suffix: optHex64(s.cNext), outKind: 'out-cons' })
        ]));
        edges.push(
          { from: 'in_w', to: 'n_w', color: '#facc15', lane: 0, sig: 'w' },
          { from: 'in_w', to: 'n_a', color: '#facc15', lane: 0, sig: 'w' },
          { from: 'in_a', to: 'o_ac', color: '#60a5fa', lane: 1, sig: 'a' },
          { from: 'in_a', to: 'n_arot', color: '#60a5fa', lane: 1, sig: 'a' },
          { from: 'in_b', to: 'o_b', color: '#fb923c', lane: 2, sig: 'b' },
          { from: 'in_b', to: 'n_a', color: '#fb923c', lane: 2, sig: 'b' },
          { from: 'in_b', to: 'n_b', color: '#fb923c', lane: 2, sig: 'b' },
          { from: 'in_c', to: 'o_ac', color: '#f472b6', lane: 3, sig: 'c' },
          { from: 'in_c', to: 'n_b', color: '#f472b6', lane: 3, sig: 'c' },
          { from: 'in_c', to: 'n_c', color: '#f472b6', lane: 3, sig: 'c' },
          { from: 'n_w', to: 'in_w', color: '#facc15', lane: 0, side: 'right', carry: true, sig: 'w' },
          { from: 'n_a', to: 'in_a', color: '#60a5fa', lane: 1, side: 'right', carry: true, sig: 'a' },
          { from: 'n_b', to: 'in_b', color: '#fb923c', lane: 2, side: 'right', carry: true, sig: 'b' },
          { from: 'n_c', to: 'in_c', color: '#f472b6', lane: 3, side: 'right', carry: true, sig: 'c' }
        );
      }
    } else if (id === 'ra32') {
      if (step === 0) {
        const st0 = tr.seedTrace;
        const inj = st0.inj;
        wvars.push(wvarsLayout(
          'Fixed Constants',
          seedChip.concat([
            { name: 'W0', val: '0x9e3779b9', note: '⌊2³²/φ⌋' },
            { name: 'C1', val: '0x85ebca6b', note: 'Murmur3' },
            { name: 'C2', val: '0xc2b2ae35', note: 'Murmur3' },
            { name: 'C3', val: '0x27d4eb2f', note: 'xxHash32' },
            { name: 'C4', val: '0x165667b1', note: 'xxHash32' },
            { name: 'H0', val: '0x6a09e667', note: '√2' },
            { name: 'H1', val: '0xbb67ae85', note: '√3' },
            { name: 'H2', val: '0x3c6ef372', note: '√5' }
          ]),
          'Input Variables (2D Coordinates)',
          [
            opLine({ pin: 'in_key', sig: 'key', label: '<span class="c-key">key32</span> <span class="muted">(input)</span>', bits: fmtBits32(inj.key), suffix: optHex32(inj.key) }),
            opLine({ pin: 'in_addr', sig: 'addr', label: '<span class="c-addr">addr32</span> <span class="muted">(input)</span>', bits: fmtBits32(inj.addr), suffix: optHex32(inj.addr) })
          ]
        ));
        blocks.push(pathDivider('path-seed', 'STEP 0 · I_2D(key32, addr32) — Bijective 64-bit Coordinate Injector', 'family/ra32/ra32.h'));
        blocks.push(opGroup('1. Key & Address Entry + 2-Stage Bijective Mix → (u, v)', 'u0 ← key32 · v0 ← addr32', [
          opLine({ pin: 'u0', sig: 'key', label: '<span class="c-key">u0 = key32 + W0</span>', bits: fmtBits32(inj.u0), suffix: optHex32(inj.u0) }),
          opLine({ pin: 'v0', sig: 'addr', label: '<span class="c-addr">v0 = addr32 + C1</span>', bits: fmtBits32(inj.v0), suffix: optHex32(inj.v0) }),
          opLine({ pin: 'u1', sig: 'key', label: 'u1 = (u0^(u0&gt;&gt;16))*C1', bits: fmtBits32(inj.u1), suffix: optHex32(inj.u1) }),
          opLine({ pin: 'v1', sig: 'addr', label: 'v1 = (v0^(v0&gt;&gt;15))*C2', bits: fmtBits32(inj.v1), suffix: optHex32(inj.v1) }),
          opLine({ pin: 'u2', sig: 'u2', label: 'u2 = u1 + v1', bits: fmtBits32(inj.u2), suffix: optHex32(inj.u2) }),
          opLine({ pin: 'v2', sig: 'v2', label: 'v2 = v1 ^ rotl(u2,13)', bits: fmtBits32(inj.v2), suffix: optHex32(inj.v2), underlined: true }),
          opLine({ pin: 'u4', sig: 'u2', label: 'u4 = ((u2^&gt;&gt;16)*C3)^&gt;&gt;16', bits: fmtBits32(inj.u4), suffix: optHex32(inj.u4) }),
          opLine({ pin: 'v4', sig: 'v2', label: 'v4 = ((v2^&gt;&gt;13)*C4)^&gt;&gt;15', bits: fmtBits32(inj.v4), suffix: optHex32(inj.v4) }),
          opLine({ pin: 'u_out', sig: 'u', label: '<span class="c-wl">u = u4 + v4</span>', bits: fmtBits32(inj.u), suffix: optHex32(inj.u), outKind: 'out-wl' }),
          opLine({ pin: 'v_out', sig: 'v', label: '<span class="c-m">v = v4 ^ rotl(u,11)</span>', bits: fmtBits32(inj.v), suffix: optHex32(inj.v), outKind: 'out-m' })
        ]));
        blocks.push(opGroup('2. Initial State S₀ = {w0, w1, a, b, c, d} → Step 1', 'w64 = (w1<<32)|w0', [
          opLine({ pin: 'init_w0', sig: 'u', label: '<span class="c-wl">w0 = u (lo32 w64)</span>', bits: fmtBits32(inj.u), suffix: optHex32(inj.u), outKind: 'out-wl' }),
          opLine({ pin: 'init_w1', sig: 'v', label: '<span class="c-wl">w1 = v (hi32 w64)</span>', bits: fmtBits32(inj.v), suffix: optHex32(inj.v), outKind: 'out-wl' }),
          opLine({ pin: 'init_a', sig: 'a', label: '<span class="c-m">a = u + rotl(v,7)</span>', bits: fmtBits32(st0.initState.a), suffix: optHex32(st0.initState.a), outKind: 'out-m' }),
          opLine({ pin: 'init_b', sig: 'b', label: '<span class="c-s">b = v^(rotl(u,13)+H0)</span>', bits: fmtBits32(st0.initState.b), suffix: optHex32(st0.initState.b), outKind: 'out-s' }),
          opLine({ pin: 'init_c', sig: 'c', label: '<span class="c-cons">c = rotl(u,19)^(v+H1)</span>', bits: fmtBits32(st0.initState.c), suffix: optHex32(st0.initState.c), outKind: 'out-cons' }),
          opLine({ pin: 'init_d', sig: 'd', label: '<span class="c-addr">d = (u ^ v) + H2</span>', bits: fmtBits32(st0.initState.d), suffix: optHex32(st0.initState.d), outKind: 'out-mid' })
        ]));
        edges.push(
          { from: 'in_key', to: 'u0', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'u0', to: 'u1', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'in_addr', to: 'v0', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'v0', to: 'v1', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'u2', to: 'u4', color: '#a78bfa', lane: 2, sig: 'u2' },
          { from: 'v2', to: 'v4', color: '#fb923c', lane: 3, sig: 'v2' },
          { from: 'u_out', to: 'v_out', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_w0', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_a', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_b', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_c', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'u_out', to: 'init_d', color: '#facc15', lane: 4, sig: 'u' },
          { from: 'v_out', to: 'init_w1', color: '#60a5fa', lane: 5, sig: 'v' },
          { from: 'v_out', to: 'init_a', color: '#60a5fa', lane: 5, sig: 'v' },
          { from: 'v_out', to: 'init_b', color: '#60a5fa', lane: 5, sig: 'v' },
          { from: 'v_out', to: 'init_c', color: '#60a5fa', lane: 5, sig: 'v' },
          { from: 'v_out', to: 'init_d', color: '#60a5fa', lane: 5, sig: 'v' }
        );
      } else {
        const s = tr.steps[step - 1];
        const si = s.stateIn;
        wvars.push(wvarsLayout(
          'Fixed Step Constant',
          [{ name: 'S64', val: '0x7f4a7c159e3779b9', note: '64-bit odd Weyl increment, period 2⁶⁴', wide: true }],
          'Carry-In State Variables (from Step ' + (step - 1) + ')',
          [
            opLine({ pin: 'in_w0', sig: 'w0', label: '<span class="c-wl">w0 (Weyl lo)</span>', bits: fmtBits32(si.w0), suffix: optHex32(si.w0) }),
            opLine({ pin: 'in_w1', sig: 'w1', label: '<span class="c-wl">w1 (Weyl hi)</span>', bits: fmtBits32(si.w1), suffix: optHex32(si.w1) }),
            opLine({ pin: 'in_a', sig: 'a', label: '<span class="c-m">a</span>', bits: fmtBits32(si.a), suffix: optHex32(si.a) }),
            opLine({ pin: 'in_b', sig: 'b', label: '<span class="c-s">b</span>', bits: fmtBits32(si.b), suffix: optHex32(si.b) }),
            opLine({ pin: 'in_c', sig: 'c', label: '<span class="c-cons">c</span>', bits: fmtBits32(si.c), suffix: optHex32(si.c) }),
            opLine({ pin: 'in_d', sig: 'd', label: '<span class="c-addr">d</span>', bits: fmtBits32(si.d), suffix: optHex32(si.d) })
          ]
        ));
        blocks.push(pathDivider('path-a', 'PATH A · Output Projection O(S) [One-Way → Stream]', 'Not carried · 1×u32'));
        blocks.push(opGroup('Scrambler: q = rotl(rotl(a^c,13)+b, 17)+d; out = q^(q>>15)', 'out[' + (step - 1) + ']', [
          opLine({ pin: 'o_ac', sig: 'a', opGlyph: '^', label: 'a ^ c', bits: fmtBits32(s.ac), suffix: optHex32(s.ac) }),
          opLine({ pin: 'o_r13', sig: 'a', opGlyph: '↻', label: 'rotl32(a ^ c, 13)', bits: fmtBits32(s.acRot13, { type: 'rotl', amt: 13 }), suffix: optHex32(s.acRot13) }),
          opLine({ pin: 'o_u', sig: 'b', opGlyph: '+', label: 'u = rotl + b', bits: fmtBits32(s.uScr), suffix: optHex32(s.uScr), outKind: 'out-mid' }),
          opLine({ pin: 'o_q', sig: 'd', opGlyph: '+', label: 'q = rotl(u, 17) + d', bits: fmtBits32(s.q), suffix: optHex32(s.q) }),
          opLine({ pin: 'o_sh', sig: 'out', opGlyph: '»', label: 'q &gt;&gt;&gt; 15', bits: fmtBits32(s.qShr15, { type: 'shr', amt: 15 }), suffix: optHex32(s.qShr15), underlined: true }),
          opLine({ pin: 'o_emit', sig: 'out', opGlyph: '^', label: '<span class="out-pill">OUT u32</span><span class="emit-tag">→ Stream</span>', bits: fmtBits32(s.out), suffix: optHex32(s.out), outKind: 'out-emit' })
        ]));
        blocks.push(pathDivider('path-b', 'PATH B · 64b Weyl & ARX Transition T(S) [Carried → Step +1]', '0-MUL · 24 B'));
        blocks.push(opGroup('Next State Registers {w0\', w1\', a\', b\', c\', d\'}', '24 B carry-out', [
          opLine({ pin: 'n_w0', sig: 'w0', opGlyph: '+', label: '<span class="c-wl">w0\' = lo(w64 + S64)</span>', bits: fmtBits32(s.w0Next), suffix: optHex32(s.w0Next), outKind: 'out-wl' }),
          opLine({ pin: 'n_w1', sig: 'w1', opGlyph: '+', label: '<span class="c-wl">w1\' = hi(w64 + S64)</span>', bits: fmtBits32(s.w1Next), suffix: optHex32(s.w1Next), outKind: 'out-wl' }),
          opLine({ pin: 'n_a', sig: 'a', opGlyph: '+', label: '<span class="c-m">a\' = b + w0</span>', bits: fmtBits32(s.aNext), suffix: optHex32(s.aNext), outKind: 'out-m' }),
          opLine({ pin: 'n_b', sig: 'b', opGlyph: '+', label: '<span class="c-s">b\' = c + rotl(w1,13)</span>', bits: fmtBits32(s.bNext), suffix: optHex32(s.bNext), outKind: 'out-s' }),
          opLine({ pin: 'n_c', sig: 'c', opGlyph: '+', label: '<span class="c-cons">c\' = d + b</span>', bits: fmtBits32(s.cNext), suffix: optHex32(s.cNext), outKind: 'out-cons' }),
          opLine({ pin: 'n_d', sig: 'd', opGlyph: '+', label: '<span class="c-addr">d\' = d + rotl(a,7)</span>', bits: fmtBits32(s.dNext), suffix: optHex32(s.dNext), outKind: 'out-mid' })
        ]));
        edges.push(
          { from: 'in_w0', to: 'n_w0', color: '#facc15', lane: 0, sig: 'w0' },
          { from: 'in_w0', to: 'n_a', color: '#facc15', lane: 0, sig: 'w0' },
          { from: 'in_w1', to: 'n_w1', color: '#eab308', lane: 1, sig: 'w1' },
          { from: 'in_w1', to: 'n_b', color: '#eab308', lane: 1, sig: 'w1' },
          { from: 'in_a', to: 'o_ac', color: '#60a5fa', lane: 2, sig: 'a' },
          { from: 'in_a', to: 'n_d', color: '#60a5fa', lane: 2, sig: 'a' },
          { from: 'in_b', to: 'o_u', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_b', to: 'n_a', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_b', to: 'n_c', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_c', to: 'o_ac', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_c', to: 'n_b', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_d', to: 'o_q', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'in_d', to: 'n_c', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'in_d', to: 'n_d', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'n_w0', to: 'in_w0', color: '#facc15', lane: 0, side: 'right', carry: true, sig: 'w0' },
          { from: 'n_w1', to: 'in_w1', color: '#eab308', lane: 1, side: 'right', carry: true, sig: 'w1' },
          { from: 'n_a', to: 'in_a', color: '#60a5fa', lane: 2, side: 'right', carry: true, sig: 'a' },
          { from: 'n_b', to: 'in_b', color: '#fb923c', lane: 3, side: 'right', carry: true, sig: 'b' },
          { from: 'n_c', to: 'in_c', color: '#f472b6', lane: 4, side: 'right', carry: true, sig: 'c' },
          { from: 'n_d', to: 'in_d', color: '#38bdf8', lane: 5, side: 'right', carry: true, sig: 'd' }
        );
      }
    } else if (id === 'ra4x32') {
      if (step === 0) {
        const st0 = tr.seedTrace;
        const inj = st0.inj;
        wvars.push(wvarsLayout(
          'Fixed Constants',
          seedChip.concat([
            { name: 'W0', val: '0x9e3779b9', note: '⌊2³²/φ⌋' },
            { name: 'C0', val: '0x85ebca6b', note: 'Murmur3' },
            { name: 'C1', val: '0xc2b2ae35', note: 'Murmur3' },
            { name: 'H0', val: '0x6a09e667', note: '√2' },
            { name: 'H1', val: '0xbb67ae85', note: '√3' },
            { name: 'RC[1..5]', val: 'C1, 0x27d4eb2f, 0x5c85d78c, 0xa23f2144, H0', wide: true }
          ]),
          'Input Variables (2D Coordinates)',
          [
            opLine({ pin: 'in_key', sig: 'key', label: '<span class="c-key">key32</span> <span class="muted">(input)</span>', bits: fmtBits32(inj.key), suffix: optHex32(inj.key) }),
            opLine({ pin: 'in_addr', sig: 'addr', label: '<span class="c-addr">addr32</span> <span class="muted">(input)</span>', bits: fmtBits32(inj.addr), suffix: optHex32(inj.addr) })
          ]
        ));
        blocks.push(pathDivider('path-seed', 'STEP 0 · I_2D(key32, addr32) — 5-Round 0-MUL chi / shl_add Injector', '100% 0-MUL & 0-u64'));
        const roundRows = [
          opLine({ pin: 'r0_u', sig: 'key', label: '<span class="c-key">u0 = key32 + W0</span>', bits: fmtBits32(inj.u0), suffix: optHex32(inj.u0) }),
          opLine({ pin: 'r0_v', sig: 'addr', label: '<span class="c-addr">v0 = addr32 + C0</span>', bits: fmtBits32(inj.v0), suffix: optHex32(inj.v0), underlined: true })
        ];
        for (let r = 0; r < inj.rounds.length; r++) {
          const rd = inj.rounds[r];
          roundRows.push(opLine({
            pin: 'rnd_' + rd.round,
            sig: rd.target,
            opGlyph: 'R' + rd.round,
            label: '<span class="' + (rd.target === 'u' ? 'c-wl' : 'c-m') + '">' + rd.target + ' = mix(' + rd.srcName + ', 0x' + C.hex32(rd.rc) + ')</span>',
            bits: fmtBits32(rd.out),
            suffix: optHex32(rd.out),
            outKind: rd.round >= 4 ? (rd.target === 'u' ? 'out-wl' : 'out-m') : null
          }));
        }
        blocks.push(opGroup('1. Key & Address Offset + 5-Round chi / shl_add Mixer', 'Z3 UNSAT', roundRows));
        blocks.push(opGroup('2. Initial State S₀ = {w0, w1, a, b, c, d} → Step 1', '6 × u32 → Step 1', [
          opLine({ pin: 'init_w0', sig: 'u', label: '<span class="c-wl">w0 = u (Weyl lo32)</span>', bits: fmtBits32(st0.initState.w0), suffix: optHex32(st0.initState.w0), outKind: 'out-wl' }),
          opLine({ pin: 'init_w1', sig: 'v', label: '<span class="c-wl">w1 = v (Weyl hi32)</span>', bits: fmtBits32(st0.initState.w1), suffix: optHex32(st0.initState.w1), outKind: 'out-wl' }),
          opLine({ pin: 'init_a', sig: 'a', label: '<span class="c-m">a=shl_add(u^v&gt;&gt;15,v,7)+C0</span>', bits: fmtBits32(st0.initState.a), suffix: optHex32(st0.initState.a), outKind: 'out-m' }),
          opLine({ pin: 'init_b', sig: 'b', label: '<span class="c-s">b=shl_add(v^u&gt;&gt;17,u,9)+C1</span>', bits: fmtBits32(st0.initState.b), suffix: optHex32(st0.initState.b), outKind: 'out-s' }),
          opLine({ pin: 'init_c', sig: 'c', label: '<span class="c-cons">c=chi(shl_add(a,b)..,H0)</span>', bits: fmtBits32(st0.initState.c), suffix: optHex32(st0.initState.c), outKind: 'out-cons' }),
          opLine({ pin: 'init_d', sig: 'd', label: '<span class="c-addr">d=chi(shl_add(b,a)..,H1)</span>', bits: fmtBits32(st0.initState.d), suffix: optHex32(st0.initState.d), outKind: 'out-mid' })
        ]));
        edges.push(
          { from: 'in_key', to: 'r0_u', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'r0_u', to: 'rnd_1', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'in_addr', to: 'r0_v', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'r0_v', to: 'rnd_1', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'r0_v', to: 'rnd_2', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'rnd_5', to: 'init_w0', color: '#facc15', lane: 2, sig: 'u' },
          { from: 'rnd_5', to: 'init_a', color: '#facc15', lane: 2, sig: 'u' },
          { from: 'rnd_5', to: 'init_b', color: '#facc15', lane: 2, sig: 'u' },
          { from: 'rnd_5', to: 'init_c', color: '#facc15', lane: 2, sig: 'u' },
          { from: 'rnd_5', to: 'init_d', color: '#facc15', lane: 2, sig: 'u' },
          { from: 'rnd_4', to: 'init_w1', color: '#60a5fa', lane: 3, sig: 'v' },
          { from: 'rnd_4', to: 'init_a', color: '#60a5fa', lane: 3, sig: 'v' },
          { from: 'rnd_4', to: 'init_b', color: '#60a5fa', lane: 3, sig: 'v' },
          { from: 'rnd_4', to: 'init_c', color: '#60a5fa', lane: 3, sig: 'v' },
          { from: 'rnd_4', to: 'init_d', color: '#60a5fa', lane: 3, sig: 'v' },
          { from: 'init_a', to: 'init_c', color: '#c084fc', lane: 4, sig: 'a' },
          { from: 'init_a', to: 'init_d', color: '#c084fc', lane: 4, sig: 'a' },
          { from: 'init_b', to: 'init_c', color: '#fb923c', lane: 5, sig: 'b' },
          { from: 'init_b', to: 'init_d', color: '#fb923c', lane: 5, sig: 'b' }
        );
      } else {
        const s = tr.steps[step - 1];
        const si = s.stateIn;
        wvars.push(wvarsLayout(
          'Fixed Step Constants',
          [
            { name: 'S0', val: '0x9e3779b9', note: 'Weyl lo step' },
            { name: 'S1', val: '0x7f4a7c15', note: 'Weyl hi step' }
          ],
          'Carry-In State Variables (from Step ' + (step - 1) + ')',
          [
            opLine({ pin: 'in_w0', sig: 'w0', label: '<span class="c-wl">w0</span>', bits: fmtBits32(si.w0), suffix: optHex32(si.w0) }),
            opLine({ pin: 'in_w1', sig: 'w1', label: '<span class="c-wl">w1</span>', bits: fmtBits32(si.w1), suffix: optHex32(si.w1) }),
            opLine({ pin: 'in_a', sig: 'a', label: '<span class="c-m">a</span>', bits: fmtBits32(si.a), suffix: optHex32(si.a) }),
            opLine({ pin: 'in_b', sig: 'b', label: '<span class="c-s">b</span>', bits: fmtBits32(si.b), suffix: optHex32(si.b) }),
            opLine({ pin: 'in_c', sig: 'c', label: '<span class="c-cons">c</span>', bits: fmtBits32(si.c), suffix: optHex32(si.c) }),
            opLine({ pin: 'in_d', sig: 'd', label: '<span class="c-addr">d</span>', bits: fmtBits32(si.d), suffix: optHex32(si.d) })
          ]
        ));
        blocks.push(pathDivider('path-a', 'PATH A · 4-Lane Output Projection O(S) [One-Way → Stream]', 'uint4 · Not carried'));
        blocks.push(opGroup('1. Cross-Lane ARX Butterfly ({a,b,c,d} → x0..x3 → u0..u3)', '0-MUL', [
          opLine({ pin: 'x0', sig: 'a', label: 'x0 = a + rotl(c,13)', bits: fmtBits32(s.x0), suffix: optHex32(s.x0) }),
          opLine({ pin: 'x2', sig: 'c', label: 'x2 = c ^ rotl(x0,7)', bits: fmtBits32(s.x2), suffix: optHex32(s.x2) }),
          opLine({ pin: 'x1', sig: 'b', label: 'x1 = b + rotl(d,17)', bits: fmtBits32(s.x1), suffix: optHex32(s.x1) }),
          opLine({ pin: 'x3', sig: 'd', label: 'x3 = d ^ rotl(x1,11)', bits: fmtBits32(s.x3), suffix: optHex32(s.x3), underlined: true }),
          opLine({ pin: 'u0', sig: 'u0', label: 'u0 = x0 + x1', bits: fmtBits32(s.u0), suffix: optHex32(s.u0) }),
          opLine({ pin: 'u2', sig: 'u2', label: 'u2 = x2 + x3', bits: fmtBits32(s.u2), suffix: optHex32(s.u2) }),
          opLine({ pin: 'u1', sig: 'u1', label: 'u1 = x1 ^ rotl(u0,9)', bits: fmtBits32(s.u1), suffix: optHex32(s.u1) }),
          opLine({ pin: 'u3', sig: 'u3', label: 'u3 = x3 ^ rotl(u2,15)', bits: fmtBits32(s.u3), suffix: optHex32(s.u3) })
        ]));
        blocks.push(opGroup('2. Weyl + Butterfly Mix (v_i ^ v_i>>15)', '<span class="emit-tag">4×u32 → Stream</span>', [
          opLine({ pin: 'out0', sig: 'out', opGlyph: '0', label: '<span class="out-pill">OUT[0]</span> v0=u0+u3+w0', bits: fmtBits32(s.out0), suffix: optHex32(s.out0), outKind: 'out-emit' }),
          opLine({ pin: 'out1', sig: 'out', opGlyph: '1', label: '<span class="out-pill">OUT[1]</span> v1=chi(u1,v2,v0)', bits: fmtBits32(s.out1), suffix: optHex32(s.out1), outKind: 'out-emit' }),
          opLine({ pin: 'out2', sig: 'out', opGlyph: '2', label: '<span class="out-pill">OUT[2]</span> v2=u2+u1+w1', bits: fmtBits32(s.out2), suffix: optHex32(s.out2), outKind: 'out-emit' }),
          opLine({ pin: 'out3', sig: 'out', opGlyph: '3', label: '<span class="out-pill">OUT[3]</span> v3=chi(u3,v0,v2)', bits: fmtBits32(s.out3), suffix: optHex32(s.out3), outKind: 'out-emit' })
        ]));
        blocks.push(pathDivider('path-b', 'PATH B · Split-Carry Weyl & chi Transition T(S) [Carried → Step +1]', '0-u64 carry=' + s.cry));
        blocks.push(opGroup('Next State {w0\', w1\', a\', b\', c\', d\'}', 'carry bit = ' + s.cry, [
          opLine({ pin: 'n_w0', sig: 'w0', opGlyph: '+', label: '<span class="c-wl">w0\' = w0 + S0</span>', bits: fmtBits32(s.w0Next), suffix: 'cry=' + s.cry + ' ' + optHex32(s.w0Next), outKind: 'out-wl' }),
          opLine({ pin: 'n_w1', sig: 'w1', opGlyph: '+', label: '<span class="c-wl">w1\' = w1 + S1 + cry</span>', bits: fmtBits32(s.w1Next), suffix: optHex32(s.w1Next), outKind: 'out-wl' }),
          opLine({ pin: 'n_a', sig: 'a', opGlyph: '+', label: '<span class="c-m">a\' = b + w0</span>', bits: fmtBits32(s.aNext), suffix: optHex32(s.aNext), outKind: 'out-m' }),
          opLine({ pin: 'n_b', sig: 'b', opGlyph: '+', label: '<span class="c-s">b\' = c + fshl(w1,b,13)</span>', bits: fmtBits32(s.bNext), suffix: optHex32(s.bNext), outKind: 'out-s' }),
          opLine({ pin: 'n_c', sig: 'c', opGlyph: '+', label: '<span class="c-cons">c\' = d + chi(w0,b,c)</span>', bits: fmtBits32(s.cNext), suffix: optHex32(s.cNext), outKind: 'out-cons' }),
          opLine({ pin: 'n_d', sig: 'd', opGlyph: '+', label: '<span class="c-addr">d\' = rotl(a,7)+chi(d,c,b)</span>', bits: fmtBits32(s.dNext), suffix: optHex32(s.dNext), outKind: 'out-mid' })
        ]));
        edges.push(
          { from: 'in_w0', to: 'out0', color: '#facc15', lane: 0, sig: 'w0' },
          { from: 'in_w0', to: 'n_w0', color: '#facc15', lane: 0, sig: 'w0' },
          { from: 'in_w0', to: 'n_a', color: '#facc15', lane: 0, sig: 'w0' },
          { from: 'in_w0', to: 'n_c', color: '#facc15', lane: 0, sig: 'w0' },
          { from: 'in_w1', to: 'out2', color: '#eab308', lane: 1, sig: 'w1' },
          { from: 'in_w1', to: 'n_w1', color: '#eab308', lane: 1, sig: 'w1' },
          { from: 'in_w1', to: 'n_b', color: '#eab308', lane: 1, sig: 'w1' },
          { from: 'in_a', to: 'x0', color: '#60a5fa', lane: 2, sig: 'a' },
          { from: 'in_a', to: 'n_d', color: '#60a5fa', lane: 2, sig: 'a' },
          { from: 'in_b', to: 'x1', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_b', to: 'n_a', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_b', to: 'n_b', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_b', to: 'n_c', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_b', to: 'n_d', color: '#fb923c', lane: 3, sig: 'b' },
          { from: 'in_c', to: 'x0', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_c', to: 'x2', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_c', to: 'n_b', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_c', to: 'n_c', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_c', to: 'n_d', color: '#f472b6', lane: 4, sig: 'c' },
          { from: 'in_d', to: 'x1', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'in_d', to: 'x3', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'in_d', to: 'n_c', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'in_d', to: 'n_d', color: '#38bdf8', lane: 5, sig: 'd' },
          { from: 'u0', to: 'out0', color: '#4ade80', lane: 6, sig: 'u0' },
          { from: 'u1', to: 'out1', color: '#34d399', lane: 7, sig: 'u1' },
          { from: 'u1', to: 'out2', color: '#34d399', lane: 7, sig: 'u1' },
          { from: 'u2', to: 'out2', color: '#2dd4bf', lane: 8, sig: 'u2' },
          { from: 'u3', to: 'out0', color: '#a3e635', lane: 9, sig: 'u3' },
          { from: 'u3', to: 'out3', color: '#a3e635', lane: 9, sig: 'u3' },
          { from: 'n_w0', to: 'in_w0', color: '#facc15', lane: 0, side: 'right', carry: true, sig: 'w0' },
          { from: 'n_w1', to: 'in_w1', color: '#eab308', lane: 1, side: 'right', carry: true, sig: 'w1' },
          { from: 'n_a', to: 'in_a', color: '#60a5fa', lane: 2, side: 'right', carry: true, sig: 'a' },
          { from: 'n_b', to: 'in_b', color: '#fb923c', lane: 3, side: 'right', carry: true, sig: 'b' },
          { from: 'n_c', to: 'in_c', color: '#f472b6', lane: 4, side: 'right', carry: true, sig: 'c' },
          { from: 'n_d', to: 'in_d', color: '#38bdf8', lane: 5, side: 'right', carry: true, sig: 'd' }
        );
      }
    } else if (id === 'ra32x32_vec') {
      const l = state.vecLane;
      if (step === 0) {
        const st0 = tr.seedTrace;
        const lt = st0.laneTraces[l];
        const vecConsts = seedChip.concat([
          { name: 'lane l', val: String(l) + ' / 0..31', note: 'active SIMD/VPU lane' },
          { name: 'odd Weyl', val: '(r1<<1) | 1', note: 'per-lane odd step' }
        ]);
        if (st0.preMix) {
          vecConsts.push({ name: 'fmix32', val: '0x85ebca6b, 0xc2b2ae35', note: 'Murmur3 pre-mix', wide: true });
        }
        wvars.push(wvarsLayout(
          'Fixed Constants & Lane Config',
          vecConsts,
          'Input Variables (2D Coordinates → k0, k1)',
          [
            opLine({ pin: 'in_raw_key', sig: 'key', label: '<span class="c-key">key32</span> <span class="muted">(input)</span>', bits: fmtBits32(st0.rawKey), suffix: optHex32(st0.rawKey) }),
            opLine({ pin: 'in_raw_addr', sig: 'addr', label: '<span class="c-addr">addr32</span> <span class="muted">(input)</span>', bits: fmtBits32(st0.rawAddr), suffix: optHex32(st0.rawAddr), underlined: true }),
            opLine({ pin: 'in_k0', sig: 'k0', label: '<span class="c-key">k0 = ' + (st0.preMix ? 'fmix32(key32)' : 'key32 (raw)') + '</span>', bits: fmtBits32(lt.k0), suffix: optHex32(lt.k0) }),
            opLine({ pin: 'in_k1', sig: 'k1', label: '<span class="c-addr">k1 = ' + (st0.preMix ? 'fmix32(addr32)' : 'addr32 (raw)') + '</span>', bits: fmtBits32(lt.k1), suffix: optHex32(lt.k1) })
          ]
        ));
        blocks.push(pathDivider('path-seed', 'STEP 0 · I_2D(k0, k1 + l) — Rotate-Free 32-Lane Vector Initializer', 'Active Lane l = ' + l + ' / 31'));
        blocks.push(opGroup('1. Lane Offset & Rotate-Free Shift-Add Chain (0-MUL, 0-ROT)', 'r4 ← k1 + ' + l + ' · r3 ← k0', [
          opLine({ pin: 'in_lane', sig: 'lane', label: '<span class="c-addr">r4 = k1 + l (l=' + l + ')</span>', bits: fmtBits32(lt.r4In), suffix: optHex32(lt.r4In) }),
          opLine({ pin: 'v_s1', sig: 'lane', label: 'r4 += r4 &lt;&lt; 4', bits: fmtBits32(lt.r4S1), suffix: optHex32(lt.r4S1) }),
          opLine({ pin: 'v_s2', sig: 'lane', label: 'r4 += r4 &lt;&lt; 20', bits: fmtBits32(lt.r4S2), suffix: optHex32(lt.r4S2) }),
          opLine({ pin: 'v_s3', sig: 'lane', label: 'r4 ^= r4 &gt;&gt;&gt; 12', bits: fmtBits32(lt.r4S3), suffix: optHex32(lt.r4S3) }),
          opLine({ pin: 'v_s4', sig: 'k0', label: '<span class="c-key">r4 += k0</span>', bits: fmtBits32(lt.r4S4), suffix: optHex32(lt.r4S4), outKind: 'out-mid' }),
          opLine({ pin: 'v_r1s3', sig: 'w', label: 'r1 = (shl4+shl17)^(&gt;&gt;15)', bits: fmtBits32(lt.r1S3), suffix: optHex32(lt.r1S3) }),
          opLine({ pin: 'v_r0s4', sig: 'r0', label: 'r0 = r1 + (r1 &lt;&lt; 17)', bits: fmtBits32(lt.r0S4), suffix: optHex32(lt.r0S4) }),
          opLine({ pin: 'v_r1s5', sig: 'w', label: 'r1 = r0 ^ (r0 &gt;&gt;&gt; 16)', bits: fmtBits32(lt.r1S5), suffix: optHex32(lt.r1S5) }),
          opLine({ pin: 'v_r3', sig: 'r3', label: '<span class="c-key">r3 = k0 + r1</span>', bits: fmtBits32(lt.r3S1), suffix: optHex32(lt.r3S1) })
        ]));
        blocks.push(opGroup('2. Initial Lane State S₀[' + l + '] = {w[l], s0[l], s1[l]} → Step 1', '12 B / lane → Step 1', [
          opLine({ pin: 'init_w', sig: 'w', label: '<span class="c-wl">w[' + l + '] = (r1&lt;&lt;1) | 1</span>', bits: fmtBits32(lt.w), suffix: 'odd ' + optHex32(lt.w), outKind: 'out-wl' }),
          opLine({ pin: 'init_s0', sig: 's0', label: '<span class="c-m">s0[' + l + '] = r3 ^ (r3&gt;&gt;13)</span>', bits: fmtBits32(lt.s0), suffix: optHex32(lt.s0), outKind: 'out-m' }),
          opLine({ pin: 'init_s1', sig: 's1', label: '<span class="c-s">s1[' + l + '] = r0 + (r3&gt;&gt;13)</span>', bits: fmtBits32(lt.s1), suffix: optHex32(lt.s1), outKind: 'out-s' })
        ]));
        edges.push(
          { from: 'in_raw_key', to: 'in_k0', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'in_raw_addr', to: 'in_k1', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'in_k1', to: 'in_lane', color: '#38bdf8', lane: 1, sig: 'k1' },
          { from: 'in_k0', to: 'v_s4', color: '#c084fc', lane: 2, sig: 'k0' },
          { from: 'in_k0', to: 'v_r3', color: '#c084fc', lane: 2, sig: 'k0' },
          { from: 'v_r1s5', to: 'v_r3', color: '#facc15', lane: 3, sig: 'w' },
          { from: 'v_r1s5', to: 'init_w', color: '#facc15', lane: 3, sig: 'w' },
          { from: 'v_r3', to: 'init_s0', color: '#60a5fa', lane: 4, sig: 'r3' },
          { from: 'v_r3', to: 'init_s1', color: '#60a5fa', lane: 4, sig: 'r3' },
          { from: 'v_r0s4', to: 'init_s1', color: '#fb923c', lane: 5, sig: 'r0' }
        );
      } else {
        const s = tr.steps[step - 1];
        const ls = s.laneSteps[l];
        wvars.push(wvarsLayout(
          'Fixed Lane Constant',
          [{ name: 'w[' + l + ']', val: '0x' + C.hex32(ls.wIn), note: 'constant per-lane odd Weyl increment set in Step 0', wide: true }],
          'Carry-In Lane Variables (from Step ' + (step - 1) + ')',
          [
            opLine({ pin: 'in_w', sig: 'w', label: '<span class="c-wl">w[' + l + '] (odd Weyl, const)</span>', bits: fmtBits32(ls.wIn), suffix: optHex32(ls.wIn) }),
            opLine({ pin: 'in_s0', sig: 's0', label: '<span class="c-m">s0[' + l + ']</span>', bits: fmtBits32(ls.s0In), suffix: optHex32(ls.s0In) }),
            opLine({ pin: 'in_s1', sig: 's1', label: '<span class="c-s">s1[' + l + ']</span>', bits: fmtBits32(ls.s1In), suffix: optHex32(ls.s1In) })
          ]
        ));
        blocks.push(pathDivider('path-b', 'PATH B · Rotate-Free State Update T(S) [Carried → Step +1]', 'Lane l = ' + l + ' · Ops 1–6'));
        blocks.push(opGroup('1. State Registers Update (s0\', s1\')', '3 vec regs live', [
          opLine({ pin: 'st_s0a', sig: 's0', opGlyph: '+', label: 's0_1 = s0 + w', bits: fmtBits32(ls.s0Add), suffix: optHex32(ls.s0Add) }),
          opLine({ pin: 'st_s1a', sig: 's1', opGlyph: '+', label: 's1_1 = s1 + s0_1', bits: fmtBits32(ls.s1Add), suffix: optHex32(ls.s1Add) }),
          opLine({ pin: 'st_r0', sig: 's0', opGlyph: '»', label: 'r0 = s1_1 &gt;&gt;&gt; 12', bits: fmtBits32(ls.r0Shr12, { type: 'shr', amt: 12 }), suffix: optHex32(ls.r0Shr12), underlined: true }),
          opLine({ pin: 'n_s0', sig: 's0', opGlyph: '^', label: '<span class="c-m">s0\' = s0_1 ^ r0</span>', bits: fmtBits32(ls.s0Out), suffix: optHex32(ls.s0Out), outKind: 'out-m' }),
          opLine({ pin: 'st_r1', sig: 'r1', opGlyph: '«', label: 'r1 = s0\' &lt;&lt; 3', bits: fmtBits32(ls.r1Shl3, { type: 'shl', amt: 3 }), suffix: optHex32(ls.r1Shl3), underlined: true }),
          opLine({ pin: 'n_s1', sig: 's1', opGlyph: '^', label: '<span class="c-s">s1\' = s1_1 ^ r1</span>', bits: fmtBits32(ls.s1Out), suffix: optHex32(ls.s1Out), outKind: 'out-s' })
        ]));
        blocks.push(pathDivider('path-a', 'PATH A · Rotate-Free Output Fold O(S) [One-Way → Stream]', 'Not carried · Ops 7–11'));
        blocks.push(opGroup('2. Output Scrambler for Lane l=' + l, '11 ops total', [
          opLine({ pin: 'o_m1', sig: 'out', opGlyph: '+', label: 'r1 = (s0\'&lt;&lt;3) + s1\'', bits: fmtBits32(ls.r1Mix), suffix: optHex32(ls.r1Mix) }),
          opLine({ pin: 'o_m2', sig: 'out', opGlyph: '+', label: 'r1 += r1 &lt;&lt; 17', bits: fmtBits32(ls.r1Fold), suffix: optHex32(ls.r1Fold) }),
          opLine({ pin: 'o_sh', sig: 'out', opGlyph: '»', label: 'r0 = r1 &gt;&gt;&gt; 15', bits: fmtBits32(ls.r0Shr15, { type: 'shr', amt: 15 }), suffix: optHex32(ls.r0Shr15), underlined: true }),
          opLine({ pin: 'o_emit', sig: 'out', opGlyph: '^', label: '<span class="out-pill">OUT[' + l + ']</span><span class="emit-tag">→ Stream</span>', bits: fmtBits32(ls.out), suffix: optHex32(ls.out), outKind: 'out-emit' })
        ]));
        edges.push(
          { from: 'in_w', to: 'st_s0a', color: '#facc15', lane: 0, sig: 'w' },
          { from: 'in_s0', to: 'st_s0a', color: '#60a5fa', lane: 1, sig: 's0' },
          { from: 'in_s1', to: 'st_s1a', color: '#fb923c', lane: 2, sig: 's1' },
          { from: 'st_r1', to: 'o_m1', color: '#38bdf8', lane: 3, sig: 'r1' },
          { from: 'n_s1', to: 'o_m1', color: '#4ade80', lane: 4, sig: 'out' },
          { from: 'n_s0', to: 'in_s0', color: '#60a5fa', lane: 0, side: 'right', carry: true, sig: 's0' },
          { from: 'n_s1', to: 'in_s1', color: '#fb923c', lane: 1, side: 'right', carry: true, sig: 's1' }
        );
      }
    } else {
      /* RA32-rtl */
      if (step === 0) {
        const st0 = tr.seedTrace;
        const spn = st0.spn;
        wvars.push(wvarsLayout(
          'Fixed Constants',
          seedChip.concat([
            { name: 'W0', val: '0x9e3779b9', note: '⌊2³²/φ⌋' },
            { name: 'C1', val: '0x85ebca6b', note: 'Murmur3' },
            { name: 'P17(i)', val: '(17i+5) mod 64', note: 'bit perm', wide: true },
            { name: 'SBox4[16]', val: 'C,5,6,B,9,0,A,D,3,E,F,8,4,7,1,2', note: 'PRESENT 4b LUT', wide: true },
            { name: 'RC[0..5]', val: '0x9e37..7c15, 0xbf58..e5b9, 0x94d0..11eb, 0xd1b5..ed03, 0x243f..08d3, 0x1319..7344', wide: true }
          ]),
          'Input Variables (2D Coordinates)',
          [
            opLine({ pin: 'in_key', sig: 'key', label: '<span class="c-key">key32</span> <span class="muted">(input)</span>', bits: fmtBits32(spn.key), suffix: optHex32(spn.key) }),
            opLine({ pin: 'in_addr', sig: 'addr', label: '<span class="c-addr">addr32</span> <span class="muted">(input)</span>', bits: fmtBits32(spn.addr), suffix: optHex32(spn.addr) })
          ]
        ));
        blocks.push(pathDivider('path-seed', 'STEP 0 · SPN64(key32, addr32) — 5-Round 4-bit S-box + Bit Permutation', '0-DSP · 0-BRAM'));
        const spnRows = [
          opLine({ pin: 'spn_pack', sig: 'pack', label: '<span class="c-addr">pack = (addr&lt;&lt;32) | key</span>', bits: fmtBits64(spn.packed), suffix: optHex64(spn.packed) }),
          opLine({ pin: 'spn0', sig: 'pack', label: 'st0 = pack ^ RC[0]', bits: fmtBits64(spn.st0), suffix: optHex64(spn.st0), underlined: true })
        ];
        for (let r = 0; r < spn.rounds.length; r++) {
          const rd = spn.rounds[r];
          spnRows.push(opLine({
            pin: 'spn_r' + rd.round,
            sig: 'spn',
            opGlyph: 'R' + rd.round,
            label: rd.round === 5
              ? '<span class="c-wl">h0 = SBox→P17→ARX^RC[5]</span>'
              : 'SBox4→P17→ARX ^ RC[' + rd.round + ']',
            bits: fmtBits64(rd.stOut),
            suffix: optHex64(rd.stOut),
            outKind: rd.round === 5 ? 'out-wl' : null
          }));
        }
        blocks.push(opGroup('1. Coordinate Packing & 5-Round Hardware SPN64 → h0', 'hi32=addr32 · lo32=key32', spnRows));
        blocks.push(opGroup('2. Digest Split & Initial RTL Registers → Step 1 (Clock 1)', '6 RTL regs · 0-MUL', [
          opLine({ pin: 'rtl_k', sig: 'k_rtl', label: '<span class="c-key">k_rtl = lo32(h0)</span>', bits: fmtBits32(st0.kRtl), suffix: optHex32(st0.kRtl), outKind: 'out-mid' }),
          opLine({ pin: 'init_srtl', sig: 's_rtl', label: '<span class="c-s">s_rtl = hi32(h0) | 1</span>', bits: fmtBits32(st0.initState.s_rtl), suffix: optHex32(st0.initState.s_rtl), outKind: 'out-s' }),
          opLine({ pin: 'init_stepl2', sig: 'step_l2', label: '<span class="c-addr">step_l2 = s_rtl &lt;&lt; 1</span>', bits: fmtBits32(st0.initState.step_l2), suffix: optHex32(st0.initState.step_l2), outKind: 'out-mid' }),
          opLine({ pin: 'init_m0', sig: 'm0', label: '<span class="c-m">m0 = rotl(s_rtl,7)^k_rtl</span>', bits: fmtBits32(st0.initState.m0), suffix: optHex32(st0.initState.m0), outKind: 'out-m' }),
          opLine({ pin: 'init_cons', sig: 'cons', label: '<span class="c-cons">cons = k_rtl</span>', bits: fmtBits32(st0.initState.cons), suffix: optHex32(st0.initState.cons), outKind: 'out-cons' }),
          opLine({ pin: 'init_wc', sig: 'wc', label: '<span class="c-wl">wc64=(k_rtl^W0)||s_rtl</span>', bits: fmtBits64(st0.initState.wc64), suffix: optHex64(st0.initState.wc64), outKind: 'out-wl' }),
          opLine({ pin: 'init_sc', sig: 'sc', label: '<span class="c-wl">sc64=(rot17^C1)||s_rtl</span>', bits: fmtBits64(st0.initState.sc64), suffix: optHex64(st0.initState.sc64), outKind: 'out-wl' })
        ]));
        edges.push(
          { from: 'in_key', to: 'spn_pack', color: '#c084fc', lane: 0, sig: 'key' },
          { from: 'in_addr', to: 'spn_pack', color: '#38bdf8', lane: 1, sig: 'addr' },
          { from: 'spn_pack', to: 'spn0', color: '#a78bfa', lane: 0, sig: 'pack' },
          { from: 'spn_r5', to: 'rtl_k', color: '#facc15', lane: 2, sig: 'spn' },
          { from: 'spn_r5', to: 'init_srtl', color: '#facc15', lane: 2, sig: 'spn' },
          { from: 'rtl_k', to: 'init_m0', color: '#c084fc', lane: 3, sig: 'k_rtl' },
          { from: 'rtl_k', to: 'init_cons', color: '#c084fc', lane: 3, sig: 'k_rtl' },
          { from: 'rtl_k', to: 'init_wc', color: '#c084fc', lane: 3, sig: 'k_rtl' },
          { from: 'rtl_k', to: 'init_sc', color: '#c084fc', lane: 3, sig: 'k_rtl' },
          { from: 'init_srtl', to: 'init_stepl2', color: '#fb923c', lane: 4, sig: 's_rtl' },
          { from: 'init_srtl', to: 'init_m0', color: '#fb923c', lane: 4, sig: 's_rtl' },
          { from: 'init_srtl', to: 'init_wc', color: '#fb923c', lane: 4, sig: 's_rtl' },
          { from: 'init_srtl', to: 'init_sc', color: '#fb923c', lane: 4, sig: 's_rtl' }
        );
      } else {
        const s = tr.steps[step - 1];
        const si = s.stateIn;
        wvars.push(wvarsLayout(
          'Fixed RTL Step Constant',
          [{ name: 'sc64', val: '0x' + C.hex64(si.sc64), note: 'constant 64-bit odd Weyl step from Step 0', wide: true }],
          'Carry-In Hardware Registers (from Clock ' + (step - 1) + ')',
          [
            opLine({ pin: 'in_m0', sig: 'm0', label: '<span class="c-m">m0</span>', bits: fmtBits32(si.m0), suffix: optHex32(si.m0) }),
            opLine({ pin: 'in_cons', sig: 'cons', label: '<span class="c-cons">cons</span>', bits: fmtBits32(si.cons), suffix: optHex32(si.cons) }),
            opLine({ pin: 'in_wclo', sig: 'wclo', label: '<span class="c-wl">wc64.lo</span>', bits: fmtBits32(si.wcLo), suffix: optHex32(si.wcLo) }),
            opLine({ pin: 'in_wchi', sig: 'wchi', label: '<span class="c-wl">wc64.hi</span>', bits: fmtBits32(si.wcHi), suffix: optHex32(si.wcHi) }),
            opLine({ pin: 'in_srtl', sig: 's_rtl', label: '<span class="c-s">s_rtl (const)</span>', bits: fmtBits32(si.s_rtl), suffix: optHex32(si.s_rtl) }),
            opLine({ pin: 'in_stepl2', sig: 'step_l2', label: '<span class="c-addr">step_l2 (const)</span>', bits: fmtBits32(si.step_l2), suffix: optHex32(si.step_l2) })
          ]
        ));
        blocks.push(pathDivider('path-a', 'PATH A · 31-AND XAG Output O(S) [Stream + c,s Feedback]', '1×u32 / clock · 0-DSP'));
        blocks.push(opGroup('1. Accumulator & Scrambler Cone', 'c = c0 ^ (c0 >> 17)', [
          opLine({ pin: 'o_a', sig: 'm0', opGlyph: '^', label: 'a = m0 ^ (cons &lt;&lt; 1)', bits: fmtBits32(s.a), suffix: optHex32(s.a) }),
          opLine({ pin: 'o_s', sig: 'os', opGlyph: '+', label: 's = cons + a', bits: fmtBits32(s.s), suffix: optHex32(s.s) }),
          opLine({ pin: 'o_b', sig: 'm0', opGlyph: '^', label: 'b = s ^ m0', bits: fmtBits32(s.b), suffix: optHex32(s.b) }),
          opLine({ pin: 'o_u', sig: 'out', opGlyph: '^', label: 'u = a ^ (a &gt;&gt;&gt; 13)', bits: fmtBits32(s.u), suffix: optHex32(s.u) }),
          opLine({ pin: 'o_c0', sig: 'out', opGlyph: '^', label: 'c0 = rotl(u,11) ^ b', bits: fmtBits32(s.c0), suffix: optHex32(s.c0), underlined: true }),
          opLine({ pin: 'o_emit', sig: 'out', opGlyph: '=', label: '<span class="out-pill">OUT u32</span><span class="emit-tag">→ Stream</span>', bits: fmtBits32(s.out), suffix: optHex32(s.out), outKind: 'out-emit' })
        ]));
        blocks.push(pathDivider('path-b', 'PATH B · 64b Weyl Fold & Feedback T(S) [Carried → Clock +1]', '0-BRAM · 824 LUT4'));
        blocks.push(opGroup('2. Next Clock Registers {wc64\', m0\', cons\'}', '1-cycle feedback', [
          opLine({ pin: 'b_wl', sig: 'wl', opGlyph: '^', label: '<span class="c-wl">wl = lo ^ rotl(hi,11)</span>', bits: fmtBits32(s.wl), suffix: optHex32(s.wl), outKind: 'out-wl' }),
          opLine({ pin: 'b_li', sig: 's_rtl', opGlyph: '↻', label: 'li=rotl((wl+s_rtl)^cons,13)', bits: fmtBits32(s.li), suffix: optHex32(s.li) }),
          opLine({ pin: 'b_l0', sig: 'l0', opGlyph: '+', label: 'l0 = wl + step_l2', bits: fmtBits32(s.l0), suffix: optHex32(s.l0), underlined: true }),
          opLine({ pin: 'n_wclo', sig: 'wclo', opGlyph: '+', label: '<span class="c-wl">wc64\'.lo = lo(wc+sc)</span>', bits: fmtBits32(C.lo32(s.wc64Next)), suffix: optHex32(C.lo32(s.wc64Next)), outKind: 'out-wl' }),
          opLine({ pin: 'n_wchi', sig: 'wchi', opGlyph: '+', label: '<span class="c-wl">wc64\'.hi = hi(wc+sc)</span>', bits: fmtBits32(C.hi32(s.wc64Next)), suffix: optHex32(C.hi32(s.wc64Next)), outKind: 'out-wl' }),
          opLine({ pin: 'n_m0', sig: 'm0', opGlyph: '+', label: '<span class="c-m">m0\' = m0 + li + l0</span>', bits: fmtBits32(s.m0Next), suffix: optHex32(s.m0Next), outKind: 'out-m' }),
          opLine({ pin: 'n_cons', sig: 'cons', opGlyph: '^', label: '<span class="c-cons">cons\' = cons ^ (c+s+l0)</span>', bits: fmtBits32(s.consNext), suffix: optHex32(s.consNext), outKind: 'out-cons' })
        ]));
        edges.push(
          { from: 'in_m0', to: 'o_a', color: '#60a5fa', lane: 0, sig: 'm0' },
          { from: 'in_m0', to: 'o_b', color: '#60a5fa', lane: 0, sig: 'm0' },
          { from: 'in_m0', to: 'n_m0', color: '#60a5fa', lane: 0, sig: 'm0' },
          { from: 'in_cons', to: 'o_a', color: '#f472b6', lane: 1, sig: 'cons' },
          { from: 'in_cons', to: 'o_s', color: '#f472b6', lane: 1, sig: 'cons' },
          { from: 'in_cons', to: 'b_li', color: '#f472b6', lane: 1, sig: 'cons' },
          { from: 'in_cons', to: 'n_cons', color: '#f472b6', lane: 1, sig: 'cons' },
          { from: 'in_wclo', to: 'b_wl', color: '#facc15', lane: 2, sig: 'wclo' },
          { from: 'in_wclo', to: 'n_wclo', color: '#facc15', lane: 2, sig: 'wclo' },
          { from: 'in_wchi', to: 'b_wl', color: '#eab308', lane: 3, sig: 'wchi' },
          { from: 'in_wchi', to: 'n_wchi', color: '#eab308', lane: 3, sig: 'wchi' },
          { from: 'in_srtl', to: 'b_li', color: '#fb923c', lane: 4, sig: 's_rtl' },
          { from: 'in_stepl2', to: 'b_l0', color: '#38bdf8', lane: 5, sig: 'step_l2' },
          { from: 'o_s', to: 'n_cons', color: '#c084fc', lane: 6, sig: 'os' },
          { from: 'o_emit', to: 'n_cons', color: '#4ade80', lane: 7, sig: 'out' },
          { from: 'b_wl', to: 'b_li', color: '#fde047', lane: 8, sig: 'wl' },
          { from: 'b_wl', to: 'b_l0', color: '#fde047', lane: 8, sig: 'wl' },
          { from: 'b_l0', to: 'n_m0', color: '#2dd4bf', lane: 9, sig: 'l0' },
          { from: 'b_l0', to: 'n_cons', color: '#2dd4bf', lane: 9, sig: 'l0' },
          { from: 'n_wclo', to: 'in_wclo', color: '#facc15', lane: 0, side: 'right', carry: true, sig: 'wclo' },
          { from: 'n_wchi', to: 'in_wchi', color: '#eab308', lane: 1, side: 'right', carry: true, sig: 'wchi' },
          { from: 'n_m0', to: 'in_m0', color: '#60a5fa', lane: 2, side: 'right', carry: true, sig: 'm0' },
          { from: 'n_cons', to: 'in_cons', color: '#f472b6', lane: 3, side: 'right', carry: true, sig: 'cons' }
        );
      }
    }

    return { wvars, blocks, edges };
  }

  /* ===================================================================== *
   * 7. Renderers for All 3 Views                                          *
   * ===================================================================== */
  function renderTopControls() {
    const meta = C.MEMBERS[state.memberId];
    const isSeed64 = state.coordMode === 'seed64';
    el.encModeWrap.classList.toggle('is-hidden', isSeed64);
    el.keyWrap.classList.toggle('is-hidden', isSeed64);
    el.addrWrap.classList.toggle('is-hidden', isSeed64);
    el.seed64Wrap.classList.toggle('is-hidden', !isSeed64);

    el.ra64FmtWrap.classList.toggle('is-hidden', state.memberId !== 'ra64');
    el.vecLaneWrap.classList.toggle('is-hidden', state.memberId !== 'ra32x32_vec');
    el.vecPremixWrap.classList.toggle('is-hidden', state.memberId !== 'ra32x32_vec' || isSeed64);

    el.stepBadge.textContent = 'Step ' + state.currentStep + ' / ' + state.numSteps;
    el.btnHex.classList.toggle('active', state.showHex);
    el.btnPlay.textContent = state.playTimer ? '❚❚' : '▷';

    const tr = state.trace;
    const fmtCoord = meta.coordBits === 64 ? C.hex64 : C.hex32;
    const coordStr = isSeed64
      ? 'seed64=0x' + C.hex64(tr.coords.seed64) + ' → (key=0x' + fmtCoord(tr.coords.key) + ', addr=0x' + fmtCoord(tr.coords.addr) + ')'
      : '(key=0x' + fmtCoord(tr.coords.key) + ', addr=0x' + fmtCoord(tr.coords.addr) + ')';
    el.metaBanner.textContent = meta.name + ' v' + meta.version + ' · ' + meta.budgetLabel + ' · ' + coordStr;
  }

  function renderAlgoView() {
    const tr = state.trace;
    const meta = tr.meta;
    const step = state.currentStep;

    /* Col 1: Specs, Narrative, ASCII flow */
    el.memberSpecs.innerHTML = [
      { k: 'State Footprint', v: meta.stateLabel },
      { k: 'Output Geometry', v: meta.outputLabel },
      { k: 'Arithmetic Budget', v: meta.budgetLabel },
      { k: 'Target Role', v: meta.roleLabel },
      { k: 'KAT seed64 Rule', v: meta.seed64Note }
    ].map((r) => '<div class="spec-row"><div class="spec-k">' + esc(r.k) + '</div><div class="spec-v">' + esc(r.v) + '</div></div>').join('');

    if (step === 0) {
      const step0Guides = {
        ra64:
          '<p><span class="c-key">key64</span> enters <code>u0 = key64 + WEYL</code>; <span class="c-addr">addr64</span> enters <code>v0 = addr64 + C1</code>. Cross-coupled mixing produces bijective <code>(u, v)</code>, which initializes Step 1 registers <code>{w=u, a=v, b, c}</code>.</p>',
        ra32:
          '<p><span class="c-key">key32</span> enters <code>u0 = key32 + W0</code>; <span class="c-addr">addr32</span> enters <code>v0 = addr32 + C1</code>. Two-stage mixing yields <code>(u, v)</code>, splitting the 64-bit Weyl counter into <code>w0 = u</code> (lo32), <code>w1 = v</code> (hi32) plus <code>{a, b, c, d}</code>.</p>',
        ra4x32:
          '<p><span class="c-key">key32</span> enters <code>u0 = key32 + W0</code>; <span class="c-addr">addr32</span> enters <code>v0 = addr32 + C0</code>. Five 0-MUL <code>chi</code>/<code>shl_add</code> rounds yield <code>(u, v)</code> to seed <code>{w0=u, w1=v, a, b, c, d}</code>.</p>',
        ra32x32_vec:
          '<p><span class="c-key">key32</span> maps to <code>k0</code> and <span class="c-addr">addr32</span> maps to <code>k1</code> (via <code>fmix32</code> or raw). Each lane <code>l ∈ [0..31]</code> starts at <code>r4 = k1 + l</code>, mixes with <code>k0</code>, and outputs its own odd Weyl step <code>w[l]</code> plus <code>{s0[l], s1[l]}</code>.</p>',
        ra32_rtl:
          '<p><span class="c-addr">addr32</span> (hi32) and <span class="c-key">key32</span> (lo32) pack into <code>(addr&lt;&lt;32)|key</code>, pass through 5-round SPN64 to digest <code>h0</code>, then split into <code>k_rtl = lo32(h0)</code> and odd <code>s_rtl = hi32(h0)|1</code> to seed all 6 RTL registers.</p>'
      };
      el.stepExplain.innerHTML =
        '<h3>Step 0 · Coordinate Injection I_2D</h3>' +
        (step0Guides[meta.id] || '') +
        '<p>Uppercase symbols (<code>WEYL</code>, <code>W0</code>, <code>C1..C4</code>, <code>H0..H2</code>, <code>RC[r]</code>) are <strong>fixed compile-time constants</strong> defined in the top box—not hidden inputs.</p>' +
        '<p class="muted">Reference header: <code>' + esc(meta.headerPath) + '</code></p>';
    } else {
      el.stepExplain.innerHTML =
        '<h3>Step ' + step + ' · Output O(S) &amp; Transition T(S)</h3>' +
        '<p><strong>PATH A</strong> scrambles live registers into ' + esc(meta.outputLabel) + '.</p>' +
        '<p><strong>PATH B</strong> advances the odd-step Weyl counter and nonlinearly couples the remaining state registers for Step ' + (step + 1) + '.</p>';
    }
    el.asciiFlow.textContent = meta.asciiFlow;

    /* Col 2: Output Stream Table */
    el.outputColSub.textContent = meta.wordsPerStep === 1
      ? (state.numSteps + ' words')
      : (state.numSteps + ' steps × ' + meta.wordsPerStep + ' words');

    const rows = [];
    rows.push(
      '<div class="mrow' + (step === 0 ? ' is-active' : '') + '" data-jump="0">' +
        '<span class="lbl">Step 0</span>' +
        '<span class="val-col c-key">I_2D(k, a) → S₀</span>' +
        '<span class="ptr">' + (step === 0 ? '◄' : '') + '</span>' +
      '</div>'
    );
    const fmt = meta.wordBits === 64 ? C.hex64 : C.hex32;
    for (let i = 0; i < tr.steps.length; i++) {
      const sNum = i + 1;
      const st = tr.steps[i];
      const active = sNum === step;
      const fut = sNum > step;
      let valHtml;
      if (meta.id === 'ra4x32') {
        valHtml = '<span class="c-out">0x' + C.hex32(st.out0) + '</span>' +
          '<div class="out-subwords">' +
          '<span>[1] ' + C.hex32(st.out1) + '</span>' +
          '<span>[2] ' + C.hex32(st.out2) + '</span>' +
          '<span>[3] ' + C.hex32(st.out3) + '</span>' +
          '</div>';
      } else if (meta.id === 'ra32x32_vec') {
        const l = state.vecLane;
        valHtml = '<span class="c-out">l[' + l + '] 0x' + C.hex32(st.outputs[l]) + '</span>' +
          '<div class="out-subwords"><span>l0:' + C.hex32(st.outputs[0]) + '</span><span>l31:' + C.hex32(st.outputs[31]) + '</span></div>';
      } else {
        valHtml = '<span class="c-out">0x' + fmt(st.outputs[0]) + '</span>';
      }
      rows.push(
        '<div class="mrow' + (active ? ' is-active' : '') + (fut ? ' is-future' : '') + '" data-jump="' + sNum + '">' +
          '<span class="lbl">Step ' + sNum + '</span>' +
          '<span class="val-col">' + valHtml + '</span>' +
          '<span class="ptr">' + (active ? '◄' : '') + '</span>' +
        '</div>'
      );
    }
    el.outputTable.innerHTML = rows.join('');

    /* Col 3: Workbench */
    const isFull64 = (meta.id === 'ra64' || (meta.id === 'ra32_rtl' && step === 0)) && state.ra64Format === 'full';
    el.fourColCanvas.classList.toggle('is-full64', isFull64);
    el.workbenchStage.classList.toggle('mode-64-full', isFull64);
    el.workbenchTitle.textContent = meta.name + ' · ' + (step === 0 ? 'I_2D(key, addr) Seeding' : 'Core(T, O) Step #' + step);
    el.workbenchStageBadge.textContent = step === 0 ? 'STAGE 0 · I_2D' : ('STEP ' + step + ' · ' + meta.outputLabel);
    el.wvarsSummary.textContent = step === 0
      ? (tr.coords.mode === 'seed64'
          ? 'Fixed Constants & 2D Input Coordinates (from seed64)'
          : 'Fixed Constants & 2D Input Coordinates (key, addr)')
      : ('Step Constants & Carry-In State Registers (from Step ' + (step - 1) + ')');

    const wb = buildWorkbenchContent();
    el.wvarsBody.innerHTML = wb.wvars.join('');
    el.calcCanvas.innerHTML = wb.blocks.join('');
    state.activeEdges = wb.edges;

    /* Col 4: State & Lane Inspector */
    renderStateInspector();

    requestAnimationFrame(drawFlowWires);
  }

  function renderStateInspector() {
    const tr = state.trace;
    const id = tr.memberId;
    const step = state.currentStep;
    const curState = step === 0 ? tr.seedTrace.initState : tr.steps[step - 1].stateOut;
    el.stateColSub.textContent = step === 0 ? 'post-I_2D' : ('post-Step ' + step);

    const cards = [];
    const regRow = (k, v, cls) =>
      '<div class="reg-item"><span class="' + (cls || 'muted') + '">' + k + '</span><span>' + v + '</span></div>';

    if (id === 'ra64') {
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Live Registers (32 B)</div>' +
          regRow('w (Weyl)', '0x' + C.hex64(curState.w), 'c-wl') +
          regRow('a', '0x' + C.hex64(curState.a), 'c-m') +
          regRow('b', '0x' + C.hex64(curState.b), 'c-s') +
          regRow('c', '0x' + C.hex64(curState.c), 'c-cons') +
        '</div>'
      );
      const k1 = C.eval2dK1('ra64', tr.coords.key, tr.coords.addr).firstWord;
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Stateless K=1 Parity</div>' +
          regRow('eval_k1()', '0x' + C.hex64(k1), 'c-out') +
          regRow('Step 1 out', '0x' + C.hex64(tr.steps[0].out), 'c-out') +
          regRow('Match', k1 === tr.steps[0].out ? 'EXACT' : 'MISMATCH', 'c-out') +
        '</div>'
      );
    } else if (id === 'ra32') {
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Live Registers (24 B)</div>' +
          regRow('w64', '0x' + C.hex64(curState.w), 'c-wl') +
          regRow('a', '0x' + C.hex32(curState.a), 'c-m') +
          regRow('b', '0x' + C.hex32(curState.b), 'c-s') +
          regRow('c', '0x' + C.hex32(curState.c), 'c-cons') +
          regRow('d', '0x' + C.hex32(curState.d), 'c-addr') +
        '</div>'
      );
      const k1 = C.eval2dK1('ra32', tr.coords.key, tr.coords.addr).firstWord;
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Stateless K=1 Parity</div>' +
          regRow('ra32_eval_k1()', '0x' + C.hex32(k1), 'c-out') +
          regRow('Step 1 out', '0x' + C.hex32(tr.steps[0].out), 'c-out') +
        '</div>'
      );
    } else if (id === 'ra4x32') {
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Live Registers (6 × u32 = 24 B)</div>' +
          regRow('w0', '0x' + C.hex32(curState.w0), 'c-wl') +
          regRow('w1', '0x' + C.hex32(curState.w1), 'c-wl') +
          regRow('a', '0x' + C.hex32(curState.a), 'c-m') +
          regRow('b', '0x' + C.hex32(curState.b), 'c-s') +
          regRow('c', '0x' + C.hex32(curState.c), 'c-cons') +
          regRow('d', '0x' + C.hex32(curState.d), 'c-addr') +
        '</div>'
      );
      if (step >= 1) {
        const st = tr.steps[step - 1];
        cards.push(
          '<div class="reg-card"><div class="reg-card-title">uint4 Output Lanes (Step ' + step + ')</div>' +
            regRow('out[0] (v0)', '0x' + C.hex32(st.out0), 'c-out') +
            regRow('out[1] (v1)', '0x' + C.hex32(st.out1), 'c-out') +
            regRow('out[2] (v2)', '0x' + C.hex32(st.out2), 'c-out') +
            regRow('out[3] (v3)', '0x' + C.hex32(st.out3), 'c-out') +
            regRow('split-carry', String(st.cry), 'c-wl') +
          '</div>'
        );
      }
    } else if (id === 'ra32x32_vec') {
      const l = state.vecLane;
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Selected Lane l=' + l + ' (12 B)</div>' +
          regRow('w[' + l + ']', '0x' + C.hex32(curState.w[l]), 'c-wl') +
          regRow('s0[' + l + ']', '0x' + C.hex32(curState.s0[l]), 'c-m') +
          regRow('s1[' + l + ']', '0x' + C.hex32(curState.s1[l]), 'c-s') +
        '</div>'
      );
      const laneCells = [];
      const rowOuts = step >= 1 ? tr.steps[step - 1].outputs : curState.s0;
      const lblMode = step >= 1 ? '32-Lane Row Output (Click lane)' : '32-Lane Init s0[l] (Click lane)';
      for (let i = 0; i < 32; i++) {
        laneCells.push(
          '<div class="lane-cell' + (i === l ? ' active' : '') + '" data-pick-lane="' + i + '">' +
            '<span>l' + String(i).padStart(2, '0') + '</span>' +
            '<span>' + C.hex32(rowOuts[i]) + '</span>' +
          '</div>'
        );
      }
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">' + lblMode + '</div>' +
          '<div class="lane-grid">' + laneCells.join('') + '</div>' +
        '</div>'
      );
    } else {
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">Live RTL Registers (0-DSP / 0-BRAM)</div>' +
          regRow('m0', '0x' + C.hex32(curState.m0), 'c-m') +
          regRow('cons', '0x' + C.hex32(curState.cons), 'c-cons') +
          regRow('wc64', '0x' + C.hex64(curState.wc64), 'c-wl') +
          regRow('sc64', '0x' + C.hex64(curState.sc64), 'c-wl') +
          regRow('s_rtl', '0x' + C.hex32(curState.s_rtl), 'c-s') +
          regRow('step_l2', '0x' + C.hex32(curState.step_l2), 'c-addr') +
        '</div>'
      );
      cards.push(
        '<div class="reg-card"><div class="reg-card-title">SPN64 Digest &amp; Synthesis Profile</div>' +
          regRow('h0', '0x' + C.hex64(tr.seedTrace.h0), 'c-key') +
          regRow('Core XAG', '31 AND gates · 0-MUL', 'c-out') +
          regRow('FPGA', '824 LUT4 · 0 DSP · 0 BRAM', 'muted') +
        '</div>'
      );
    }

    el.stateInspector.innerHTML = cards.join('');
  }

  /* ---- View 2: Diff HUD ---- */
  function renderDiffView() {
    const trA = state.trace;
    const meta = trA.meta;
    const bits = meta.coordBits;
    const maskAll = bits === 64 ? C.MASK64 : 0xFFFFFFFFn;
    const keyA = bits === 64 ? trA.coords.key : BigInt(trA.coords.key >>> 0);
    const addrA = bits === 64 ? trA.coords.addr : BigInt(trA.coords.addr >>> 0);
    const kMask = state.diffKeyMask & maskAll;
    const aMask = state.diffAddrMask & maskAll;
    const keyB = (keyA ^ kMask) & maskAll;
    const addrB = (addrA ^ aMask) & maskAll;

    const trB = C.buildTrace(state.memberId, {
      coordMode: '2d',
      key: bits === 64 ? keyB : Number(keyB),
      addr: bits === 64 ? addrB : Number(addrB),
      preMix: trA.coords.preMix,
      numSteps: state.numSteps
    });

    /* Populate step dropdown */
    if (el.diffStepSelect.options.length !== state.numSteps) {
      let optsHtml = '';
      for (let i = 1; i <= state.numSteps; i++) {
        optsHtml += '<option value="' + i + '">Step ' + i + '</option>';
      }
      el.diffStepSelect.innerHTML = optsHtml;
    }
    el.diffStepSelect.value = String(state.diffStep);

    const fmtC = bits === 64 ? C.hex64 : C.hex32;
    const keyValA = bits === 64 ? keyA : Number(keyA);
    const keyValB = bits === 64 ? keyB : Number(keyB);
    const addrValA = bits === 64 ? addrA : Number(addrA);
    const addrValB = bits === 64 ? addrB : Number(addrB);

    el.diffKeyHex.textContent = 'A=0x' + fmtC(keyValA) + ' → B=0x' + fmtC(keyValB) + ' (Δ=' + C.popc64(kMask) + ' bits)';
    el.diffAddrHex.textContent = 'A=0x' + fmtC(addrValA) + ' → B=0x' + fmtC(addrValB) + ' (Δ=' + C.popc64(aMask) + ' bits)';

    const renderStrip = (valBig, maskBig, targetName) => {
      const renderRange = (hiBit, loBit, tag) => {
        let html = '<div class="bit-strip-line">';
        if (tag) html += '<span class="half-tag" style="min-width:24px;">' + tag + '</span>';
        for (let b = hiBit; b >= loBit; b--) {
          const bitVal = Number((valBig >> BigInt(b)) & 1n);
          const flipped = ((maskBig >> BigInt(b)) & 1n) === 1n;
          html += '<button type="button" class="bclick' + (flipped ? ' is-flipped' : '') + '" data-ft="' + targetName + '" data-bit="' + b + '" title="bit ' + b + '">' + bitVal + '</button>';
        }
        html += '</div>';
        return html;
      };
      if (bits === 64) {
        return renderRange(63, 32, 'hi') + renderRange(31, 0, 'lo');
      }
      return renderRange(31, 0, '');
    };
    el.diffKeyStrip.innerHTML = renderStrip(keyB, kMask, 'key');
    el.diffAddrStrip.innerHTML = renderStrip(addrB, aMask, 'addr');

    /* Cascade */
    const cascade = C.buildDiffCascade(trA, trB, state.diffStep, state.vecLane);
    el.diffCascadeSub.textContent = meta.name + ' · Step ' + state.diffStep + (meta.id === 'ra32x32_vec' ? (' · lane ' + state.vecLane) : '');
    el.diffCascadeBody.innerHTML = cascade.map((row) => {
      const pct = ((row.popc / row.bits) * 100).toFixed(1);
      return (
        '<div class="diff-row">' +
          '<span><span class="muted">[' + esc(row.phase) + ']</span> ' + esc(row.name) + '</span>' +
          '<span class="op-bits">' + binDiffHtml(row.b, row.dx, row.bits) + '</span>' +
          '<span class="delta-badge">' + row.popc + '/' + row.bits + ' (' + pct + '%)</span>' +
        '</div>'
      );
    }).join('');

    /* Stream XOR */
    const wBits = meta.wordBits;
    const count = Math.min(trA.flatWords.length, 24);
    let sumPop = 0;
    const sRows = [];
    for (let i = 0; i < count; i++) {
      const a = trA.flatWords[i];
      const b = trB.flatWords[i];
      const dx = wBits === 64 ? ((a ^ b) & C.MASK64) : C.u32(a ^ b);
      const p = wBits === 64 ? C.popc64(dx) : C.popc32(dx);
      sumPop += p;
      sRows.push(
        '<div class="diff-row">' +
          '<span>word[' + i + '] <span class="muted">0x' + (wBits === 64 ? C.hex64(b) : C.hex32(b)) + '</span></span>' +
          '<span class="op-bits">' + binDiffHtml(b, dx, wBits) + '</span>' +
          '<span class="delta-badge">' + p + '/' + wBits + '</span>' +
        '</div>'
      );
    }
    const meanPct = count > 0 ? ((sumPop / (count * wBits)) * 100).toFixed(2) : '0.00';
    el.diffStreamMean.textContent = 'Mean Δ = ' + meanPct + '% (ideal 50.00%)';
    el.diffStreamBody.innerHTML = sRows.join('');
  }

  /* ---- View 3: 2D Grid & Golden KAT HUD ---- */
  function renderKatView() {
    const st = state.selfTest;
    el.katGlobalSummary.className = 'kat-summary-badge ' + (st.ok ? 'ok' : 'fail');
    el.katGlobalSummary.textContent = st.ok
      ? ('ALL ' + st.passed + '/' + st.total + ' MEMBERS BIT-EXACT (KAT.hex PASS)')
      : ('SELF-TEST FAILED: ' + st.passed + '/' + st.total);

    el.katTableBody.innerHTML = st.details.map((d) => {
      const meta = C.MEMBERS[d.id];
      const s0 = d.seeds['0x0'];
      const s1 = d.seeds['0x1234'];
      return (
        '<div class="kat-card">' +
          '<div class="kat-card-head">' +
            '<strong>' + esc(meta.name) + ' <span class="muted">v' + esc(meta.version) + '</span></strong>' +
            '<span class="out-pill">' + (d.ok ? '16/16 EXACT' : 'FAIL') + '</span>' +
          '</div>' +
          '<div class="muted" style="font-size:10.5px;">' + esc(meta.katPath) + '</div>' +
          '<div class="kat-vecs"><span class="c-wl">seed64=0x0:</span> ' + s0.got.slice(0, 4).join(' ') + ' …</div>' +
          '<div class="kat-vecs"><span class="c-addr">seed64=0x1234:</span> ' + s1.got.slice(0, 4).join(' ') + ' …</div>' +
          '<div style="display:flex;gap:5px;margin-top:3px;">' +
            '<button type="button" class="mini-btn" data-load-kat="' + d.id + '" data-seed="0x0">Inspect 0x0</button>' +
            '<button type="button" class="mini-btn" data-load-kat="' + d.id + '" data-seed="0x1234">Inspect 0x1234</button>' +
          '</div>' +
        '</div>'
      );
    }).join('');

    /* 4x4 2D Coordinate Matrix */
    const tr = state.trace;
    const meta = tr.meta;
    const is64 = meta.coordBits === 64;
    const fmtC = is64 ? C.hex64 : C.hex32;
    const fmtW = meta.wordBits === 64 ? C.hex64 : C.hex32;
    const baseK = is64 ? tr.coords.key : BigInt(tr.coords.key >>> 0);
    const baseA = is64 ? tr.coords.addr : BigInt(tr.coords.addr >>> 0);
    el.coordGridSub.textContent = meta.name + ' · Direct O(1) K=1 Draw · Click cell to load';

    let tbl = '<table class="coord-matrix"><thead><tr><th>key \\ addr</th>';
    for (let da = 0; da < 4; da++) {
      const aVal = is64 ? C.add64(baseA, BigInt(da)) : C.add32(Number(baseA), da);
      tbl += '<th>addr+' + da + '<br><span class="c-addr">0x' + fmtC(aVal) + '</span></th>';
    }
    tbl += '</tr></thead><tbody>';
    for (let dk = 0; dk < 4; dk++) {
      const kVal = is64 ? C.add64(baseK, BigInt(dk)) : C.add32(Number(baseK), dk);
      tbl += '<tr><th>key+' + dk + '<br><span class="c-key">0x' + fmtC(kVal) + '</span></th>';
      for (let da = 0; da < 4; da++) {
        const aVal = is64 ? C.add64(baseA, BigInt(da)) : C.add32(Number(baseA), da);
        const ev = C.eval2dK1(meta.id, kVal, aVal, tr.coords.preMix);
        const kHex = '0x' + fmtC(kVal);
        const aHex = '0x' + fmtC(aVal);
        const isOrig = dk === 0 && da === 0;
        tbl += '<td class="coord-cell' + (isOrig ? ' is-origin' : '') + '" data-grid-key="' + kHex + '" data-grid-addr="' + aHex + '">' +
          '<div class="c-out">0x' + fmtW(ev.firstWord) + '</div>' +
          '<div class="muted" style="font-size:10px;">' + (meta.wordsPerStep > 1 ? ('+' + (meta.wordsPerStep - 1) + ' lanes') : 'step 1') + '</div>' +
        '</td>';
      }
      tbl += '</tr>';
    }
    tbl += '</tbody></table>';
    el.coordGridBody.innerHTML = tbl;

    /* IEEE-754 next_double() Inspector */
    const activeStep = Math.max(1, state.currentStep);
    const dbl = C.computeNextDouble(tr, activeStep);
    el.doubleSub.textContent = meta.name + ' · Step ' + activeStep + ' · (u64 >> 11) × 2⁻⁵³';
    el.doubleBody.innerHTML =
      '<div class="double-box">' +
        '<div class="double-val">' + dbl.value.toFixed(17) + '</div>' +
        '<div class="reg-card">' +
          '<div class="reg-item"><span class="muted">Raw u64</span><span class="c-wl">0x' + C.hex64(dbl.u64) + '</span></div>' +
          '<div class="reg-item"><span class="muted">Top 53 bits (u64 &gt;&gt; 11)</span><span class="c-out">0x' + dbl.sig53.toString(16).padStart(14, '0') + '</span></div>' +
          '<div class="reg-item"><span class="muted">Decimal significand</span><span>' + dbl.sig53.toString() + ' / 9007199254740992</span></div>' +
        '</div>' +
        '<div class="reg-card">' +
          '<div class="reg-card-title">64-bit Significand Layout (cyan = dropped 11 LSBs)</div>' +
          '<div class="op-bits">' + fmtBits64(dbl.u64, { type: 'shl', amt: 11 }) + '</div>' +
        '</div>' +
      '</div>';
  }

  function renderAll() {
    recomputeTrace();
    renderTopControls();
    if (state.activeView === 'algo') renderAlgoView();
    else if (state.activeView === 'diff') renderDiffView();
    else renderKatView();
  }

  /* ===================================================================== *
   * 8. Playback & Event Wiring                                            *
   * ===================================================================== */
  function stopPlay() {
    if (state.playTimer) {
      clearInterval(state.playTimer);
      state.playTimer = null;
      el.btnPlay.textContent = '▷';
    }
  }

  function startPlay() {
    stopPlay();
    const delay = Math.max(120, 1100 - state.playSpeed * 95);
    state.playTimer = setInterval(() => {
      if (state.currentStep >= state.numSteps) {
        stopPlay();
        return;
      }
      state.currentStep++;
      renderAll();
    }, delay);
    el.btnPlay.textContent = '❚❚';
  }

  function switchMember(memberId, keepSeedMode) {
    stopPlay();
    state.memberId = memberId;
    const meta = C.MEMBERS[memberId];
    el.memberSelect.value = memberId;
    if (!keepSeedMode) {
      state.keyText = meta.defaultKey;
      state.addrText = meta.defaultAddr;
      el.keyInput.value = state.keyText;
      el.addrInput.value = state.addrText;
    }
    state.currentStep = 0;
    state.diffKeyMask = 1n;
    state.diffAddrMask = 0n;
    renderAll();
  }

  function switchView(viewName) {
    state.activeView = viewName;
    document.querySelectorAll('.canvas-view').forEach((v) => v.classList.remove('active'));
    document.querySelectorAll('.tab-btn[data-view]').forEach((b) => {
      b.classList.toggle('active', b.getAttribute('data-view') === viewName);
    });
    const target = $('view-' + viewName);
    if (target) target.classList.add('active');
    renderAll();
  }

  function initDom() {
    /* Populate 32 lanes dropdown */
    let laneHtml = '';
    for (let l = 0; l < 32; l++) {
      laneHtml += '<option value="' + l + '">l = ' + l + '</option>';
    }
    el.vecLaneSelect.innerHTML = laneHtml;

    /* Run browser KAT self-test on boot */
    state.selfTest = C.runSelfTest();
    el.selftestPill.className = 'kat-pill ' + (state.selfTest.ok ? 'ok' : 'fail');
    el.selftestPill.textContent = state.selfTest.ok
      ? ('KAT ' + state.selfTest.passed + '/' + state.selfTest.total + ' OK')
      : ('KAT FAIL');

    el.memberSelect.addEventListener('change', () => switchMember(el.memberSelect.value, false));
    el.coordModeSelect.addEventListener('change', () => {
      state.coordMode = el.coordModeSelect.value;
      renderAll();
    });
    el.inputModeSelect.addEventListener('change', () => {
      state.inputMode = el.inputModeSelect.value;
      renderAll();
    });
    el.keyInput.addEventListener('input', () => { state.keyText = el.keyInput.value; renderAll(); });
    el.addrInput.addEventListener('input', () => { state.addrText = el.addrInput.value; renderAll(); });
    el.seed64Input.addEventListener('input', () => { state.seed64Text = el.seed64Input.value; renderAll(); });
    el.btnKat0.addEventListener('click', () => { state.seed64Text = '0x0'; el.seed64Input.value = '0x0'; renderAll(); });
    el.btnKat1234.addEventListener('click', () => { state.seed64Text = '0x1234'; el.seed64Input.value = '0x1234'; renderAll(); });

    el.ra64FmtSelect.addEventListener('change', () => { state.ra64Format = el.ra64FmtSelect.value; renderAll(); });
    el.vecLaneSelect.addEventListener('change', () => { state.vecLane = Number(el.vecLaneSelect.value) || 0; renderAll(); });
    el.vecPremixCheck.addEventListener('change', () => { state.vecPreMix = el.vecPremixCheck.checked; renderAll(); });
    el.stepsInput.addEventListener('change', () => {
      state.numSteps = Math.max(1, Math.min(128, Number(el.stepsInput.value) || 16));
      el.stepsInput.value = String(state.numSteps);
      renderAll();
    });

    /* Transport */
    el.btnFirst.addEventListener('click', () => { stopPlay(); state.currentStep = 0; renderAll(); });
    el.btnPrev.addEventListener('click', () => { stopPlay(); state.currentStep = Math.max(0, state.currentStep - 1); renderAll(); });
    el.btnNext.addEventListener('click', () => { stopPlay(); state.currentStep = Math.min(state.numSteps, state.currentStep + 1); renderAll(); });
    el.btnLast.addEventListener('click', () => { stopPlay(); state.currentStep = state.numSteps; renderAll(); });
    el.btnPlay.addEventListener('click', () => {
      if (state.playTimer) stopPlay();
      else startPlay();
    });
    el.speedSlider.addEventListener('input', () => {
      state.playSpeed = Number(el.speedSlider.value) || 5;
      if (state.playTimer) startPlay();
    });

    /* View Tabs & Hex Toggle */
    document.querySelectorAll('.tab-btn[data-view]').forEach((btn) => {
      btn.addEventListener('click', () => switchView(btn.getAttribute('data-view')));
    });
    el.btnHex.addEventListener('click', () => { state.showHex = !state.showHex; renderAll(); });
    el.selftestPill.addEventListener('click', () => switchView('kat'));

    /* Output table click-to-jump */
    el.outputTable.addEventListener('click', (ev) => {
      const row = ev.target.closest('[data-jump]');
      if (!row) return;
      stopPlay();
      state.currentStep = Number(row.getAttribute('data-jump')) || 0;
      renderAll();
    });

    /* State inspector lane picker (RA32x32-vec) */
    el.stateInspector.addEventListener('click', (ev) => {
      const cell = ev.target.closest('[data-pick-lane]');
      if (!cell) return;
      state.vecLane = Number(cell.getAttribute('data-pick-lane')) || 0;
      el.vecLaneSelect.value = String(state.vecLane);
      renderAll();
    });

    /* Workbench pin/signal hover highlight */
    el.workbenchStage.addEventListener('mouseover', (ev) => {
      const line = ev.target.closest('.op-line');
      const pin = line ? line.getAttribute('data-pin') : null;
      const sig = line ? line.getAttribute('data-sig') : null;
      if (pin === state.hoveredPin && sig === state.hoveredSig) return;
      state.hoveredPin = pin;
      state.hoveredSig = sig;
      const edges = state.activeEdges || [];
      const connectedPins = new Set();
      let pinHasDirect = false;
      if (pin) {
        for (let i = 0; i < edges.length; i++) {
          if (edges[i].from === pin || edges[i].to === pin) {
            pinHasDirect = true;
            connectedPins.add(edges[i].from);
            connectedPins.add(edges[i].to);
          }
        }
      }
      const active = !!(pinHasDirect || sig);
      el.workbenchStage.classList.toggle('has-hover', active);
      el.workbenchStage.querySelectorAll('.op-line').forEach((n) => {
        const nPin = n.getAttribute('data-pin');
        const nSig = n.getAttribute('data-sig');
        const hot = pinHasDirect
          ? !!(nPin && connectedPins.has(nPin))
          : !!(sig && nSig === sig);
        n.classList.toggle('sig-hot', hot);
      });
      drawFlowWires();
    });
    el.workbenchStage.addEventListener('mouseleave', () => {
      if (!state.hoveredPin && !state.hoveredSig) return;
      state.hoveredPin = null;
      state.hoveredSig = null;
      el.workbenchStage.classList.remove('has-hover');
      el.workbenchStage.querySelectorAll('.sig-hot').forEach((n) => n.classList.remove('sig-hot'));
      drawFlowWires();
    });
    el.wvarsDetails.addEventListener('toggle', () => requestAnimationFrame(drawFlowWires));
    window.addEventListener('resize', () => requestAnimationFrame(drawFlowWires));

    /* Diff HUD controls */
    el.diffStepSelect.addEventListener('change', () => { state.diffStep = Number(el.diffStepSelect.value) || 1; renderDiffView(); });
    el.btnFlipK0.addEventListener('click', () => { state.diffKeyMask ^= 1n; renderDiffView(); });
    el.btnFlipKmsb.addEventListener('click', () => {
      const msb = BigInt(C.MEMBERS[state.memberId].coordBits - 1);
      state.diffKeyMask ^= (1n << msb);
      renderDiffView();
    });
    el.btnFlipA0.addEventListener('click', () => { state.diffAddrMask ^= 1n; renderDiffView(); });
    el.btnFlipAmsb.addEventListener('click', () => {
      const msb = BigInt(C.MEMBERS[state.memberId].coordBits - 1);
      state.diffAddrMask ^= (1n << msb);
      renderDiffView();
    });
    el.btnDiffReset.addEventListener('click', () => { state.diffKeyMask = 0n; state.diffAddrMask = 0n; renderDiffView(); });
    const onStripClick = (ev) => {
      const btn = ev.target.closest('.bclick');
      if (!btn) return;
      const ft = btn.getAttribute('data-ft');
      const bit = BigInt(Number(btn.getAttribute('data-bit')));
      if (ft === 'key') state.diffKeyMask ^= (1n << bit);
      else state.diffAddrMask ^= (1n << bit);
      renderDiffView();
    };
    el.diffKeyStrip.addEventListener('click', onStripClick);
    el.diffAddrStrip.addEventListener('click', onStripClick);

    /* KAT & 2D Grid interactions */
    el.katTableBody.addEventListener('click', (ev) => {
      const btn = ev.target.closest('[data-load-kat]');
      if (!btn) return;
      const m = btn.getAttribute('data-load-kat');
      const seed = btn.getAttribute('data-seed');
      state.coordMode = 'seed64';
      el.coordModeSelect.value = 'seed64';
      state.seed64Text = seed;
      el.seed64Input.value = seed;
      switchMember(m, true);
      state.currentStep = 1;
      switchView('algo');
    });
    el.coordGridBody.addEventListener('click', (ev) => {
      const cell = ev.target.closest('[data-grid-key]');
      if (!cell) return;
      state.coordMode = '2d';
      el.coordModeSelect.value = '2d';
      state.inputMode = 'hex';
      el.inputModeSelect.value = 'hex';
      state.keyText = cell.getAttribute('data-grid-key');
      state.addrText = cell.getAttribute('data-grid-addr');
      el.keyInput.value = state.keyText;
      el.addrInput.value = state.addrText;
      state.currentStep = 1;
      switchView('algo');
    });

    renderAll();
  }

  initDom();
})();
