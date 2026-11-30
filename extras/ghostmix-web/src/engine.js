/* GhostMix engine: pure DSP, no DOM. Runs in a Web Worker (and in Node for tests).
   A signal is { ch: [Float32Array] } (mono) or { ch: [L, R] } (stereo). */
(function (root) {
'use strict';

const dbToLin = (d) => Math.pow(10, d / 20);
const linToDb = (x) => 20 * Math.log10(Math.max(x, 1e-12));
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));
const len = (s) => s.ch[0].length;
const copySig = (s) => ({ ch: s.ch.map((c) => new Float32Array(c)) });
const zeros = (n, nch = 2) => ({ ch: Array.from({ length: nch }, () => new Float32Array(n)) });
function ensureStereo(s) { if (s.ch.length === 1) s.ch = [s.ch[0], new Float32Array(s.ch[0])]; return s; }
function toMono(s) {
  if (s.ch.length === 1) return s;
  const L = s.ch[0], R = s.ch[1], m = new Float32Array(L.length);
  for (let i = 0; i < L.length; i++) m[i] = 0.5 * (L[i] + R[i]);
  // keep dual-mono loudness the same as the stereo original
  s.ch = [m];
  return s;
}
function monoOf(s) {
  if (s.ch.length === 1) return s.ch[0];
  const L = s.ch[0], R = s.ch[1], m = new Float32Array(L.length);
  for (let i = 0; i < L.length; i++) m[i] = 0.5 * (L[i] + R[i]);
  return m;
}
function peakDb(s) {
  let p = 0;
  for (const c of s.ch) for (let i = 0; i < c.length; i++) { const v = c[i] < 0 ? -c[i] : c[i]; if (v > p) p = v; }
  return linToDb(p);
}
function scale(s, g) { for (const c of s.ch) for (let i = 0; i < c.length; i++) c[i] *= g; return s; }
function addInto(dst, src, g = 1) {
  ensureStereo(dst);
  const sL = src.ch[0], sR = src.ch[1] || src.ch[0];
  const dL = dst.ch[0], dR = dst.ch[1];
  const n = Math.min(dL.length, sL.length);
  for (let i = 0; i < n; i++) { dL[i] += sL[i] * g; dR[i] += sR[i] * g; }
}

// ================================================================ biquads
function biquad(type, f, q, gainDb, sr) {
  f = clamp(f, 5, sr * 0.49);
  const A = Math.pow(10, gainDb / 40), w0 = 2 * Math.PI * f / sr;
  const cw = Math.cos(w0), sw = Math.sin(w0), alpha = sw / (2 * q);
  let b0, b1, b2, a0, a1, a2;
  switch (type) {
    case 'lp': b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
    case 'hp': b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
    case 'bp': b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
    case 'peak': b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
    case 'ls': {
      const s2 = 2 * Math.sqrt(A) * alpha;
      b0 = A * ((A + 1) - (A - 1) * cw + s2); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s2);
      a0 = (A + 1) + (A - 1) * cw + s2; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s2; break;
    }
    case 'hs': {
      const s2 = 2 * Math.sqrt(A) * alpha;
      b0 = A * ((A + 1) + (A - 1) * cw + s2); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s2);
      a0 = (A + 1) - (A - 1) * cw + s2; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s2; break;
    }
    default: throw new Error('biquad type ' + type);
  }
  return [b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0];
}
function runBiquad(x, c, reverse = false) {
  const [b0, b1, b2, a1, a2] = c;
  let z1 = 0, z2 = 0;
  const n = x.length;
  if (!reverse) {
    for (let i = 0; i < n; i++) { const v = x[i], y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; x[i] = y; }
  } else {
    for (let i = n - 1; i >= 0; i--) { const v = x[i], y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; x[i] = y; }
  }
  return x;
}
function filt(s, coefList, zeroPhase = false) {
  for (const c of s.ch) for (const k of coefList) { runBiquad(c, k); if (zeroPhase) runBiquad(c, k, true); }
  return s;
}
const BUTTER_Q = { 2: [0.70710678], 4: [0.54119610, 1.30656296], 6: [0.51763809, 0.70710678, 1.93185165], 8: [0.50979558, 0.60134489, 0.89997622, 2.56291545] };
const butter = (type, f, order, sr) => BUTTER_Q[order].map((q) => biquad(type, f, q, 0, sr));
const hp = (s, f, sr, order = 4) => filt(s, butter('hp', f, order, sr));
const lp = (s, f, sr, order = 2) => filt(s, butter('lp', f, order, sr));
function eq(s, sr, bands) {
  const list = [];
  for (const [kind, f, g, q] of bands) if (Math.abs(g) >= 0.05) list.push(biquad(kind, f, q, g, sr));
  return filt(s, list);
}

// =========================================================== loudness (BS.1770-4)
function kCoefs(sr) {
  let f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
  let K = Math.tan(Math.PI * f0 / sr);
  const Vh = Math.pow(10, G / 20), Vb = Math.pow(Vh, 0.4996667741545416);
  let a0 = 1 + K / Q + K * K;
  const shelf = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0];
  f0 = 38.13547087602444; Q = 0.5003270373238773; K = Math.tan(Math.PI * f0 / sr);
  a0 = 1 + K / Q + K * K;
  const hpf = [1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0];
  return [shelf, hpf];
}
/** Energy of K-weighted signal per 100 ms sub-block (summed over channels; mono counts twice = dual mono). */
function kSubblocks(s, sr) {
  const [c1, c2] = kCoefs(sr);
  const hop = Math.round(sr * 0.1), n = len(s), nb = Math.floor(n / hop);
  const out = new Float64Array(Math.max(nb, 0));
  const w = s.ch.length === 1 ? 2 : 1;
  for (const c of s.ch) {
    let z1 = 0, z2 = 0, y1 = 0, y2 = 0;
    const [b0, b1, b2, a1, a2] = c1, [d0, d1, d2, e1, e2] = c2;
    for (let b = 0; b < nb; b++) {
      let acc = 0;
      const end = (b + 1) * hop;
      for (let i = b * hop; i < end; i++) {
        const v = c[i];
        const t = b0 * v + z1; z1 = b1 * v - a1 * t + z2; z2 = b2 * v - a2 * t;
        const u = d0 * t + y1; y1 = d1 * t - e1 * u + y2; y2 = d2 * t - e2 * u;
        acc += u * u;
      }
      out[b] += w * acc / hop;
    }
  }
  return out;
}
function integratedFromSub(sub) {
  const blocks = [];
  for (let i = 0; i + 4 <= sub.length; i++) blocks.push((sub[i] + sub[i + 1] + sub[i + 2] + sub[i + 3]) / 4);
  if (!blocks.length) return -Infinity;
  const L = (z) => -0.691 + 10 * Math.log10(z + 1e-20);
  let g1 = blocks.filter((z) => L(z) > -70);
  if (!g1.length) return -Infinity;
  const rel = L(g1.reduce((a, b) => a + b, 0) / g1.length) - 10;
  const g2 = g1.filter((z) => L(z) > rel);
  if (!g2.length) return -Infinity;
  return L(g2.reduce((a, b) => a + b, 0) / g2.length);
}
function lufs(s, sr) { return integratedFromSub(kSubblocks(s, sr)); }
function loudnessStats(s, sr) {
  const sub = kSubblocks(s, sr);
  const I = integratedFromSub(sub);
  const L = (z) => -0.691 + 10 * Math.log10(z + 1e-20);
  const st = [];
  for (let i = 0; i + 30 <= sub.length; i++) { let a = 0; for (let k = 0; k < 30; k++) a += sub[i + k]; st.push(L(a / 30)); }
  const g = st.filter((v) => v > -70);
  let lra = 0, stMax = -Infinity;
  if (g.length) {
    const mean = 10 * Math.log10(g.map((v) => Math.pow(10, (v + 0.691) / 10)).reduce((a, b) => a + b, 0) / g.length) - 0.691;
    const g2 = g.filter((v) => v > mean - 20).sort((a, b) => a - b);
    if (g2.length) lra = g2[Math.floor(0.95 * (g2.length - 1))] - g2[Math.floor(0.10 * (g2.length - 1))];
    stMax = Math.max(...g);
  }
  return { I, lra, stMax, shortTerm: st };
}

