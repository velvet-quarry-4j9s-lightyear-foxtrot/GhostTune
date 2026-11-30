/* GhostMix worker: holds the audio, runs the engine, builds exports. Concatenated after engine.js. */
(function () {
'use strict';
const E = self.GhostEngine;
const st = { sr: 44100, stems: new Map(), ref: null, mix: null, report: null, master: null, settings: null, macros: null, title: 'GhostMix', rawSum: null, masterOnly: false };
let reqId = 0;
const pending = new Map();
const post = (m, t) => self.postMessage(m, t || []);
const progress = (f, msg) => post({ type: 'progress', f, msg });

function reverbViaMain(sends, sr) {
  return new Promise((resolve) => {
    const id = ++reqId;
    pending.set(id, resolve);
    const payload = {}, tr = [];
    for (const [k, s] of Object.entries(sends)) { const ch = s.ch.map((c) => c.slice()); payload[k] = ch; ch.forEach((c) => tr.push(c.buffer)); }
    post({ type: 'reverbRequest', id, sends: payload, sr }, tr);
  });
}

function stemInfo(id, s) {
  const lu = E.lufs(s.sig, st.sr);
  return { id, name: s.name, role: s.role, how: s.how, lufs: lu, peak: E.peakDb(s.sig), dur: s.sig.ch[0].length / st.sr, mono: s.sig.ch.length === 1 };
}
function rawSum(list) {
  const n = Math.max(...list.map((s) => s.sig.ch[0].length));
  const out = E.zeros(n, 2);
  for (const s of list) E.addInto(out, s.sig);
  return out;
}
function summary(sig, sr) {
  const sp = E.spectrum(E.monoOf(sig), sr, 8192, 150), lu = E.lufs(sig, sr);
  return E.thirdOctave(sp).map((v) => v - lu);
}
function reportText() {
  const R = [], r = st.report, m = st.master, S = st.settings;
  R.push(`GHOSTMIX REPORT - ${st.title}`, '='.repeat(60));
  R.push(`Style: ${E.STYLE_NAMES[S.style] || S.style}`);
  R.push(`Target ${S.target.toFixed(1)} LUFS, ceiling ${S.ceiling.toFixed(1)} dBTP, ${st.sr} Hz`);
  if (r) R.push(`Tempo: ${r.bpm.toFixed(1)} BPM ${r.bpmAuto ? '(auto-detected - set it if delays feel off)' : '(you set this)'}`);
  R.push('');
  if (r) {
    R.push('STEMS', '-'.repeat(60));
    for (const s of r.stems) { R.push(`[${(E.ROLES[s.role] || s.role).toUpperCase()}] ${s.name}`); s.log.forEach((l) => R.push('   - ' + l)); R.push(''); }
    R.push('BUSSES', '-'.repeat(60), ...(r.busses.length ? r.busses : ['(none)']), '');
    R.push('SEND RETURNS', '-'.repeat(60), ...(r.returns.length ? r.returns : ['(none)']), '');
  }
  R.push('MASTER CHAIN', '-'.repeat(60), ...m.lines.map((l, i) => `${i + 1}. ${l}`));
  if (m.warn.length) R.push('', 'NOTES', ...m.warn.map((w) => '! ' + w));
  R.push('', 'Files: MASTER = release file. MIX = unmastered mix with 3 dB headroom. Stems = every channel after its chain and level, plus the reverb/delay returns: drop them into FL at 0 dB to keep tweaking.');
  return R.join('\n');
}
function doMaster() {
  progress(0.82, 'Mastering');
  const ref = st.ref ? st.ref : null;
  st.master = E.master(st.mix, st.sr, st.settings, st.macros, ref);
  const end = E.trimPoint(st.master.y, st.sr);
  st.end = end;
  const y = E.trimFade(st.master.y, end, st.sr);
  const raw = { ch: st.rawSum.ch.map((c) => { const a = new Float32Array(end); a.set(c.subarray(0, Math.min(end, c.length))); return a; }) };
  progress(0.97, 'Measuring');
  const rawL = E.lufs(raw, st.sr);
  const out = {
    type: 'result', sr: st.sr, stats: st.master.stats, report: reportText(), warn: st.master.warn,
    before: summary(raw, st.sr), after: summary(y, st.sr), rawLufs: rawL,
    master: y.ch, original: raw.ch, masterOnly: st.masterOnly,
  };
  post(out, [...y.ch.map((c) => c.buffer), ...raw.ch.map((c) => c.buffer)]);
}

async function run(msg) {
  st.settings = msg.settings; st.macros = msg.macros; st.title = msg.title || 'GhostMix';
  const list = msg.stems.filter((x) => !x.mute && st.stems.has(x.id)).map((x) => ({ ...st.stems.get(x.id), role: x.role, offsetDb: x.offsetDb || 0 }));
  if (!list.length) throw new Error('No stems to mix (all muted?)');
  st.masterOnly = list.length === 1 && list[0].role === 'fullmix';
  st.rawSum = rawSum(list);
  if (st.masterOnly) {
    st.report = null;
    st.mix = E.copySig(list[0].sig);
    if (st.mix.ch.length === 1) st.mix.ch.push(new Float32Array(st.mix.ch[0]));
  } else {
    for (const s of list) if (s.role === 'fullmix') s.role = 'beat';
    const r = await E.mix(list, st.sr, st.settings, { progress, reverb: reverbViaMain });
    st.mix = r.mixbus; st.report = r.report;
  }
  doMaster();
}

async function exportFile(msg) {
  const t = (st.title || 'GhostMix').replace(/[\\/:*?"<>|]+/g, '_');
  if (!st.master) throw new Error('Mix & master first');
  const sr = st.sr, end = st.end;
  if (msg.what === 'report') return post({ type: 'exportReady', filename: `${t} - GhostMix report.txt`, blob: new Blob([reportText()], { type: 'text/plain' }) });
  if (msg.what === 'master24' || msg.what === 'master16') {
    const y = E.trimFade(st.master.y, end, sr);
    const bits = msg.what === 'master24' ? 24 : 16;
    const wav = E.encodeWav(y, sr, bits, bits === 16);
    const name = `${t} - MASTER (${bits}-bit).wav`;
    return post({ type: 'exportReady', filename: `${t} - MASTER ${bits}-bit.zip`, blob: E.zipStore([{ name, data: wav }, { name: `${t} - report.txt`, data: reportText() }]) });
  }
  if (msg.what === 'mix') {
    const g = E.dbToLin(-3 - E.peakDb(st.mix));
    const m = E.trimFade({ ch: st.mix.ch.map((c) => { const a = c.slice(0, end); for (let i = 0; i < a.length; i++) a[i] *= g; return a; }) }, end, sr);
    return post({ type: 'exportReady', filename: `${t} - MIX unmastered.zip`, blob: E.zipStore([{ name: `${t} - MIX (unmastered, -3 dBFS peak).wav`, data: E.encodeWav(m, sr, 24) }]) });
  }
  if (msg.what === 'stems') {
    if (st.masterOnly) throw new Error('Stems export needs a multitrack session');
    const list = msg.stems.filter((x) => !x.mute && st.stems.has(x.id)).map((x) => ({ ...st.stems.get(x.id), role: x.role === 'fullmix' ? 'beat' : x.role, offsetDb: x.offsetDb || 0 }));
    const r = await E.mix(list, sr, st.settings, { progress: (f, m) => progress(f * 0.9, 'Printing stems: ' + m), reverb: reverbViaMain, keepStems: true });
    const g = E.dbToLin(-3 - E.peakDb(r.mixbus));
    const files = [];
    for (const p of r.printed) {
      const s = { ch: p.sig.ch.map((c) => { const a = c.slice(0, end); for (let i = 0; i < a.length; i++) a[i] *= g; return a; }) };
      files.push({ name: `${p.name.replace(/\.[^.]+$/, '')} [${p.role}].wav`, data: E.encodeWav(s, sr, 24) });
    }
    progress(1, 'Done');
    return post({ type: 'exportReady', filename: `${t} - processed stems.zip`, blob: E.zipStore(files) });
  }
}

self.onmessage = async (ev) => {
  const msg = ev.data;
  try {
    switch (msg.type) {
      case 'init': st.sr = msg.sr; st.stems.clear(); st.ref = null; st.master = null; break;
      case 'addStem': {
        const sig = { ch: msg.ch };
        const byName = E.roleFromName(msg.name);
        const role = byName || E.roleFromAudio(sig, st.sr);
        const s = { name: msg.name, role, how: byName ? 'name' : 'sound', sig };
        st.stems.set(msg.id, s);
        post({ type: 'stemInfo', info: stemInfo(msg.id, s) });
        break;
      }
      case 'removeStem': st.stems.delete(msg.id); break;
      case 'setRef': st.ref = { ch: msg.ch }; post({ type: 'refInfo', lufs: E.lufs(st.ref, st.sr), name: msg.name }); break;
      case 'clearRef': st.ref = null; break;
      case 'reverbResult': { const r = pending.get(msg.id); pending.delete(msg.id); const out = {}; for (const [k, ch] of Object.entries(msg.out)) out[k] = { ch }; r(out); break; }
      case 'run': await run(msg); break;
      case 'remaster': st.settings = msg.settings; st.macros = msg.macros; if (!st.mix) throw new Error('Mix first'); doMaster(); break;
      case 'export': await exportFile(msg); break;
    }
  } catch (e) {
    post({ type: 'error', message: String(e && e.message || e), during: msg.type });
  }
};
})();
