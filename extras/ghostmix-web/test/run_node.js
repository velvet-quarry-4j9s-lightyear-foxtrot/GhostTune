// Node harness: node test/run_node.js <stemsDir> <outDir> [target]
const fs = require('fs'), path = require('path');
const E = require('../src/engine.js');
function readWav(file) {
  const b = fs.readFileSync(file), v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  let o = 12, fmt = null, data = null;
  while (o < b.length) { const id = b.toString('ascii', o, o + 4), sz = v.getUint32(o + 4, true);
    if (id === 'fmt ') fmt = { tag: v.getUint16(o + 8, true), nch: v.getUint16(o + 10, true), sr: v.getUint32(o + 12, true), bits: v.getUint16(o + 22, true) };
    if (id === 'data') data = { off: o + 8, sz }; o += 8 + sz + (sz & 1); }
  const bps = fmt.bits / 8, n = data.sz / bps / fmt.nch, ch = Array.from({ length: fmt.nch }, () => new Float32Array(n));
  for (let i = 0; i < n; i++) for (let c = 0; c < fmt.nch; c++) { const p = data.off + (i * fmt.nch + c) * bps;
    let x; if (fmt.tag === 3) x = v.getFloat32(p, true); else if (fmt.bits === 16) x = v.getInt16(p, true) / 32768;
    else if (fmt.bits === 24) { let q = b[p] | (b[p + 1] << 8) | (b[p + 2] << 16); if (q & 0x800000) q |= ~0xffffff; x = q / 8388608; } else x = v.getInt32(p, true) / 2147483648;
    ch[c][i] = x; }
  if (ch.length === 2) { let same = true; for (let i = 0; i < n; i += 97) if (ch[0][i] !== ch[1][i]) { same = false; break; } if (same) ch.pop(); }
  return { sig: { ch }, sr: fmt.sr };
}
(async () => {
  const [dir, out, tgt] = process.argv.slice(2);
  fs.mkdirSync(out, { recursive: true });
  const files = fs.readdirSync(dir).filter((f) => f.endsWith('.wav'));
  let sr = 44100;
  const stems = files.map((f) => { const w = readWav(path.join(dir, f)); sr = w.sr; return { name: f, role: E.roleFromName(f) || E.roleFromAudio(w.sig, w.sr), offsetDb: 0, sig: w.sig }; });
  stems.forEach((s) => console.log('  ', s.name.padEnd(24), s.role));
  const S = { style: 'ptown', target: tgt ? +tgt : -11, ceiling: -1, bpm: 0, reverb: 1, duckDb: 4, refAmount: 0.5, refLoudness: false, groupOffsets: {} };
  const M = { low: 0, air: 0, punch: 1, width: 1, clip: 1 };
  let t0 = Date.now();
  const r = await E.mix(stems, sr, S, { progress: () => {}, keepStems: false });
  const t1 = Date.now();
  const m = E.master(r.mixbus, sr, S, M, null);
  const t2 = Date.now();
  const end = E.trimPoint(m.y, sr);
  const y = E.trimFade(m.y, end, sr);
  fs.writeFileSync(path.join(out, 'master.wav'), Buffer.from(E.encodeWav(y, sr, 24)));
  console.log(`mix ${(t1 - t0) / 1000}s, master ${(t2 - t1) / 1000}s, bpm ${r.report.bpm}`);
  for (const st of r.report.stems) { console.log('[' + st.role + '] ' + st.name); st.log.forEach((l) => console.log('   - ' + l)); }
  r.report.busses.forEach((l) => console.log(l)); r.report.returns.forEach((l) => console.log(l));
  m.lines.forEach((l, i) => console.log(`${i + 1}. ${l}`)); m.warn.forEach((w) => console.log('! ' + w));
  // zip test
  const blob = E.zipStore([{ name: 'master.wav', data: E.encodeWav(y, sr, 24) }, { name: 'report.txt', data: 'hello' }]);
  fs.writeFileSync(path.join(out, 'test.zip'), Buffer.from(await blob.arrayBuffer()));
})();