// ================================================================ true peak
// 4x interpolator: 128-tap Kaiser-windowed sinc (32 taps per phase), accurate up to ~0.45 fs
function besselI0(x) { let s = 1, t = 1; for (let k = 1; k < 30; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
const TP_N = 129, TP_D = 16; // odd length: phases land exactly on i + p/4
const TP_TAPS = (() => {
  const h = new Float64Array(TP_N), beta = 9, c = (TP_N - 1) / 2;
  for (let n = 0; n < TP_N; n++) {
    const t = (n - c) / 4, sinc = t === 0 ? 1 : Math.sin(Math.PI * t) / (Math.PI * t);
    const r = (n - c) / c, w = besselI0(beta * Math.sqrt(Math.max(0, 1 - r * r))) / besselI0(beta);
    h[n] = sinc * w;
  }
  const phases = [0, 1, 2, 3].map((p) => { const a = []; for (let k = p; k < TP_N; k += 4) a.push(h[k]); return Float64Array.from(a); });
  for (const ph of phases) { const sum = ph.reduce((x, y) => x + y, 0); for (let i = 0; i < ph.length; i++) ph[i] /= sum; }
  return phases;
})();
/** Per-sample max over the 4x oversampled signal (positions i, i+.25, i+.5, i+.75), linked across channels.
    Quiet regions (where no intersample over is possible) are skipped for speed. */
function oversampledPeaks(s) {
  const n = len(s), out = new Float32Array(n);
  let gp = 0;
  for (const c of s.ch) for (let i = 0; i < n; i++) { const v = c[i] < 0 ? -c[i] : c[i]; if (v > gp) gp = v; }
  const gate = gp * 0.2;
  for (const c of s.ch) {
    // running max of |x| over a 33-sample window, to know where to bother
    const B = 32, nb = Math.ceil(n / B), bm = new Float32Array(nb);
    for (let i = 0; i < n; i++) { const v = c[i] < 0 ? -c[i] : c[i]; const b = (i / B) | 0; if (v > bm[b]) bm[b] = v; }
    for (let i = 0; i < n; i++) {
      let m = c[i] < 0 ? -c[i] : c[i];
      const b = (i / B) | 0;
      const near = Math.max(bm[b], b > 0 ? bm[b - 1] : 0, b + 1 < nb ? bm[b + 1] : 0);
      if (near > gate) {
        for (let p = 1; p < 4; p++) {
          const h = TP_TAPS[p], T = h.length;
          let acc = 0;
          const j0 = i + TP_D;
          if (j0 - T + 1 >= 0 && j0 < n) { for (let k = 0; k < T; k++) acc += h[k] * c[j0 - k]; }
          else { for (let k = 0; k < T; k++) { const j = j0 - k; if (j >= 0 && j < n) acc += h[k] * c[j]; } }
          const v = acc < 0 ? -acc : acc;
          if (v > m) m = v;
        }
      }
      if (m > out[i]) out[i] = m;
    }
  }
  return out;
}
function truePeakDb(s) { const p = oversampledPeaks(s); let m = 0; for (let i = 0; i < p.length; i++) if (p[i] > m) m = p[i]; return linToDb(m); }

// ====================================================================== FFT
const fftCache = new Map();
function fftTables(n) {
  if (fftCache.has(n)) return fftCache.get(n);
  const rev = new Uint32Array(n), bits = Math.log2(n);
  for (let i = 0; i < n; i++) { let r = 0, x = i; for (let b = 0; b < bits; b++) { r = (r << 1) | (x & 1); x >>= 1; } rev[i] = r; }
  const cos = new Float64Array(n / 2), sin = new Float64Array(n / 2);
  for (let i = 0; i < n / 2; i++) { cos[i] = Math.cos(2 * Math.PI * i / n); sin[i] = -Math.sin(2 * Math.PI * i / n); }
  const t = { rev, cos, sin };
  fftCache.set(n, t);
  return t;
}
function fft(re, im, inverse = false) {
  const n = re.length, { rev, cos, sin } = fftTables(n);
  for (let i = 0; i < n; i++) { const j = rev[i]; if (j > i) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
  for (let size = 2; size <= n; size <<= 1) {
    const half = size >> 1, step = n / size;
    for (let i = 0; i < n; i += size) {
      for (let j = 0, k = 0; j < half; j++, k += step) {
        const wr = cos[k], wi = inverse ? -sin[k] : sin[k];
        const a = i + j, b = a + half;
        const tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
        re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
      }
    }
  }
  if (inverse) for (let i = 0; i < n; i++) { re[i] /= n; im[i] /= n; }
}
/** Averaged power spectrum (Welch, Hann) of a mono array. */
function spectrum(x, sr, nfft = 8192, maxSegs = 160) {
  const hopN = nfft / 2, segs = Math.max(1, Math.floor((x.length - nfft) / hopN));
  const pick = Math.min(segs, maxSegs), pow = new Float64Array(nfft / 2 + 1);
  const win = new Float64Array(nfft);
  for (let i = 0; i < nfft; i++) win[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / nfft);
  const re = new Float64Array(nfft), im = new Float64Array(nfft);
  let used = 0;
  for (let k = 0; k < pick; k++) {
    const start = Math.floor(k * segs / pick) * hopN;
    if (start + nfft > x.length) break;
    let e = 0;
    for (let i = 0; i < nfft; i++) { re[i] = x[start + i] * win[i]; im[i] = 0; e += re[i] * re[i]; }
    if (e < 1e-10) continue;
    fft(re, im);
    for (let i = 0; i <= nfft / 2; i++) pow[i] += re[i] * re[i] + im[i] * im[i];
    used++;
  }
  if (used) for (let i = 0; i < pow.length; i++) pow[i] /= used;
  return { pow, df: sr / nfft, used };
}
function bandDb(sp, lo, hi) {
  let a = 0, n = 0;
  const i0 = Math.max(1, Math.floor(lo / sp.df)), i1 = Math.min(sp.pow.length - 1, Math.ceil(hi / sp.df));
  for (let i = i0; i <= i1; i++) { a += sp.pow[i]; n++; }
  return 10 * Math.log10(a / Math.max(1, n) + 1e-20);
}
const THIRD_OCT = [25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000];
function thirdOctave(sp) { const k = Math.pow(2, 1 / 6); return THIRD_OCT.map((f) => bandDb(sp, f / k, f * k)); }

/** Overlap-add FFT convolution (used for reverb when no faster renderer is available). */
function convolve(x, ir) {
  let M = 1; while (M < ir.length * 2) M <<= 1;
  const B = M - ir.length + 1, out = new Float32Array(x.length);
  const hr = new Float64Array(M), hi = new Float64Array(M);
  hr.set(ir); fft(hr, hi);
  const re = new Float64Array(M), im = new Float64Array(M);
  for (let s = 0; s < x.length; s += B) {
    re.fill(0); im.fill(0);
    const n = Math.min(B, x.length - s);
    for (let i = 0; i < n; i++) re[i] = x[s + i];
    fft(re, im);
    for (let i = 0; i < M; i++) { const r = re[i] * hr[i] - im[i] * hi[i], j = re[i] * hi[i] + im[i] * hr[i]; re[i] = r; im[i] = j; }
    fft(re, im, true);
    for (let i = 0; i < M && s + i < x.length; i++) out[s + i] += re[i];
  }
  return out;
}

// ============================================================ dynamics
function framesRmsDb(s, hop) {
  const m = monoOf(s), nf = Math.floor(m.length / hop), out = new Float32Array(Math.max(1, nf));
  for (let f = 0; f < nf; f++) { let a = 0; for (let i = f * hop; i < (f + 1) * hop; i++) a += m[i] * m[i]; out[f] = linToDb(Math.sqrt(a / hop)); }
  return out;
}
function gcOver(x, th, ratio, knee) {
  const d = x - th, k = 1 - 1 / ratio;
  if (2 * d < -knee) return 0;
  if (2 * Math.abs(d) <= knee) return k * (d + knee / 2) * (d + knee / 2) / (2 * knee);
  return k * d;
}
/** Feed-forward compressor that finds its own threshold to give ~targetGr dB of reduction on the loud parts. */
function compressToGR(s, sr, ratio, attMs, relMs, targetGr, knee = 6) {
  const n = len(s), B = 16, nb = Math.ceil(n / B);
  const blk = new Float32Array(nb);
  for (const c of s.ch) for (let i = 0; i < n; i++) { const v = c[i] < 0 ? -c[i] : c[i]; const b = (i / B) | 0; if (v > blk[b]) blk[b] = v; }
  const bdb = new Float32Array(nb);
  let pk = -120;
  for (let b = 0; b < nb; b++) { bdb[b] = linToDb(blk[b]); if (bdb[b] > pk) pk = bdb[b]; }
  const hop = Math.max(B, Math.round(sr * 0.05)), fr = framesRmsDb(s, hop);
  let top = -120; for (const v of fr) if (v > top) top = v;
  const loud = new Uint8Array(nb);
  for (let b = 0; b < nb; b++) { const f = Math.min(fr.length - 1, Math.floor(b * B / hop)); loud[b] = fr[f] > top - 10 && fr[f] > -70 ? 1 : 0; }
  const aA = Math.exp(-B / (attMs * 1e-3 * sr)), aR = Math.exp(-B / (relMs * 1e-3 * sr));
  const grFor = (th) => {
    let y = 0, sum = 0, cnt = 0;
    for (let b = 0; b < nb; b++) {
      const xl = gcOver(bdb[b], th, ratio, knee);
      y = xl > y ? aA * y + (1 - aA) * xl : aR * y + (1 - aR) * xl;
      if (loud[b]) { sum += y; cnt++; }
    }
    return cnt ? sum / cnt : 0;
  };
  let lo = pk - 45, hi = pk, th = hi, got = 0;
  for (let it = 0; it < 14; it++) {
    const mid = (lo + hi) / 2, g = grFor(mid);
    th = mid; got = g;
    if (g > targetGr) lo = mid; else hi = mid;
  }
  // apply at full rate
  const sA = Math.exp(-1 / (attMs * 1e-3 * sr)), sR = Math.exp(-1 / (relMs * 1e-3 * sr));
  const lowest = th - knee / 2, lowestLin = dbToLin(lowest);
  let y = 0;
  const chs = s.ch;
  for (let i = 0; i < n; i++) {
    let x = 0;
    for (let c = 0; c < chs.length; c++) { const v = chs[c][i] < 0 ? -chs[c][i] : chs[c][i]; if (v > x) x = v; }
    const xl = x > lowestLin ? gcOver(20 * Math.log10(x), th, ratio, knee) : 0;
    if (xl === 0 && y < 1e-4) { y = 0; continue; }
    y = xl > y ? sA * y + (1 - sA) * xl : sR * y + (1 - sR) * xl;
    if (y > 1e-4) { const g = Math.pow(10, -y / 20); for (let c = 0; c < chs.length; c++) chs[c][i] *= g; }
  }
  return { threshold: th, gr: got };
}
function blockEnv(x, sr, block, attMs, relMs) {
  const nb = Math.ceil(x.length / block), env = new Float32Array(nb);
  const aA = 1 - Math.exp(-block / (attMs * 1e-3 * sr)), aR = 1 - Math.exp(-block / (relMs * 1e-3 * sr));
  let g = 0;
  for (let b = 0; b < nb; b++) {
    let p = 0; const end = Math.min(x.length, (b + 1) * block);
    for (let i = b * block; i < end; i++) { const v = x[i] < 0 ? -x[i] : x[i]; if (v > p) p = v; }
    g += (p - g) * (p > g ? aA : aR);
    env[b] = g;
  }
  return env;
}
function blocksToSamples(gb, block, n) {
  const out = new Float32Array(n);
  for (let i = 0; i < n; i++) {
    const pos = (i - block / 2) / block, b0 = Math.floor(pos), t = pos - b0;
    const a = gb[clamp(b0, 0, gb.length - 1)], b = gb[clamp(b0 + 1, 0, gb.length - 1)];
    out[i] = a + (b - a) * t;
  }
  return out;
}
/** Duck `s` whenever `key` hits (kick -> 808 sidechain). */
function duck(s, sr, key, depthDb) {
  if (depthDb <= 0) return 0;
  const block = 32, env = blockEnv(monoOf(key), sr, block, 1, 100);
  const act = Array.from(env).filter((v) => v > 1e-4).sort((a, b) => a - b);
  const ref = act.length ? act[Math.floor(act.length * 0.95)] : 1;
  const gb = new Float32Array(env.length);
  let hits = 0, cnt = 0;
  for (let b = 0; b < env.length; b++) {
    const amt = clamp(env[b] / (ref + 1e-12), 0, 1), gr = depthDb * amt;
    gb[b] = dbToLin(-gr);
    if (amt > 0.8) { hits += gr; cnt++; }
  }
  const g = blocksToSamples(gb, block, len(s));
  for (const c of s.ch) for (let i = 0; i < c.length; i++) c[i] *= g[i];
  return cnt ? hits / cnt : 0;
}
/** Split-band de-esser (zero-phase band so subtraction is clean). */
function deess(s, sr, maxDb = 6, ratio = 4) {
  const band = copySig(s);
  filt(band, [biquad('hp', 5000, 0.707, 0, sr), biquad('lp', Math.min(10000, sr * 0.45), 0.707, 0, sr)], true);
  const block = 32, env = blockEnv(monoOf(band), sr, block, 1, 60);
  const act = Array.from(env).filter((v) => v > 1e-5).sort((a, b) => a - b);
  if (act.length < 10) return 0;
  const thr = linToDb(act[Math.floor(act.length * 0.85)]);
  const gb = new Float32Array(env.length);
  let tot = 0, cnt = 0;
  for (let b = 0; b < env.length; b++) {
    const gr = Math.min(maxDb, Math.max(0, linToDb(env[b]) - thr) * (1 - 1 / ratio));
    gb[b] = dbToLin(-gr);
    if (gr > 0.5) { tot += gr; cnt++; }
  }
  const g = blocksToSamples(gb, block, len(s));
  for (let c = 0; c < s.ch.length; c++) { const x = s.ch[c], bb = band.ch[c]; for (let i = 0; i < x.length; i++) x[i] -= bb[i] * (1 - g[i]); }
  return cnt ? tot / cnt : 0;
}
function softClip(s, shaveDb) {
  if (shaveDb <= 0) return 0;
  const before = peakDb(s), pk = dbToLin(before);
  if (pk < 1e-9) return 0;
  // find drive d so the peak drops by shaveDb: tanh(d)/d = 10^(-shave/20)
  const want = dbToLin(-shaveDb);
  let lo = 1e-3, hi = 20;
  for (let it = 0; it < 50; it++) { const mid = (lo + hi) / 2; if (Math.tanh(mid) / mid > want) lo = mid; else hi = mid; }
  const d = (lo + hi) / 2;
  for (const c of s.ch) for (let i = 0; i < c.length; i++) c[i] = Math.tanh(c[i] * d / pk) * pk / d;
  return before - peakDb(s);
}
// 2x oversampled waveshaper (keeps saturation from aliasing)
const HB = (() => { const N = 31, h = new Float64Array(N); let s = 0;
  for (let n = 0; n < N; n++) { const t = n - 15; const sinc = t === 0 ? 0.5 : (t % 2 === 0 ? 0 : Math.sin(Math.PI * t / 2) / (Math.PI * t));
    const w = 0.42 - 0.5 * Math.cos(2 * Math.PI * n / (N - 1)) + 0.08 * Math.cos(4 * Math.PI * n / (N - 1)); h[n] = sinc * w; s += h[n]; }
  for (let n = 0; n < N; n++) h[n] /= s; return h; })();
function shapeOversampled(x, fn) {
  // polyphase 2x: up-sampled signal is x at even positions, zeros at odd ones; HB taps at odd offsets
  // from the centre are zero except the centre tap, so both filters only touch half the taps.
  const n = x.length, N = HB.length, D = 15, tmp = new Float32Array(n * 2);
  const evenTaps = [], oddTaps = [];
  for (let k = 0; k < N; k++) { if (HB[k] === 0) continue; ((k - D) % 2 === 0 ? evenTaps : oddTaps).push(k); }
  for (let i = 0; i < n * 2; i++) {
    let a = 0;
    // up[j] = 2*x[j/2] for even j; j = i - k + D must be even
    const list = ((i + D) % 2 === 0) ? evenTaps : oddTaps;
    for (let t = 0; t < list.length; t++) { const k = list[t], j = i - k + D; if (j >= 0 && j < n * 2) a += HB[k] * 2 * x[j >> 1]; }
    tmp[i] = fn(a);
  }
  const nz = []; for (let k = 0; k < N; k++) if (HB[k] !== 0) nz.push(k);
  for (let i = 0; i < n; i++) {
    let a = 0; const ii = 2 * i;
    for (let t = 0; t < nz.length; t++) { const k = nz[t], j = ii - k + D; if (j >= 0 && j < n * 2) a += HB[k] * tmp[j]; }
    x[i] = a;
  }
}
function saturate(s, amount, drive = 2.0) {
  if (amount <= 0) return;
  let pk = dbToLin(peakDb(s)) + 1e-9;
  for (const c of s.ch) {
    const wet = new Float32Array(c);
    shapeOversampled(wet, (v) => Math.tanh(v / pk * drive) * pk / drive * 1.3);
    for (let i = 0; i < c.length; i++) c[i] = c[i] * (1 - amount) + wet[i] * amount;
  }
}
function distort(s, driveDb) {
  const g = dbToLin(driveDb);
  for (const c of s.ch) shapeOversampled(c, (v) => Math.tanh(v * g));
}
function chorus(s, sr, mix, depth = 0.2) {
  if (mix <= 0) return;
  ensureStereo(s);
  const base = 0.007 * sr, dep = depth * 0.004 * sr;
  s.ch.forEach((c, ci) => {
    const dry = new Float32Array(c), rate = ci ? 0.93 : 0.8, ph = ci ? Math.PI / 2 : 0;
    for (let i = 0; i < c.length; i++) {
      const d = base + dep * (0.5 + 0.5 * Math.sin(2 * Math.PI * rate * i / sr + ph));
      const p = i - d, i0 = Math.floor(p), t = p - i0;
      const v = i0 >= 0 && i0 + 1 < c.length ? dry[i0] * (1 - t) + dry[i0 + 1] * t : 0;
      c[i] = dry[i] * (1 - mix * 0.5) + v * mix;
    }
  });
}
function setWidth(s, w) {
  ensureStereo(s);
  const [L, R] = s.ch;
  for (let i = 0; i < L.length; i++) { const m = (L[i] + R[i]) * 0.5, d = (L[i] - R[i]) * 0.5 * w; L[i] = m + d; R[i] = m - d; }
}
function pan(s, p) {
  ensureStereo(s);
  const a = (clamp(p, -1, 1) + 1) * Math.PI / 4, gl = Math.cos(a) * Math.SQRT2, gr = Math.sin(a) * Math.SQRT2;
  const [L, R] = s.ch;
  for (let i = 0; i < L.length; i++) { L[i] *= gl; R[i] *= gr; }
}
function monoBelow(s, sr, f) {
  ensureStereo(s);
  const [L, R] = s.ch, side = new Float32Array(L.length);
  for (let i = 0; i < L.length; i++) side[i] = (L[i] - R[i]) * 0.5;
  for (const c of butter('hp', f, 4, sr)) runBiquad(side, c);
  for (let i = 0; i < L.length; i++) { const m = (L[i] + R[i]) * 0.5; L[i] = m + side[i]; R[i] = m - side[i]; }
}
function sideGainAbove(s, sr, f, g) {
  if (Math.abs(g - 1) < 1e-3) return;
  ensureStereo(s);
  const [L, R] = s.ch, side = new Float32Array(L.length);
  for (let i = 0; i < L.length; i++) side[i] = (L[i] - R[i]) * 0.5;
  for (const c of butter('hp', f, 2, sr)) runBiquad(side, c);
  for (let i = 0; i < L.length; i++) { const extra = side[i] * (g - 1); L[i] += extra; R[i] -= extra; }
}
function lr4Split(s, sr, f) {
  const low = copySig(s), high = copySig(s);
  const l2 = biquad('lp', f, 0.70710678, 0, sr), h2 = biquad('hp', f, 0.70710678, 0, sr);
  filt(low, [l2, l2]); filt(high, [h2, h2]);
  return [low, high];
}
function matchLufs(s, sr, target) {
  const cur = lufs(s, sr);
  if (!isFinite(cur)) return 0;
  scale(s, dbToLin(target - cur));
  return target - cur;
}

/** Look-ahead brickwall limiter gain on oversampled peaks: returns per-sample gain (without the input gain). */
function limiterGain(n, sr, ceilingDb, releaseMs, pkArr, gainLin) {
  const ceil = dbToLin(ceilingDb), B = 16, nb = Math.ceil(n / B);
  const req = new Float32Array(nb).fill(1);
  for (let i = 0; i < n; i++) { const p = pkArr[i] * gainLin; if (p > ceil) { const r = ceil / p, b = (i / B) | 0; if (r < req[b]) req[b] = r; } }
  const L = Math.max(1, Math.ceil(0.005 * sr / B));
  const m = new Float32Array(nb);
  const dq = new Int32Array(nb + L + 2); let qh = 0, qt = 0; // monotonic deque over [b, b+L]
  for (let b = nb - 1 + L; b >= 0; b--) {
    if (b < nb) { while (qt > qh && req[dq[qt - 1]] >= req[b]) qt--; dq[qt++] = b; }
    while (qt > qh && dq[qh] > b + L) qh++;
    if (b < nb) m[b] = qt > qh ? req[dq[qh]] : 1;
  }
  const rc = 1 - Math.exp(-B / (releaseMs * 1e-3 * sr));
  const g = new Float32Array(nb);
  let cur = 1;
  for (let b = 0; b < nb; b++) { cur += (1 - cur) * rc; if (m[b] < cur) cur = m[b]; g[b] = cur; }
  const gs = new Float32Array(nb);
  let acc = g[0] * (L + 1);
  for (let b = 0; b < nb; b++) { if (b > 0) acc += g[b] - (b - L - 1 < 0 ? g[0] : g[b - L - 1]); gs[b] = acc / (L + 1); }
  for (let b = 0; b < nb - 1; b++) if (gs[b + 1] < gs[b]) gs[b] = gs[b + 1];
  let maxGr = 0, sumGr = 0, cntGr = 0;
  for (let b = 0; b < nb; b++) { const d = -linToDb(gs[b]); if (d > maxGr) maxGr = d; if (d > 0.1) { sumGr += d; cntGr++; } }
  return { gain: blocksToSamples(gs, B, n), maxGr, avgGr: cntGr ? sumGr / cntGr : 0 };
}
function kWeighted(s, sr) {
  const k = kCoefs(sr), out = copySig(s);
  for (const c of out.ch) { runBiquad(c, k[0]); runBiquad(c, k[1]); }
  return out;
}
function lufsFromK(kx, sr, gainLin, gain) {
  const hop = Math.round(sr * 0.1), n = len(kx), nb = Math.floor(n / hop), sub = new Float64Array(nb), w = kx.ch.length === 1 ? 2 : 1;
  for (const c of kx.ch) for (let b = 0; b < nb; b++) { let a = 0; for (let i = b * hop; i < (b + 1) * hop; i++) { const v = c[i] * gain[i]; a += v * v; } sub[b] += w * a * gainLin * gainLin / hop; }
  return integratedFromSub(sub);
}
function limitToLufs(s, sr, target, ceilingDb, releaseMs = 80) {
  const n = len(s), pk = oversampledPeaks(s), kx = kWeighted(s, sr);
  let lo = -24, hi = 30, best = null;
  for (let it = 0; it < 16; it++) {
    const gdb = (lo + hi) / 2, gl = dbToLin(gdb);
    const lg = limiterGain(n, sr, ceilingDb, releaseMs, pk, gl);
    const L = lufsFromK(kx, sr, gl, lg.gain);
    if (!best || Math.abs(L - target) < Math.abs(best.L - target)) best = { gdb, L, ...lg };
    if (Math.abs(L - target) < 0.05) break;
    if (L < target) lo = gdb; else hi = gdb;
  }
  const apply = (b) => {
    const y = copySig(s), gl = dbToLin(b.gdb), ceil = dbToLin(ceilingDb);
    for (const c of y.ch) for (let i = 0; i < n; i++) { let v = c[i] * gl * b.gain[i]; if (v > ceil) v = ceil; else if (v < -ceil) v = -ceil; c[i] = v; }
    return y;
  };
  let y = apply(best), L = lufs(y, sr);
  if (Math.abs(L - target) > 0.1) { // one exact correction step
    const g2 = best.gdb + (target - L), gl = dbToLin(g2);
    const lg = limiterGain(n, sr, ceilingDb, releaseMs, pk, gl);
    best = { gdb: g2, L: 0, ...lg }; y = apply(best); L = lufs(y, sr);
  }
  let tp = truePeakDb(y);
  if (tp > ceilingDb) { scale(y, dbToLin(ceilingDb - tp - 0.02)); tp = truePeakDb(y); L = lufs(y, sr); }
  return { y, inputGain: best.gdb, maxGr: best.maxGr, avgGr: best.avgGr, lufs: L, tp };
}

// ======================================================= space / effects
/** Synthesised stereo reverb impulse response (decaying, band-damped noise). */
function makeIR(kind, sr) {
  const cfg = kind === 'plate' ? { t60: 1.1, hiT60: 0.45, pre: 0.0, bright: 7000 } : { t60: 3.6, hiT60: 1.1, pre: 0.0, bright: 3800 };
  const n = Math.floor(sr * cfg.t60 * 1.15);
  let seed = kind === 'plate' ? 1234567 : 7654321;
  const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296 * 2 - 1; };
  const out = [new Float32Array(n), new Float32Array(n)];
  for (let c = 0; c < 2; c++) {
    const lo = new Float32Array(n), hiB = new Float32Array(n);
    for (let i = 0; i < n; i++) { const v = rnd(); lo[i] = v; hiB[i] = v; }
    for (const k of butter('lp', 2500, 2, sr)) runBiquad(lo, k);
    for (const k of butter('hp', 2500, 2, sr)) runBiquad(hiB, k);
    for (let i = 0; i < n; i++) {
      const t = i / sr;
      const fade = Math.min(1, t / 0.008);
      const eLo = Math.pow(10, -3 * t / cfg.t60), eHi = Math.pow(10, -3 * t / cfg.hiT60);
      out[c][i] = (lo[i] * eLo + hiB[i] * eHi * 0.7) * fade;
    }
    for (const k of butter('lp', cfg.bright, 2, sr)) runBiquad(out[c], k);
  }
  // normalise energy
  let e = 0; for (const c of out) for (let i = 0; i < n; i++) e += c[i] * c[i];
  const g = 1 / Math.sqrt(e / 2 + 1e-20);
  for (const c of out) for (let i = 0; i < n; i++) c[i] *= g;
  return out;
}
function pingpong(s, sr, delayS, fb = 0.25, repeats = 8) {
  const m = monoOf(s), n = m.length, out = zeros(n, 2), d = Math.round(delayS * sr);
  if (d <= 0 || d >= n) return out;
  for (let k = 1; k <= repeats; k++) {
    const sh = k * d; if (sh >= n) break;
    const c = out.ch[(k + 1) % 2], g = Math.pow(fb, k - 1);
    for (let i = sh; i < n; i++) c[i] += m[i - sh] * g;
  }
  hp(out, 200, sr, 2); lp(out, 5000, sr, 2);
  return out;
}

// ============================================================ analysis
const ROLES = {
  kick: 'Kick', snare: 'Snare / Clap', hats: 'Hi-hats', openhat: 'Open hat / Cymbal', perc: 'Percussion', '808': '808',
  bass: 'Bass (non-808)', keys: 'Keys / Synth / Guitar', bells: 'Bells / Plucks', pad: 'Pad / Atmosphere',
  vox_lead: 'Lead vocal', vox_back: 'Backing vocal / Doubles', adlib: 'Ad-libs', beat: 'Full beat (2-track)',
  fx: 'FX / Risers', other: 'Other', fullmix: 'Finished mix (master only)',
};
const KEYWORDS = [
  ['fullmix', /\b(master|premaster|full ?mix|final mix|bounce|mixdown)\b/],
  ['beat', /\b(beat|instrumental|inst|instr|2 ?trk|2 ?track|two ?track)\b/],
  ['adlib', /(ad ?libs?|adlib|\badl\b)/],
  ['vox_back', /(bgv|\bbvs?\b|backing|background|harmon|double|\bdbl\b|stack|\bchoir\b)/],
  ['vox_lead', /(vox|vocal|\bvoc\b|\blead vo|\bverse\b|\bhook\b|\brap\b|\bvo\b|\bmain\b)/],
  ['808', /808/],
  ['kick', /(kick|\bkik\b|\bbd\b|bassdrum|bass drum)/],
  ['snare', /(snare|\bsnr\b|clap|\brim\b|rimshot)/],
  ['openhat', /(open ?hat|\boh\b|cymbal|crash|\bride\b)/],
  ['hats', /(hat|\bhh\b|hihat|hi hat)/],
  ['perc', /(perc|shaker|tamb|conga|bongo|\btoms?\b|snap|block|cowbell)/],
  ['bass', /(bass|\bsub\b)/],
  ['bells', /(bell|glock|celest|mallet|marimba|music ?box|pluck|kalimba|xylo)/],
  ['pad', /(\bpad|atmo|ambien|drone|texture|\bair\b)/],
  ['fx', /(\bfx\b|\bsfx\b|riser|sweep|impact|noise|transition|vinyl|reverse|downlifter|uplifter)/],
  ['keys', /(piano|keys?\b|rhodes|organ|synth|guitar|\bgtr\b|melod|\bmel\b|chord|string|violin|cello|flute|sample|lead|arp|horn|brass|sax)/],
];
function roleFromName(name) {
  const n = name.replace(/\.[^.]+$/, '').toLowerCase().replace(/[_\-.()[\]]+/g, ' ');
  for (const [r, re] of KEYWORDS) if (re.test(n)) return r;
  return null;
}
function roleFromAudio(s, sr) {
  const m = monoOf(s);
  let mx = 0; for (let i = 0; i < m.length; i++) if (Math.abs(m[i]) > mx) mx = Math.abs(m[i]);
  if (mx < 1e-6) return 'other';
  const sp = spectrum(m, sr, 4096, 80);
  let tot = 0, sub = 0, high = 0, cen = 0;
  sp.pow.forEach((p, i) => { const f = i * sp.df; tot += p; cen += p * f; if (f < 150) sub += p; if (f > 5000) high += p; });
  sub /= tot + 1e-20; high /= tot + 1e-20; cen /= tot + 1e-20;
  const fr = framesRmsDb(s, Math.round(sr * 0.02));
  let top = -120; for (const v of fr) if (v > top) top = v;
  const act = Array.from(fr).filter((v) => v > top - 50), duty = act.length ? act.filter((v) => v > top - 20).length / act.length : 0;
  if (sub > 0.55) return duty < 0.25 ? 'kick' : '808';
  if (high > 0.5) return 'hats';
  if (cen < 2000 && sub > 0.2) return 'beat';
  return 'other';
}
function resonances(s, sr, fmin = 150, fmax = 8000, maxCuts = 2) {
  const sp = spectrum(monoOf(s), sr, 8192, 120);
  if (!sp.used) return [];
  const db = Array.from(sp.pow, (p) => 10 * Math.log10(p + 1e-20));
  const i0 = Math.ceil(fmin / sp.df), i1 = Math.floor(fmax / sp.df), ex = [];
  for (let i = i0; i <= i1; i++) {
    const f = i * sp.df, a = Math.floor(f / Math.pow(2, 1 / 6) / sp.df), b = Math.ceil(f * Math.pow(2, 1 / 6) / sp.df);
    const w = db.slice(a, b + 1).sort((x, y) => x - y);
    ex.push([f, db[i] - w[Math.floor(w.length / 2)], i]);
  }
  const peaks = ex.filter((e, k) => e[1] > 6 && (k === 0 || e[1] >= ex[k - 1][1]) && (k === ex.length - 1 || e[1] >= ex[k + 1][1]));
  peaks.sort((a, b) => b[1] - a[1]);
  const chosen = [];
  for (const [f, h] of peaks) {
    if (chosen.every((c) => Math.abs(Math.log2(f / c[0])) > 1 / 3)) chosen.push([f, -Math.min(3, Math.round((h - 4) * 5) / 10)]);
    if (chosen.length >= maxCuts) break;
  }
  return chosen;
}
function estimateBpm(s, sr) {
  const m = monoOf(s), hop = 512, nf = Math.floor(m.length / hop);
  if (nf < 50) return 140;
  const fr = new Float64Array(nf);
  for (let f = 0; f < nf; f++) { let a = 0; for (let i = f * hop; i < (f + 1) * hop; i++) a += m[i] * m[i]; fr[f] = Math.sqrt(a / hop + 1e-12); }
  const on = new Float64Array(nf); let mean = 0;
  for (let f = 1; f < nf; f++) { on[f] = Math.max(0, Math.log(fr[f] + 1e-6) - Math.log(fr[f - 1] + 1e-6)); mean += on[f]; }
  mean /= nf; for (let f = 0; f < nf; f++) on[f] -= mean;
  const frate = sr / hop, lagMin = Math.floor(60 * frate / 180), lagMax = Math.ceil(60 * frate / 70);
  const ac = (lag) => { let a = 0; for (let f = 0; f + lag < nf; f++) a += on[f] * on[f + lag]; return a; };
  const cache = new Map(); const A = (l) => { if (!cache.has(l)) cache.set(l, ac(l)); return cache.get(l); };
  const a0 = A(0) + 1e-12;
  let best = lagMin, bestS = -Infinity;
  for (let l = lagMin; l <= lagMax; l++) {
    let sc = 0; for (const k of [1, 2, 3, 4]) { const j = Math.round(l * k); if (j < nf) sc += A(j) / a0 / Math.sqrt(k); }
    if (sc > bestS) { bestS = sc; best = l; }
  }
  let bpm = 60 * frate / best;
  while (bpm < 85) bpm *= 2;
  while (bpm > 170) bpm /= 2;
  return Math.round(bpm * 10) / 10;
}

// ================================================================ styles
const PTOWN = {
  kick: { target: -17.5, hp: 30, eq: [['peak', 300, -3, 1.4], ['peak', 65, 2, 1.0], ['hs', 4000, 2, 0.7]], clip: 3.0, mono: true, bus: 'drum' },
  snare: { target: -19.5, hp: 170, lp: 13000, eq: [['peak', 500, -3, 1.4]], resonance: 400, drive: 0.2, comp: [4, 15, 60, 2.5], sends: { plate: 0.2, drown: 0.1 }, bus: 'drum' },
  hats: { target: -25, hp: 450, lp: 15000, eq: [['peak', 7000, -2.5, 1.4]], comp: [3, 5, 40, 2], pan: 0.06, bus: 'drum' },
  openhat: { target: -26, hp: 450, lp: 12000, eq: [['peak', 7000, -2.5, 1.4]], comp: [3, 5, 40, 1.5], pan: -0.22, bus: 'drum' },
  perc: { target: -25, hp: 300, lp: 12000, pan: 0.45, altPan: true, sends: { plate: 0.1 }, bus: 'drum' },
  '808': { target: -16.5, hp: 28, hpOrder: 8, eq: [['peak', 250, -2, 1.4]], comp: [4, 1, 100, 2], duck: true, clip: 2.0, grit: 0.3, mono: true, kickNotch: true },
  bass: { target: -17.5, hp: 28, hpOrder: 8, eq: [['peak', 250, -2, 1.4]], comp: [4, 5, 100, 2], duck: true, clip: 1.0, mono: true, kickNotch: true },
  keys: { target: -21, hp: 140, lp: 10000, eq: [['peak', 350, -3, 1.4]], chorus: 0.25, drive: 0.15, width: 1.3, unmask: true, sends: { drown: 0.4, plate: 0.1, delay: 0.15 }, bus: 'keys' },
  bells: { target: -23, hp: 220, lp: 13000, chorus: 0.25, pan: 0.2, width: 1.2, unmask: true, sends: { drown: 0.3, delay: 0.15 }, bus: 'keys' },
  pad: { target: -25, hp: 260, lp: 7000, width: 1.4, unmask: true, sends: { drown: 0.5 }, bus: 'keys' },
  vox_lead: { target: -16, hp: 110, eq: [['peak', 300, -3, 1.4], ['hs', 9000, 1, 0.7]], resonance: 150, deess: 6, comp: [4, 5, 80, 5], mono: true, sends: { plate: 0.12, delay: 0.1 }, bus: 'vox' },
  vox_back: { target: -22, hp: 150, eq: [['peak', 300, -3, 1.4], ['hs', 10000, -2, 0.7]], resonance: 150, deess: 6, comp: [4, 5, 80, 4], width: 1.5, sends: { plate: 0.15, drown: 0.15 }, bus: 'vox' },
  adlib: { target: -22.5, hp: 200, lp: 12000, eq: [['peak', 300, -3, 1.4]], deess: 6, comp: [4, 5, 80, 4], pan: 0.3, altPan: true, mono: true, sends: { delay: 0.25, plate: 0.15 }, bus: 'vox' },
  beat: { target: -16.5, hp: 25, unmask: true },
  fx: { target: -27, hp: 200, lp: 12000, width: 1.3, sends: { drown: 0.2 } },
  other: { target: -22, hp: 40 },
};
const BUS_PTOWN = { drum: { comp: [2, 10, 100, 1.5] }, keys: { hp: 90, lp: 14000, tape: 0.15 }, vox: { comp: [2.5, 10, 120, 2], eq: [['peak', 250, -2, 1.4]] } };
const MASTER_PTOWN = { hp: 24, monoBelow: 150, lowComp: [3, 30, 150, 2], midComp: [2, 20, 120, 1], highComp: [2, 5, 80, 1.5], glue: [2, 30, 200, 1.5], topShelf: ['hs', 15000, -1.5, 0.7], release: 80, clip: 1.0 };
function deep(o) { return JSON.parse(JSON.stringify(o)); }
function styleOf(name) {
  let roles = deep(PTOWN), bus = deep(BUS_PTOWN), master = deep(MASTER_PTOWN);
  if (name === 'clean') {
    for (const r of Object.values(roles)) { r.clip = 0; r.grit = 0; r.chorus = 0; r.drive = 0; if (r.lp) r.lp = Math.max(r.lp, 16000); if (r.sends) for (const k in r.sends) r.sends[k] *= 0.6; }
    bus.keys.tape = 0; bus.keys.lp = 18000; master.topShelf = null; master.monoBelow = 120; master.clip = 0.5;
  } else if (name === 'bright') {
    for (const r of Object.values(roles)) { r.clip = Math.min(r.clip || 0, 1.5); r.grit = (r.grit || 0) * 0.5; if (r.lp) r.lp = Math.max(r.lp, 16000); }
    roles.vox_lead.eq = [['peak', 300, -2.5, 1.4], ['peak', 3500, 1.5, 0.9], ['hs', 10000, 2.5, 0.7]];
    roles.vox_back.eq = [['peak', 300, -3, 1.4], ['hs', 10000, 1, 0.7]];
    roles.vox_lead.sends = { plate: 0.14, delay: 0.08 };
    bus.keys.lp = 18000; bus.keys.tape = 0.08;
    master.topShelf = ['hs', 12000, 1.5, 0.7]; master.monoBelow = 120;
  }
  return { roles, bus, master };
}
const STYLE_NAMES = { ptown: 'PTOWN GHOST (idowhatever template)', clean: 'Clean / Neutral', bright: 'Bright & Modern' };

const ORDER = ['kick', 'snare', 'hats', 'openhat', 'perc', '808', 'bass', 'beat', 'keys', 'bells', 'pad', 'vox_lead', 'vox_back', 'adlib', 'fx', 'other', 'fullmix'];
const f1 = (v, u = '') => (isFinite(v) ? v.toFixed(1) + u : 'n/a');
const sgn = (v) => (v >= 0 ? '+' : '') + v.toFixed(1);

// ======================================================== stem processing
function processStem(st, sig, sr, cfg, ctx, S) {
  const L = st.log = [];
  const lu = lufs(sig, sr), pk = peakDb(sig);
  L.push(`Input: ${f1(lu, ' LUFS')}, peak ${f1(pk, ' dBFS')}${sig.ch.length === 1 ? ', mono' : ''}`);
  if (!isFinite(lu)) { L.push('Silent - skipped.'); return null; }
  if (pk > -0.1) L.push('Warning: peaks at 0 dBFS - this stem may already be clipped. Re-export it lower if you can.');
  const s = copySig(sig);
  if (cfg.mono && s.ch.length > 1) { toMono(s); L.push('Summed to mono: keeps the center solid and the low end focused.'); }
  if (cfg.hp) { const o = cfg.hpOrder || 4; hp(s, cfg.hp, sr, o); L.push(`High-pass ${cfg.hp} Hz (${o * 6} dB/oct): clears rumble below where this sound lives.`); }
  if (cfg.lp && cfg.lp < sr * 0.45) { lp(s, cfg.lp, sr, 2); L.push(`Low-pass ${cfg.lp} Hz (12 dB/oct): rolls the top off so it sits darker and out of the hats' way.`); }

  const bands = (cfg.eq || []).map((b) => b.slice());
  if (bands.length) L.push('EQ: ' + bands.map(([k, f, g, q]) => `${k === 'peak' ? '' : k === 'hs' ? 'high shelf ' : 'low shelf '}${sgn(g)} dB @ ${Math.round(f).toLocaleString()} Hz (Q ${q})`).join(', ') + '.');
  if (cfg.unmask && ctx.vocalProfile) {
    const cuts = unmaskCuts(s, sr, ctx.vocalProfile, st.role === 'beat' ? 3 : 2.5);
    for (const [f, g] of cuts) bands.push(['peak', f, g, 1.4]);
    if (cuts.length) L.push(`Unmasking: this part competes with the lead vocal at ${cuts.map(([f, g]) => `${Math.round(f).toLocaleString()} Hz (${sgn(g)} dB)`).join(' and ')} - carved a pocket so the vocal cuts through.`);
  }
  if (cfg.kickNotch && ctx.kickFreq) { bands.push(['peak', ctx.kickFreq, -2, 2.0]); L.push(`Kick notch: -2 dB @ ${Math.round(ctx.kickFreq)} Hz (the kick's fundamental) so kick and ${st.role} don't fight for the same frequency.`); }
  if (cfg.resonance) for (const [f, g] of resonances(s, sr, cfg.resonance)) { bands.push(['peak', f, g, 5]); L.push(`Resonance at ${Math.round(f).toLocaleString()} Hz -> notch ${sgn(g)} dB (Q 5): tames ringing / boxy room tone.`); }
  eq(s, sr, bands);

  if (cfg.deess) { const r = deess(s, sr, cfg.deess); L.push(`De-esser 5-10 kHz, max ${cfg.deess} dB, 4:1 -> avg ${f1(r)} dB off harsh S/T sounds.`); }
  if (cfg.chorus) { chorus(s, sr, cfg.chorus); L.push(`Chorus ${Math.round(cfg.chorus * 100)}% mix, 0.8 Hz: slight detune / blur at the edges.`); }
  if (cfg.drive) { saturate(s, cfg.drive); L.push(`Parallel saturation ${Math.round(cfg.drive * 100)}% (2x oversampled): harmonics and grit without crushing transients.`); }
  if (cfg.comp) { const [r, a, rl, gr] = cfg.comp; const res = compressToGR(s, sr, r, a, rl, gr); L.push(`Compressor ${r}:1, attack ${a} ms, release ${rl} ms, soft knee 6 dB, threshold ${f1(res.threshold)} dB -> ${f1(res.gr)} dB gain reduction on loud parts.`); }
  if (cfg.duck && ctx.kick && S.duckDb > 0) { const g = duck(s, sr, ctx.kick, S.duckDb); L.push(`Sidechain to kick: ducks up to ${f1(S.duckDb)} dB (1 ms attack / 100 ms release), avg ${f1(g)} dB on hits - kick punches through.`); }
  if (cfg.clip) { const d = softClip(s, cfg.clip); L.push(`Soft clipper shaving ~${f1(d)} dB off peaks: more weight at the same peak level.`); }
  if (cfg.grit) {
    const g = copySig(s);
    hp(g, 150, sr, 4); eq(g, sr, [['peak', 1500, 3, 1]]); distort(g, 18); lp(g, 8000, sr, 2);
    matchLufs(g, sr, lufs(s, sr) - 6); scale(g, cfg.grit / 0.3);
    if (s.ch.length === 1 && g.ch.length === 1) { const a = s.ch[0], b = g.ch[0]; for (let i = 0; i < a.length; i++) a[i] += b[i]; }
    else addInto(s, g);
    L.push('808 GRIT layer: copy high-passed at 150 Hz, +3 dB @ 1.5 kHz, distorted, low-passed 8 kHz, blended ~6 dB under the sub so it reads on phones.');
  }
  const tgt = cfg.target + (st.offsetDb || 0) + (S.groupOffsets[groupOf(st.role)] || 0);
  const gain = matchLufs(s, sr, tgt);
  L.push(`Level set to ${f1(tgt)} LUFS (gain ${sgn(gain)} dB)${st.offsetDb ? `, includes your ${sgn(st.offsetDb)} dB nudge` : ''}.`);
  let p = cfg.pan || 0;
  if (cfg.altPan) { const k = ctx.alt[st.role] || 0; ctx.alt[st.role] = k + 1; if (k % 2) p = -p; }
  if (cfg.width && cfg.width !== 1 && !cfg.mono) { setWidth(s, cfg.width); L.push(`Stereo width x${cfg.width}: pushes it to the edges, leaving the center for vocal / kick / 808.`); }
  if (p) { pan(s, p); L.push(`Pan ${Math.round(Math.abs(p) * 100)}% ${p > 0 ? 'right' : 'left'}.`); }
  return s;
}
function groupOf(role) {
  if (['vox_lead', 'vox_back', 'adlib'].includes(role)) return 'vocals';
  if (['kick', 'snare', 'hats', 'openhat', 'perc'].includes(role)) return 'drums';
  if (['808', 'bass'].includes(role)) return 'low';
  return 'music';
}
/** Where a melodic part and the lead vocal are both strong between 800 Hz and 6 kHz, cut the part a little. */
function vocalProfile(sig, sr) {
  const sp = spectrum(monoOf(sig), sr, 8192, 120);
  return THIRD_OCT.map((f) => [f, bandDb(sp, f / Math.pow(2, 1 / 6), f * Math.pow(2, 1 / 6))]);
}
function unmaskCuts(s, sr, voc, maxCut) {
  const sp = spectrum(monoOf(s), sr, 8192, 100);
  const mine = THIRD_OCT.map((f) => bandDb(sp, f / Math.pow(2, 1 / 6), f * Math.pow(2, 1 / 6)));
  const idx = THIRD_OCT.map((f, i) => i).filter((i) => THIRD_OCT[i] >= 800 && THIRD_OCT[i] <= 6300);
  const vMed = median(idx.map((i) => voc[i][1])), mMed = median(idx.map((i) => mine[i]));
  const scored = idx.map((i) => [THIRD_OCT[i], Math.min(voc[i][1] - vMed, mine[i] - mMed)]).filter((x) => x[1] > 0).sort((a, b) => b[1] - a[1]);
  const out = [];
  for (const [f, sc] of scored) {
    if (out.every((o) => Math.abs(Math.log2(f / o[0])) > 0.6)) out.push([f, -Math.min(maxCut, 1 + sc * 0.4)]);
    if (out.length >= 2) break;
  }
  if (!out.length) out.push([3000, -1.5]);
  return out.map(([f, g]) => [f, Math.round(g * 10) / 10]);
}
function median(a) { const b = a.slice().sort((x, y) => x - y); return b.length ? b[Math.floor(b.length / 2)] : 0; }
function kickFundamental(sig, sr) {
  const sp = spectrum(monoOf(sig), sr, 8192, 80);
  let best = 0, bp = -1;
  for (let i = Math.ceil(40 / sp.df); i <= Math.floor(120 / sp.df); i++) if (sp.pow[i] > bp) { bp = sp.pow[i]; best = i * sp.df; }
  return best || null;
}
function processBus(sig, sr, cfg) {
  const lines = [];
  if (cfg.hp) { hp(sig, cfg.hp, sr, 2); lines.push(`high-pass ${cfg.hp} Hz`); }
  if (cfg.lp && cfg.lp < sr * 0.45) { lp(sig, cfg.lp, sr, 2); lines.push(`low-pass ${cfg.lp} Hz`); }
  if (cfg.eq) { eq(sig, sr, cfg.eq); lines.push(cfg.eq.map(([, f, g]) => `${sgn(g)} dB @ ${f} Hz`).join(', ')); }
  if (cfg.tape) { saturate(sig, cfg.tape); lines.push(`tape-style saturation ${Math.round(cfg.tape * 100)}%`); }
  if (cfg.comp) {
    const pre = lufs(sig, sr), [r, a, rl, gr] = cfg.comp, res = compressToGR(sig, sr, r, a, rl, gr);
    matchLufs(sig, sr, pre);
    lines.push(`glue compressor ${r}:1, ${a} / ${rl} ms, ${f1(res.gr)} dB GR, makeup to original level`);
  }
  return lines;
}

/** Full multitrack mix. stems: [{name, role, offsetDb, sig}]. Returns {mixbus, printed?, report}. */
async function mix(stems, sr, S, hooks = {}) {
  const prog = hooks.progress || (() => {});
  const { roles, bus: busCfg } = styleOf(S.style);
  const n = Math.max(...stems.map((s) => len(s.sig))) + Math.round(3 * sr);
  const padded = stems.filter((s) => s.role !== 'mute').map((s) => {
    const ch = s.sig.ch.map((c) => { const a = new Float32Array(n); a.set(c); return a; });
    return { ...s, sig: { ch } };
  }).sort((a, b) => ORDER.indexOf(a.role) - ORDER.indexOf(b.role));
  const ctx = { alt: {} };
  const lead = padded.filter((s) => s.role === 'vox_lead');
  if (lead.length) { prog(0.03, 'Analyzing lead vocal'); const v = zeros(n, 1); for (const l of lead) addInto(v, l.sig); ctx.vocalProfile = vocalProfile(v, sr); }
  const kicks = padded.filter((s) => s.role === 'kick');
  if (kicks.length) ctx.kickFreq = kickFundamental(kicks[0].sig, sr);

  let bpm = S.bpm;
  if (!bpm) {
    const drums = padded.filter((s) => ['kick', 'snare', 'hats', 'beat', 'perc'].includes(s.role));
    const src = zeros(Math.min(n, sr * 90), 1);
    for (const d of (drums.length ? drums : padded)) { const c = monoOf(d.sig); for (let i = 0; i < src.ch[0].length; i++) src.ch[0][i] += c[i]; }
    bpm = estimateBpm(src, sr);
  }
  const busIn = { drum: zeros(n), keys: zeros(n), vox: zeros(n) }, used = {};
  const direct = zeros(n), sends = { plate: zeros(n), drown: zeros(n), delay: zeros(n) };
  const printed = [], report = { stems: [], busses: [], returns: [], bpm, bpmAuto: !S.bpm };
  for (let i = 0; i < padded.length; i++) {
    const st = padded[i];
    prog(0.06 + 0.6 * i / padded.length, `Mixing ${st.name}`);
    await (hooks.yield ? hooks.yield() : null);
    const cfg = roles[st.role] || roles.other;
    const y = processStem(st, st.sig, sr, cfg, ctx, S);
    if (!y) { report.stems.push({ name: st.name, role: st.role, log: st.log }); continue; }
    if (st.role === 'kick') { if (!ctx.kick) ctx.kick = copySig(y); else addInto(ctx.kick, y); }
    const b = cfg.bus;
    if (b && busIn[b]) { addInto(busIn[b], y); used[b] = true; } else addInto(direct, y);
    const snd = [];
    for (const [k, v] of Object.entries(cfg.sends || {})) { const a = v * S.reverb; if (a > 0) { addInto(sends[k], y, a); snd.push(`${k.toUpperCase()} ${Math.round(a * 100)}%`); } }
    if (snd.length) st.log.push('Sends: ' + snd.join(', ') + '.');
    st.log.push(`Routed to ${b ? b.toUpperCase() + ' BUS' : 'MASTER (direct)'}.`);
    report.stems.push({ name: st.name, role: st.role, log: st.log });
    if (hooks.keepStems) printed.push({ name: st.name, role: st.role, sig: y });
  }
  prog(0.68, 'Busses');
  const mixbus = direct;
  for (const [name, sig] of Object.entries(busIn)) {
    if (!used[name]) continue;
    const lines = processBus(sig, sr, busCfg[name]);
    report.busses.push(`${name.toUpperCase()} BUS: ${lines.join('; ')}.`);
    addInto(mixbus, sig);
  }
  prog(0.72, 'Reverbs and delay');
  const returns = {};
  const needRev = {};
  for (const k of ['plate', 'drown']) if (peakDb(sends[k]) > -100) needRev[k] = sends[k];
  if (Object.keys(needRev).length) {
    const out = hooks.reverb ? await hooks.reverb(needRev, sr) : jsReverb(needRev, sr);
    const desc = { plate: 'PLATE: 1.1 s decay, bright then damped, 20 ms pre-delay, low cut 300 Hz, high cut 6 kHz.', drown: 'DROWN: 3.6 s dark decay, 45 ms pre-delay, low cut 400 Hz, high cut 3.5 kHz.' };
    const post = { plate: [20, 300, 6000], drown: [45, 400, 3500] };
    for (const [k, y] of Object.entries(out)) {
      const [pd, lc, hc] = post[k];
      const d = Math.round(pd * 1e-3 * sr);
      for (const c of y.ch) { c.copyWithin(d, 0, c.length - d); c.fill(0, 0, d); }
      hp(y, lc, sr, 2); lp(y, hc, sr, 2);
      matchLufs(y, sr, lufs(needRev[k], sr));
      returns[k] = y; report.returns.push(desc[k]);
    }
  }
  if (peakDb(sends.delay) > -100) {
    const d = 0.75 * 60 / bpm;
    returns.delay = pingpong(sends.delay, sr, d, 0.25);
    report.returns.push(`DELAY: ping-pong dotted 1/8 = ${Math.round(d * 1000)} ms at ${f1(bpm)} BPM, feedback 25%, filtered 200 Hz - 5 kHz.`);
  }
  for (const y of Object.values(returns)) addInto(mixbus, y);
  if (hooks.keepStems) for (const [k, y] of Object.entries(returns)) printed.push({ name: 'RETURN - ' + k.toUpperCase(), role: 'return', sig: y });
  return { mixbus, printed, report, n };
}
function jsReverb(sends, sr) {
  const out = {};
  for (const [k, s] of Object.entries(sends)) {
    const ir = makeIR(k, sr), m = monoOf(s);
    out[k] = { ch: [convolve(m, ir[0]), convolve(m, ir[1])] };
  }
  return out;
}

// ============================================================== mastering
/** M = macros: {low, air, punch, width, clip} */
function master(input, sr, S, M, ref) {
  const { master: c } = styleOf(S.style);
  const lines = [], s = copySig(input);
  ensureStereo(s);
  const pre = loudnessStats(s, sr);
  lines.push(`Input: ${f1(pre.I, ' LUFS')}, peak ${f1(peakDb(s), ' dBFS')}.`);
  scale(s, dbToLin(-6 - peakDb(s)));
  lines.push('Gain-staged to -6 dBFS peak so the processing below has headroom.');
  hp(s, c.hp, sr, 4);
  lines.push(`High-pass ${c.hp} Hz (24 dB/oct): removes sub-rumble that eats loudness but you can't hear.`);
  if (c.monoBelow) { monoBelow(s, sr, c.monoBelow); lines.push(`Mono below ${c.monoBelow} Hz: low end stays centered (club, car and phone safe).`); }
  const tone = [];
  if (Math.abs(M.low) >= 0.1) tone.push(['ls', 90, M.low, 0.7]);
  if (Math.abs(M.air) >= 0.1) tone.push(['hs', 12000, M.air, 0.7]);
  if (c.topShelf) tone.push(c.topShelf);
  if (tone.length) {
    eq(s, sr, tone);
    lines.push('Tone: ' + tone.map(([k, f, g]) => `${k === 'ls' ? 'low shelf' : 'high shelf'} ${sgn(g)} dB @ ${f >= 1000 ? f / 1000 + ' kHz' : f + ' Hz'}`).join(', ') + '.');
  }
  let target = S.target;
  if (ref) {
    const r = refMatch(s, sr, ref, S.refAmount);
    lines.push(r.line);
    if (S.refLoudness && isFinite(r.refLufs)) { target = clamp(r.refLufs, -20, -5); lines.push(`Loudness target taken from the reference: ${f1(target)} LUFS.`); }
  }
  // 3-band compression
  const [low, rest] = lr4Split(s, sr, 150);
  const [mid, high] = lr4Split(rest, sr, 4000);
  const bl = [];
  const doBand = (sig, cfg, name) => { const [r, a, rl, gr] = cfg; const res = compressToGR(sig, sr, r, a, rl, gr); bl.push(`${name} ${r}:1 ${a}/${rl} ms ${f1(res.gr)} dB`); };
  doBand(low, c.lowComp, 'low (<150 Hz)'); doBand(mid, c.midComp, 'mid'); doBand(high, c.highComp, 'high (>4 kHz)');
  for (let ci = 0; ci < 2; ci++) { const a = s.ch[ci], x = low.ch[ci], y = mid.ch[ci], z = high.ch[ci]; for (let i = 0; i < a.length; i++) a[i] = x[i] + y[i] + z[i]; }
  lines.push(`Multiband compression (Linkwitz-Riley splits at 150 Hz / 4 kHz): ${bl.join(', ')} - steadies the low end and smooths harsh highs so the limiter works less.`);
  const [gr_, ga, grl, ggr] = c.glue, glueGr = ggr * M.punch;
  if (glueGr > 0.05) { const res = compressToGR(s, sr, gr_, ga, grl, glueGr); lines.push(`Glue compressor ${gr_}:1, attack ${ga} ms (lets transients through), release ${grl} ms, ${f1(res.gr)} dB GR.`); }
  if (Math.abs(M.width - 1) > 0.01) { sideGainAbove(s, sr, 150, M.width); lines.push(`Stereo width ${Math.round(M.width * 100)}% above 150 Hz.`); }
  const clipDb = (c.clip || 0) * M.clip;
  if (clipDb > 0.05) { const d = softClip(s, clipDb); lines.push(`Soft clipper shaving ${f1(d)} dB off the sharpest peaks before the limiter: louder with less pumping.`); }
  const lim = limitToLufs(s, sr, target, S.ceiling, c.release);
  lines.push(`True-peak limiter: ceiling ${f1(S.ceiling)} dBTP (4x oversampled, 5 ms look-ahead, ${c.release} ms release), drive ${sgn(lim.inputGain)} dB -> ${f1(lim.maxGr)} dB max / ${f1(lim.avgGr)} dB avg gain reduction.`);
  const out = loudnessStats(lim.y, sr);
  const tp = lim.tp;
  lines.push(`RESULT: ${f1(out.I)} LUFS integrated, ${f1(tp)} dBTP true peak, loudness range ${f1(out.lra)} LU, PLR ${f1(tp - out.I)} dB.`);
  const warn = [];
  if (lim.avgGr > 3 || lim.maxGr > 10) warn.push(`The limiter is working hard (${f1(lim.maxGr)} dB max). If the 808 or snare sounds crunchy, lower the target 1-2 LUFS or turn Punch / Clip down.`);
  if (Math.abs(out.I - target) > 0.5) warn.push('Could not reach the loudness target exactly without breaking the ceiling.');
  if (out.I > -14) warn.push(`Streaming: Spotify and YouTube turn this down to about -14 LUFS (${f1(out.I + 14)} dB quieter); Apple Music to -16.`);
  return { y: lim.y, lines, warn, stats: { lufs: out.I, tp, lra: out.lra, plr: tp - out.I, stMax: out.stMax, maxGr: lim.maxGr, avgGr: lim.avgGr, shortTerm: out.shortTerm } };
}
function refMatch(s, sr, ref, amount) {
  const centers = [60, 120, 250, 500, 1000, 2000, 4000, 8000, 12000];
  const bands = (sig) => { const sp = spectrum(monoOf(sig), sr, 8192, 150); const L = lufs(sig, sr); return centers.map((f) => bandDb(sp, f / Math.SQRT2, f * Math.SQRT2) - L); };
  const refLufs = lufs(ref, sr);
  const diff = bands(ref).map((v, i) => v - bands(s)[i]);
  const med = median(diff);
  const moves = diff.map((d) => clamp((d - med) * amount, -4, 4));
  eq(s, sr, centers.map((f, i) => [i === 0 ? 'ls' : i === centers.length - 1 ? 'hs' : 'peak', f, moves[i], 0.9]));
  const desc = centers.map((f, i) => [f, moves[i]]).filter(([, g]) => Math.abs(g) >= 0.2).map(([f, g]) => `${sgn(g)} dB @ ${f >= 1000 ? f / 1000 + 'k' : f}`).join(', ');
  return { refLufs, line: `Reference match (${Math.round(amount * 100)}% strength, max +/-4 dB): ${desc || 'already close - no moves needed'}. Reference loudness ${f1(refLufs)} LUFS.` };
}

// ============================================================ file output
function encodeWav(s, sr, bits = 24, dither = false) {
  const ch = s.ch, nch = ch.length, n = ch[0].length, bps = bits / 8, fmtFloat = bits === 32;
  const dataLen = n * nch * bps, buf = new ArrayBuffer(44 + dataLen), v = new DataView(buf);
  const w = (o, str) => { for (let i = 0; i < str.length; i++) v.setUint8(o + i, str.charCodeAt(i)); };
  w(0, 'RIFF'); v.setUint32(4, 36 + dataLen, true); w(8, 'WAVE'); w(12, 'fmt '); v.setUint32(16, 16, true);
  v.setUint16(20, fmtFloat ? 3 : 1, true); v.setUint16(22, nch, true); v.setUint32(24, sr, true);
  v.setUint32(28, sr * nch * bps, true); v.setUint16(32, nch * bps, true); v.setUint16(34, bits, true); w(36, 'data'); v.setUint32(40, dataLen, true);
  let o = 44, seed = 22222;
  const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
  const max = Math.pow(2, bits - 1) - 1;
  for (let i = 0; i < n; i++) for (let c = 0; c < nch; c++) {
    let x = ch[c][i];
    if (fmtFloat) { v.setFloat32(o, x, true); o += 4; continue; }
    let q = x * max;
    if (dither) q += rnd() - rnd();
    q = Math.round(clamp(q, -max - 1, max));
    if (bits === 16) { v.setInt16(o, q, true); o += 2; }
    else { v.setUint8(o, q & 255); v.setUint8(o + 1, (q >> 8) & 255); v.setUint8(o + 2, (q >> 16) & 255); o += 3; }
  }
  return buf;
}
const CRC = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
function crc32(u8) { let c = 0xffffffff; for (let i = 0; i < u8.length; i++) c = CRC[(c ^ u8[i]) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; }
/** Minimal ZIP (store, no compression). files: [{name, data: ArrayBuffer|Uint8Array|string}] */
function zipStore(files) {
  const enc = new TextEncoder(), parts = [], central = [];
  let offset = 0;
  for (const f of files) {
    const data = typeof f.data === 'string' ? enc.encode(f.data) : new Uint8Array(f.data);
    const name = enc.encode(f.name), crc = crc32(data);
    const h = new DataView(new ArrayBuffer(30));
    h.setUint32(0, 0x04034b50, true); h.setUint16(4, 20, true); h.setUint16(6, 0x0800, true); h.setUint16(8, 0, true);
    h.setUint16(10, 0, true); h.setUint16(12, 0x21, true); h.setUint32(14, crc, true); h.setUint32(18, data.length, true);
    h.setUint32(22, data.length, true); h.setUint16(26, name.length, true); h.setUint16(28, 0, true);
    parts.push(new Uint8Array(h.buffer), name, data);
    const cd = new DataView(new ArrayBuffer(46));
    cd.setUint32(0, 0x02014b50, true); cd.setUint16(4, 20, true); cd.setUint16(6, 20, true); cd.setUint16(8, 0x0800, true);
    cd.setUint16(10, 0, true); cd.setUint16(12, 0, true); cd.setUint16(14, 0x21, true); cd.setUint32(16, crc, true);
    cd.setUint32(20, data.length, true); cd.setUint32(24, data.length, true); cd.setUint16(28, name.length, true);
    cd.setUint32(42, offset, true);
    central.push(new Uint8Array(cd.buffer), name);
    offset += 30 + name.length + data.length;
  }
  const cdSize = central.reduce((a, b) => a + b.length, 0);
  const end = new DataView(new ArrayBuffer(22));
  end.setUint32(0, 0x06054b50, true); end.setUint16(8, files.length, true); end.setUint16(10, files.length, true);
  end.setUint32(12, cdSize, true); end.setUint32(16, offset, true);
  return new Blob([...parts, ...central, new Uint8Array(end.buffer)], { type: 'application/zip' });
}
function trimPoint(s, sr) {
  const n = len(s), th = dbToLin(-70);
  for (let i = n - 1; i >= 0; i--) for (const c of s.ch) if (Math.abs(c[i]) > th) return Math.min(n, i + Math.round(0.1 * sr));
  return n;
}
function trimFade(s, end, sr, ms = 50) {
  const out = { ch: s.ch.map((c) => c.slice(0, end)) }, k = Math.min(end, Math.round(ms * 1e-3 * sr));
  for (const c of out.ch) for (let i = 0; i < k; i++) c[end - k + i] *= 1 - i / k;
  return out;
}

const api = { ROLES, STYLE_NAMES, roleFromName, roleFromAudio, lufs, loudnessStats, truePeakDb, peakDb, spectrum, thirdOctave, THIRD_OCT,
  mix, master, makeIR, encodeWav, zipStore, trimPoint, trimFade, copySig, scale, dbToLin, linToDb, monoOf, estimateBpm, compressToGR, convolve, addInto, zeros };
if (typeof module !== 'undefined' && module.exports) module.exports = api; else root.GhostEngine = api;
})(typeof self !== 'undefined' ? self : this);
