{
const E = self.GhostEngine;
const $ = (id) => document.getElementById(id);
const fmtT = (s) => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;
const LS = { get(k, d) { try { const v = localStorage.getItem('ghostmix.' + k); return v === null ? d : JSON.parse(v); } catch (e) { return d; } }, set(k, v) { try { localStorage.setItem('ghostmix.' + k, JSON.stringify(v)); } catch (e) { /* storage unavailable */ } } };

// ------------------------------------------------------------- state
let tracks = [];            // {id, name, role, offsetDb, mute, info, roleTouched}
let nextId = 1, busyFlag = false, result = null;
let dl = null;
(async () => { try { if (window.claude && typeof window.claude.use === 'function') dl = await window.claude.use('downloads'); } catch (e) { dl = null; } })();

// ------------------------------------------------------------- worker
const workerSrc = $('engine-src').textContent + '\n' + $('worker-src').textContent;
let worker = null;
function makeWorker() {
  if (worker) worker.terminate();
  worker = new Worker(URL.createObjectURL(new Blob([workerSrc], { type: 'text/javascript' })));
  worker.onmessage = onWorker;
  worker.onerror = (e) => { setBusy(false); status('Engine error: ' + (e.message || 'worker failed') + (e.lineno ? ' (line ' + e.lineno + ')' : ''), true); };
  worker.postMessage({ type: 'init', sr: rate() });
}
const rate = () => parseInt($('rate').value, 10);

function status(msg, err = false) { const s = $('status'); s.textContent = msg; s.classList.toggle('err', err); }
function setBusy(b, msg) {
  busyFlag = b;
  $('go').disabled = b || !tracks.some((t) => !t.mute);
  for (const el of document.querySelectorAll('.exports button, #remix, #reset, #demo, #clear')) el.disabled = b;
  if (!b && result && result.masterOnly) $('xstems').disabled = true;
  $('busy').textContent = b ? 'working…' : '';
  if (msg) status(msg);
  if (!b) $('bar').style.width = '0';
}

const irCache = {};
async function renderReverb(sends, sr) {
  const out = {};
  for (const [k, ch] of Object.entries(sends)) {
    const n = ch[0].length, ctx = new OfflineAudioContext(2, n, sr);
    const b = ctx.createBuffer(2, n, sr);
    b.copyToChannel(ch[0], 0); b.copyToChannel(ch[1] || ch[0], 1);
    const s = ctx.createBufferSource(); s.buffer = b;
    const conv = ctx.createConvolver(); conv.normalize = false;
    const key = k + sr;
    if (!irCache[key]) irCache[key] = E.makeIR(k, sr);
    const ir = irCache[key], irb = ctx.createBuffer(2, ir[0].length, sr);
    irb.copyToChannel(ir[0], 0); irb.copyToChannel(ir[1], 1);
    conv.buffer = irb;
    s.connect(conv).connect(ctx.destination); s.start();
    const r = await ctx.startRendering();
    out[k] = [r.getChannelData(0).slice(), r.getChannelData(1).slice()];
  }
  return out;
}

async function onWorker(ev) {
  const m = ev.data;
  if (m.type === 'progress') { $('bar').style.width = Math.round(m.f * 100) + '%'; status(m.msg); }
  else if (m.type === 'stemInfo') {
    const t = tracks.find((x) => x.id === m.info.id);
    if (t) { t.info = m.info; if (!t.roleTouched) t.role = m.info.role; renderTracks(); }
    decodeQueueDone();
  } else if (m.type === 'refInfo') { $('refname').textContent = `${m.name} (${m.lufs.toFixed(1)} LUFS)`; $('refclear').hidden = false; }
  else if (m.type === 'reverbRequest') {
    try { const out = await renderReverb(m.sends, m.sr); const tr = []; Object.values(out).forEach((ch) => ch.forEach((c) => tr.push(c.buffer))); worker.postMessage({ type: 'reverbResult', id: m.id, out }, tr); }
    catch (e) { status('Reverb render failed: ' + e.message, true); worker.postMessage({ type: 'reverbResult', id: m.id, out: Object.fromEntries(Object.entries(m.sends).map(([k, ch]) => [k, ch.map((c) => new Float32Array(c.length))])) }); }
  } else if (m.type === 'result') { showResult(m); setBusy(false); status(`Done: ${m.stats.lufs.toFixed(1)} LUFS, ${m.stats.tp.toFixed(1)} dBTP.`); }
  else if (m.type === 'exportReady') { setBusy(false); await save(m.blob, m.filename); }
  else if (m.type === 'error') { setBusy(false); status('Error: ' + m.message, true); }
}

async function save(blob, filename) {
  if (dl) {
    try { await dl.save({ filename, data: blob }); status('Saved ' + filename); }
    catch (e) {
      const c = e && e.code;
      if (c === 'declined') status('Download cancelled.');
      else if (c === 'host_unavailable') status('This app can’t save files. Open GhostMix in a browser or on a computer to download.', true);
      else if (c === 'rate_limited') status('A download prompt is already open. Try again in a moment.', true);
      else status('Download failed (' + (c || e) + ').', true);
    }
    return;
  }
  const url = URL.createObjectURL(blob), a = document.createElement('a');
  a.href = url; a.download = filename; document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 120000);
  status('Downloading ' + filename);
}

// ----------------------------------------------------------- loading
let pendingDecodes = 0;
function decodeQueueDone() { pendingDecodes = Math.max(0, pendingDecodes - 1); if (!pendingDecodes) { setBusy(false); status(`${tracks.length} track${tracks.length === 1 ? '' : 's'} ready. Check the roles, then hit Mix & Master.`); } }
async function decodeToChannels(arrayBuf, sr) {
  const ctx = new OfflineAudioContext(2, 1, sr);
  const ab = await ctx.decodeAudioData(arrayBuf);
  const ch = [];
  for (let c = 0; c < Math.min(2, ab.numberOfChannels); c++) ch.push(ab.getChannelData(c).slice());
  if (ch.length === 2) { let same = true; const a = ch[0], b = ch[1]; for (let i = 0; i < a.length; i += 37) if (a[i] !== b[i]) { same = false; break; } if (same) ch.pop(); }
  return ch;
}
async function addFiles(files) {
  files = [...files];
  const vids = files.filter((f) => /^video\//.test(f.type) || /\.(mp4|mov|webm|mkv|m4v)$/i.test(f.name));
  if (vids.length) { addVideos(vids); status('Videos go to the Video → audio converter below. Extract the audio, then add it to the session.'); $('vcard').scrollIntoView({ behavior: 'smooth' }); }
  files = files.filter((f) => !vids.includes(f) && (/^audio\//.test(f.type) || /\.(wav|aiff?|flac|mp3|ogg|m4a)$/i.test(f.name)));
  if (!files.length) return;
  setBusy(true, `Decoding ${files.length} file${files.length > 1 ? 's' : ''}…`);
  for (const f of files) {
    try {
      const ch = await decodeToChannels(await f.arrayBuffer(), rate());
      addChannels(f.name, ch);
    } catch (e) { status(`Couldn’t read ${f.name} (${e.message || 'unsupported format'}). Try WAV.`, true); }
  }
  if (!pendingDecodes) setBusy(false);
}
function addChannels(name, ch) {
  const id = nextId++;
  tracks.push({ id, name, role: 'other', offsetDb: 0, mute: false, info: null, roleTouched: false });
  pendingDecodes++;
  worker.postMessage({ type: 'addStem', id, name, ch }, ch.map((c) => c.buffer));
  renderTracks();
}

function renderTracks() {
  const tb = $('tracks').tBodies[0];
  tb.textContent = '';
  for (const t of tracks) {
    const tr = document.createElement('tr');
    const td1 = document.createElement('td');
    const nm = document.createElement('span'); nm.className = 'nm'; nm.textContent = t.name; nm.title = t.name;
    const sub = document.createElement('span'); sub.className = 'sub';
    sub.textContent = t.info ? `${fmtT(t.info.dur)} · ${isFinite(t.info.lufs) ? t.info.lufs.toFixed(1) + ' LUFS' : 'silent'} · ${t.info.mono ? 'mono' : 'stereo'}${t.info.how === 'sound' ? ' · role guessed from sound' : ''}` : 'analyzing…';
    td1.append(nm, sub);
    const td2 = document.createElement('td'), sel = document.createElement('select');
    sel.setAttribute('aria-label', 'Role for ' + t.name);
    for (const [k, v] of Object.entries(E.ROLES)) { const o = document.createElement('option'); o.value = k; o.textContent = v; if (k === t.role) o.selected = true; sel.append(o); }
    sel.onchange = () => { t.role = sel.value; t.roleTouched = true; };
    td2.append(sel);
    const td3 = document.createElement('td'), num = document.createElement('input');
    num.type = 'number'; num.step = '0.5'; num.min = '-24'; num.max = '12'; num.value = t.offsetDb; num.setAttribute('aria-label', 'Level adjustment for ' + t.name);
    num.onchange = () => { t.offsetDb = parseFloat(num.value) || 0; };
    td3.append(num);
    const td4 = document.createElement('td'), mu = document.createElement('input');
    mu.type = 'checkbox'; mu.checked = t.mute; mu.setAttribute('aria-label', 'Mute ' + t.name);
    mu.onchange = () => { t.mute = mu.checked; setBusy(busyFlag); };
    td4.append(mu);
    const td5 = document.createElement('td'), x = document.createElement('button');
    x.type = 'button'; x.className = 'x'; x.textContent = '✕'; x.setAttribute('aria-label', 'Remove ' + t.name);
    x.onclick = () => { tracks = tracks.filter((y) => y !== t); worker.postMessage({ type: 'removeStem', id: t.id }); renderTracks(); setBusy(busyFlag); };
    td5.append(x);
    tr.append(td1, td2, td3, td4, td5);
    tb.append(tr);
  }
  $('empty').hidden = tracks.length > 0;
  $('go').disabled = busyFlag || !tracks.some((t) => !t.mute);
  $('go').textContent = tracks.length === 1 && tracks[0].role === 'fullmix' ? 'Master' : 'Mix & Master';
}

// -------------------------------------------------------- settings
const ctl = ['title', 'style', 'target', 'ceiling', 'rate', 'bpm', 'reverb', 'duck', 'refamt'];
for (const k of ctl) { const v = LS.get(k, null); if (v !== null && $(k)) $(k).value = v; }
const macroDefs = [
  ['low', 'Low end', -4, 4, 0.5, 0, (v) => (v > 0 ? '+' : '') + v.toFixed(1) + ' dB'],
  ['air', 'Air', -4, 4, 0.5, 0, (v) => (v > 0 ? '+' : '') + v.toFixed(1) + ' dB'],
  ['punch', 'Punch', 0, 2.5, 0.1, 1, (v) => Math.round(v * 100) + '%'],
  ['width', 'Width', 0.7, 1.4, 0.05, 1, (v) => Math.round(v * 100) + '%'],
  ['clip', 'Clipper', 0, 3, 0.1, 1, (v) => Math.round(v * 100) + '%'],
];
const groupDefs = [['vocals', 'Vocals'], ['drums', 'Drums'], ['low', '808 / bass'], ['music', 'Music']];
function sliderRow(host, id, label, min, max, step, val, fmt, onInput) {
  const row = document.createElement('div'); row.className = 'macro';
  const l = document.createElement('label'); l.htmlFor = id; l.textContent = label;
  const r = document.createElement('input'); r.type = 'range'; r.id = id; r.min = min; r.max = max; r.step = step; r.value = val;
  const o = document.createElement('output'); o.textContent = fmt(+val);
  r.oninput = () => { o.textContent = fmt(+r.value); onInput && onInput(); };
  row.append(l, r, o); host.append(row);
  return r;
}
let remasterTimer = null;
const macroEls = {}, groupEls = {};
for (const [k, label, a, b, s, d, f] of macroDefs) macroEls[k] = sliderRow($('macros'), 'm_' + k, label, a, b, s, d, f, () => { clearTimeout(remasterTimer); remasterTimer = setTimeout(remaster, 450); });
for (const [k, label] of groupDefs) groupEls[k] = sliderRow($('groups'), 'g_' + k, label, -6, 6, 0.5, 0, (v) => (v > 0 ? '+' : '') + v.toFixed(1) + ' dB');
const macros = () => Object.fromEntries(Object.entries(macroEls).map(([k, el]) => [k, parseFloat(el.value)]));
function settings() {
  return {
    style: $('style').value, target: parseFloat($('target').value), ceiling: parseFloat($('ceiling').value), bpm: parseFloat($('bpm').value) || 0,
    reverb: parseFloat($('reverb').value) / 100, duckDb: parseFloat($('duck').value), refAmount: parseFloat($('refamt').value) / 100,
    refLoudness: $('refloud').checked, groupOffsets: Object.fromEntries(Object.entries(groupEls).map(([k, el]) => [k, parseFloat(el.value)])),
  };
}
function syncLabels() {
  $('tgtv').textContent = parseFloat($('target').value).toFixed(1);
  $('revv').textContent = $('reverb').value; $('duckv').textContent = parseFloat($('duck').value).toFixed(1); $('refamtv').textContent = $('refamt').value;
  for (const b of $('tchips').children) b.classList.toggle('on', parseFloat(b.dataset.v) === parseFloat($('target').value));
  for (const k of ctl) if ($(k)) LS.set(k, $(k).value);
}
for (const k of ctl) if ($(k)) $(k).addEventListener('input', syncLabels);
for (const b of $('tchips').children) b.onclick = () => { $('target').value = b.dataset.v; syncLabels(); if (result) { clearTimeout(remasterTimer); remasterTimer = setTimeout(remaster, 200); } };
$('target').addEventListener('change', () => { if (result) remaster(); });
$('ceiling').addEventListener('change', () => { if (result) remaster(); });
$('rate').addEventListener('change', () => { if (tracks.length) { tracks = []; renderTracks(); status('Sample rate changed. Session cleared, add your files again.'); } makeWorker(); syncLabels(); });
syncLabels();

// ---------------------------------------------------------------- run
function stemList() { return tracks.map((t) => ({ id: t.id, role: t.role, offsetDb: t.offsetDb, mute: t.mute })); }
function runMix() {
  if (busyFlag || !tracks.length) return;
  setBusy(true, 'Starting…');
  worker.postMessage({ type: 'run', stems: stemList(), settings: settings(), macros: macros(), title: $('title').value.trim() || tracks[0].name.replace(/\.[^.]+$/, '') });
}
function remaster() {
  if (!result || busyFlag) return;
  setBusy(true, 'Re-mastering…');
  worker.postMessage({ type: 'remaster', settings: settings(), macros: macros() });
}
$('go').onclick = runMix;
$('remix').onclick = runMix;
$('reset').onclick = () => { for (const [k, , , , , d] of macroDefs) { macroEls[k].value = d; macroEls[k].oninput(); } for (const [k] of groupDefs) { groupEls[k].value = 0; groupEls[k].oninput(); } runMix(); };
for (const b of document.querySelectorAll('.exports button')) b.onclick = () => {
  if (busyFlag || !result) return;
  setBusy(true, b.dataset.x === 'stems' ? 'Printing stems…' : 'Preparing file…');
  worker.postMessage({ type: 'export', what: b.dataset.x, stems: stemList() });
};

// --------------------------------------------------------------- drop
const drop = $('drop');
drop.onclick = () => $('file').click();
drop.onkeydown = (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); $('file').click(); } };
$('file').onchange = () => { addFiles($('file').files); $('file').value = ''; };
drop.ondragover = (e) => { e.preventDefault(); drop.classList.add('over'); };
drop.ondragleave = () => drop.classList.remove('over');
drop.ondrop = (e) => { e.preventDefault(); drop.classList.remove('over'); addFiles(e.dataTransfer.files); };
document.addEventListener('dragover', (e) => e.preventDefault());
document.addEventListener('drop', (e) => { if (drop.contains(e.target) || $('vdrop').contains(e.target)) return; e.preventDefault(); const fs = [...e.dataTransfer.files]; const vids = fs.filter((f) => /^video\//.test(f.type) || /\.(mp4|mov|webm|mkv|m4v)$/i.test(f.name)); if (vids.length) addVideos(vids); addFiles(fs.filter((f) => !vids.includes(f))); });
$('clear').onclick = () => { tracks = []; result = null; stopAudio(); $('results').hidden = true; makeWorker(); renderTracks(); status('Session cleared.'); };
$('refbtn').onclick = () => $('reffile').click();
$('reffile').onchange = async () => {
  const f = $('reffile').files[0]; if (!f) return;
  try { const ch = await decodeToChannels(await f.arrayBuffer(), rate()); worker.postMessage({ type: 'setRef', ch, name: f.name }, ch.map((c) => c.buffer)); }
  catch (e) { status('Couldn’t read the reference file.', true); }
  $('reffile').value = '';
};
$('refclear').onclick = () => { worker.postMessage({ type: 'clearRef' }); $('refname').textContent = 'None'; $('refclear').hidden = true; };

// --------------------------------------------------------------- demo
$('demo').onclick = () => {
  const sr = rate(), dur = 24, n = sr * dur, bpm = 140, beat = 60 / bpm;
  let seed = 7; const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296 * 2 - 1; };
  const at = (sec) => Math.floor(sec * sr);
  const mk = () => new Float32Array(n);
  const kick = mk(), snare = mk(), hats = mk(), b808 = mk(), pL = mk(), pR = mk(), vox = mk(), adl = mk();
  const bars = Math.floor(dur / (4 * beat));
  for (let b = 0; b < bars; b++) {
    for (const o of [0, 1.5, 2.5]) { const i0 = at(b * 4 * beat + o * beat); for (let i = 0; i < 0.35 * sr && i0 + i < n; i++) { const t = i / sr; const ph = 2 * Math.PI * (50 * t + 120 * (1 - Math.exp(-t * 30)) / 30); kick[i0 + i] += Math.sin(ph) * Math.exp(-t * 9) * 0.9; } }
    for (const o of [1, 3]) { const i0 = at(b * 4 * beat + o * beat); for (let i = 0; i < 0.25 * sr && i0 + i < n; i++) { const t = i / sr; snare[i0 + i] += rnd() * 0.4 * Math.exp(-t * 18) + Math.sin(2 * Math.PI * 190 * t) * 0.5 * Math.exp(-t * 25); } }
    const notes = [43.65, 43.65, 51.9, 38.9], f = notes[b % 4], i0 = at(b * 4 * beat);
    for (let i = 0; i < 2 * beat * sr && i0 + i < n; i++) { const t = i / sr; b808[i0 + i] += Math.tanh(2 * Math.sin(2 * Math.PI * f * t)) * Math.exp(-t * 1.2) * 0.8; }
    const ch = [[261.6, 311.1, 392.0], [233.1, 293.7, 349.2], [207.7, 261.6, 311.1], [196.0, 246.9, 293.7]][b % 4];
    for (let i = 0; i < 4 * beat * sr && i0 + i < n; i++) { const t = i / sr; let v = 0; for (const fq of ch) for (let h = 1; h <= 5; h++) v += Math.sin(2 * Math.PI * fq * h * t) / Math.pow(h, 1.5); v *= Math.exp(-t * 0.8) * 0.12; pL[i0 + i] += v; pR[Math.min(n - 1, i0 + i + 30)] += v; }
  }
  let hpPrev = 0, hpOut = 0;
  for (let k = 0; k < dur / (beat / 2); k++) { const i0 = at(k * beat / 2); for (let i = 0; i < 0.05 * sr && i0 + i < n; i++) { const x = rnd(); hpOut = 0.92 * (hpOut + x - hpPrev); hpPrev = x; hats[i0 + i] += hpOut * 0.25 * Math.exp(-(i / sr) * 80); } }
  // vocal-ish: buzzy source through three formants, phrase-gated, with S bursts
  const form = [[700, 80, 1], [1220, 90, 0.6], [2600, 120, 0.3]].map(([fc, bw, g]) => { const r = Math.exp(-Math.PI * bw / sr), th = 2 * Math.PI * fc / sr; return { a1: -2 * r * Math.cos(th), a2: r * r, g: g * (1 - r), y1: 0, y2: 0 }; });
  let ph = 0, gate = 0;
  for (let i = 0; i < n; i++) {
    const t = i / sr, f0 = 196 * Math.pow(2, (0.35 * Math.sin(2 * Math.PI * 5.2 * t) + (Math.floor(t / (2 * beat)) % 4 === 2 ? 3 : Math.floor(t / (2 * beat)) % 4 === 3 ? 2 : 0) + 0.2) / 12);
    ph += f0 / sr; const src = (ph % 1) * 2 - 1;
    let v = 0; for (const F of form) { const y = F.g * src - F.a1 * F.y1 - F.a2 * F.y2; F.y2 = F.y1; F.y1 = y; v += y; }
    const on = Math.sin(2 * Math.PI * t / (2 * beat)) > -0.2 ? 1 : 0; gate += (on - gate) * 0.002;
    vox[i] = v * gate * 3;
  }
  for (let s = 0.3; s < dur; s += beat * 1.7) { const i0 = at(s); let p = 0, q = 0; for (let i = 0; i < 0.08 * sr && i0 + i < n; i++) { const x = rnd(); q = 0.6 * (q + x - p); p = x; vox[i0 + i] += q * 0.35 * Math.sin(Math.PI * i / (0.08 * sr)); } }
  let vm = 0; for (let i = 0; i < n; i++) vm = Math.max(vm, Math.abs(vox[i])); for (let i = 0; i < n; i++) vox[i] *= 0.7 / vm;
  for (let i = 0; i < n; i++) { const j = i - at(beat); adl[i] = j >= 0 ? vox[j] * 0.4 : 0; }
  const list = [['Kick.wav', [kick]], ['Snare.wav', [snare]], ['Hi Hats.wav', [hats]], ['808.wav', [b808]], ['Piano.wav', [pL, pR]], ['Lead Vocals.wav', [vox]], ['Adlibs.wav', [adl]]];
  setBusy(true, 'Generating demo stems…');
  for (const [nm, ch] of list) addChannels('Demo - ' + nm, ch);
  if (!$('title').value) $('title').value = 'Demo';
};

// -------------------------------------------------------------- player
let actx = null, src = null, gainNode = null, bufA = null, bufB = null, which = 'B', offset = 0, startedAt = 0, playing = false, raf = 0;
function stopAudio() { if (src) { try { src.onended = null; src.stop(); } catch (e) { /* already stopped */ } src = null; } playing = false; cancelAnimationFrame(raf); $('play').innerHTML = '&#9654; Play'; }
function curPos() { return playing ? Math.min(duration(), actx.currentTime - startedAt) : offset; }
const duration = () => (bufB ? bufB.duration : 0);
function startAudio() {
  if (!bufB) return;
  try {
    actx = actx || new (window.AudioContext || window.webkitAudioContext)();
    actx.resume();
    if (src) { try { src.onended = null; src.stop(); } catch (e) { /* noop */ } }
    src = actx.createBufferSource(); src.buffer = which === 'B' ? bufB : bufA;
    gainNode = actx.createGain();
    gainNode.gain.value = which === 'A' && $('match').checked ? E.dbToLin(result.stats.lufs - result.rawLufs) : 1;
    src.connect(gainNode).connect(actx.destination);
    if (offset >= duration() - 0.05) offset = 0;
    src.start(0, offset); startedAt = actx.currentTime - offset; playing = true;
    src.onended = () => { if (playing) { offset = 0; stopAudio(); drawWave(); } };
    $('play').innerHTML = '&#10074;&#10074; Pause';
    tick();
  } catch (e) { status('Playback failed: ' + e.message, true); }
}
function tick() { drawWave(); $('time').textContent = `${fmtT(curPos())} / ${fmtT(duration())}`; if (playing) raf = requestAnimationFrame(tick); }
$('play').onclick = () => { if (playing) { offset = curPos(); stopAudio(); tick(); } else startAudio(); };
function setWhich(w) { const pos = curPos(); which = w; $('abA').classList.toggle('on', w === 'A'); $('abB').classList.toggle('on', w === 'B'); offset = pos; if (playing) startAudio(); else drawWave(); }
$('abA').onclick = () => setWhich('A'); $('abB').onclick = () => setWhich('B');
$('match').onchange = () => { if (playing && which === 'A') { offset = curPos(); startAudio(); } };
document.addEventListener('keydown', (e) => { if (e.code === 'Space' && result && !/INPUT|SELECT|TEXTAREA|BUTTON/.test(document.activeElement.tagName)) { e.preventDefault(); $('play').click(); } });
$('wavefig').onclick = (e) => { if (!bufB) return; const r = e.currentTarget.getBoundingClientRect(); offset = (e.clientX - r.left) / r.width * duration(); if (playing) startAudio(); else tick(); };

function peaksFor(ch, W) {
  const n = ch[0].length, mins = new Float32Array(W), maxs = new Float32Array(W);
  for (let x = 0; x < W; x++) {
    let lo = 0, hi = 0; const a = Math.floor(x * n / W), b = Math.floor((x + 1) * n / W);
    for (let i = a; i < b; i += 2) { const v = 0.5 * (ch[0][i] + (ch[1] || ch[0])[i]); if (v < lo) lo = v; if (v > hi) hi = v; }
    mins[x] = lo; maxs[x] = hi;
  }
  return { mins, maxs };
}
let waveCache = null;
function drawWave() {
  const c = $('wave'), dpr = window.devicePixelRatio || 1, W = c.clientWidth, H = c.clientHeight;
  if (!W || !result) return;
  if (c.width !== Math.round(W * dpr)) { c.width = Math.round(W * dpr); c.height = Math.round(H * dpr); waveCache = null; }
  const g = c.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, W, H);
  if (!waveCache) {
    const ga = $('match').checked ? E.dbToLin(result.stats.lufs - result.rawLufs) : 1;
    waveCache = { A: peaksFor(result.original, W), B: peaksFor(result.master, W), ga };
  }
  const mid = H / 2;
  const lane = (p, col, gmul) => { g.fillStyle = col; for (let x = 0; x < W; x++) { const y1 = mid - Math.min(1, p.maxs[x] * gmul) * mid * 0.95, y2 = mid - Math.max(-1, p.mins[x] * gmul) * mid * 0.95; g.fillRect(x, y1, 1, Math.max(1, y2 - y1)); } };
  const front = which === 'B' ? ['A', 'B'] : ['B', 'A'];
  lane(waveCache[front[0]], 'rgba(120,110,150,.35)', front[0] === 'A' ? waveCache.ga : 1);
  lane(waveCache[front[1]], which === 'B' ? '#a46bff' : '#8d86a3', front[1] === 'A' ? waveCache.ga : 1);
  const t = curPos() / (duration() || 1) * W;
  g.fillStyle = 'rgba(92,225,230,.12)'; g.fillRect(0, 0, t, H);
  g.fillStyle = '#5ce1e6'; g.fillRect(Math.round(t), 0, 2, H);
  g.fillStyle = '#9a92ad'; g.font = '12px Manrope, sans-serif';
  g.fillText(which === 'B' ? 'GhostMix' : 'Original' + ($('match').checked ? ' (level-matched)' : ''), 10, 18);
}
new ResizeObserver(() => { waveCache = null; drawWave(); drawSpec(); }).observe($('wavefig'));

function drawSpec() {
  const c = $('spec'); if (!result) return;
  const dpr = window.devicePixelRatio || 1, W = c.clientWidth, H = c.clientHeight;
  if (!W) return;
  c.width = Math.round(W * dpr); c.height = Math.round(H * dpr);
  const g = c.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, W, H);
  const F = E.THIRD_OCT, idx = F.map((f, i) => i).filter((i) => F[i] >= 31.5 && F[i] <= 16000);
  const A = idx.map((i) => result.before[i]), B = idx.map((i) => result.after[i]);
  const all = A.concat(B).filter(isFinite), top = Math.ceil(Math.max(...all) / 10) * 10, bot = top - 60;
  const padL = 34, padB = 22, pw = W - padL - 8, ph = H - padB - 8;
  const xOf = (k) => padL + (k + 0.5) * pw / idx.length, yOf = (v) => 8 + (top - Math.max(bot, v)) / (top - bot) * ph;
  g.strokeStyle = '#2b2540'; g.fillStyle = '#9a92ad'; g.font = '11px Manrope, sans-serif'; g.lineWidth = 1;
  for (let v = bot; v <= top; v += 10) { const y = yOf(v); g.beginPath(); g.moveTo(padL, y); g.lineTo(W - 8, y); g.stroke(); g.fillText(String(v), 4, y + 4); }
  const ticks = { 63: '63', 250: '250', 1000: '1k', 4000: '4k', 16000: '16k' };
  idx.forEach((i, k) => { const lbl = ticks[F[i]]; if (lbl && (W > 420 || F[i] !== 250)) g.fillText(lbl, xOf(k) - 8, H - 6); });
  const bw = Math.max(2, pw / idx.length * 0.36);
  idx.forEach((i, k) => { g.fillStyle = '#5b5373'; const y = yOf(A[k]); g.fillRect(xOf(k) - bw - 1, y, bw, 8 + ph - y); g.fillStyle = '#a46bff'; const y2 = yOf(B[k]); g.fillRect(xOf(k) + 1, y2, bw, 8 + ph - y2); });
}

function meter(label, value, cls, note) {
  const d = document.createElement('div'); d.className = 'meter';
  const s = document.createElement('span'); s.textContent = label;
  const b = document.createElement('b'); b.textContent = value; if (cls) b.className = cls;
  d.append(s, b);
  if (note) { const n = document.createElement('span'); n.textContent = note; d.append(n); }
  return d;
}
function showResult(m) {
  stopAudio();
  result = m;
  const mk = (ch) => { const b = new AudioBuffer({ length: ch[0].length, numberOfChannels: 2, sampleRate: m.sr }); b.copyToChannel(ch[0], 0); b.copyToChannel(ch[1] || ch[0], 1); return b; };
  bufA = mk(m.original); bufB = mk(m.master);
  offset = Math.min(offset, duration());
  waveCache = null;
  const S = settings(), st = m.stats, mt = $('meters');
  mt.textContent = '';
  mt.append(
    meter('Integrated loudness', `${st.lufs.toFixed(1)} LUFS`, Math.abs(st.lufs - S.target) < 0.5 ? 'ok' : 'warn', `target ${S.target.toFixed(1)}`),
    meter('True peak', `${st.tp.toFixed(1)} dBTP`, st.tp <= S.ceiling + 0.05 ? 'ok' : 'warn', `ceiling ${S.ceiling.toFixed(1)}`),
    meter('Loudness range', `${st.lra.toFixed(1)} LU`, '', st.lra < 3 ? 'very dense' : st.lra < 8 ? 'typical rap / pop' : 'dynamic'),
    meter('Peak-to-loudness', `${st.plr.toFixed(1)} dB`, st.plr < 8 ? 'warn' : '', st.plr < 8 ? 'squashed' : 'punch intact'),
    meter('Limiter', `${st.maxGr.toFixed(1)} dB`, st.maxGr > 8 ? 'warn' : '', `max gain reduction (avg ${st.avgGr.toFixed(1)})`),
  );
  const w = $('warns'); w.textContent = '';
  for (const t of m.warn) { const d = document.createElement('div'); d.className = 'warnbox'; d.textContent = t; w.append(d); }
  $('report').textContent = m.report;
  $('xstems').disabled = m.masterOnly;
  $('groups').parentElement.querySelector('h3').hidden = m.masterOnly;
  $('groups').hidden = m.masterOnly; $('remix').textContent = m.masterOnly ? 'Re-master' : 'Re-mix with these levels';
  const wasHidden = $('results').hidden;
  $('results').hidden = false;
  requestAnimationFrame(() => { drawWave(); drawSpec(); tick(); if (wasHidden) $('results').scrollIntoView({ behavior: 'smooth', block: 'start' }); });
}

// ------------------------------------------------------- video -> audio
let vitems = [], vid = 1;
const vrateLabel = () => { $('vrate').textContent = (rate() / 1000).toFixed(1) + ' kHz'; };
vrateLabel(); $('rate').addEventListener('change', vrateLabel);
const pause = () => new Promise((r) => setTimeout(r, 0));
function renderVideos() {
  const host = $('vlist'); host.textContent = '';
  for (const v of vitems) {
    const row = document.createElement('div'); row.className = 'vitem';
    const info = document.createElement('div');
    const nm = document.createElement('div'); nm.className = 'nm'; nm.textContent = v.name; nm.title = v.name;
    const sub = document.createElement('div'); sub.className = 'sub';
    sub.textContent = v.error ? v.error : v.ch ? `${fmtT(Math.round(v.dur))} · ${v.ch.length === 1 ? 'mono' : 'stereo'} · ${isFinite(v.lufs) ? v.lufs.toFixed(1) + ' LUFS' : 'silent'}${v.msg ? ' · ' + v.msg : ''}` : 'Extracting audio…';
    info.append(nm, sub);
    const btns = document.createElement('div'); btns.className = 'row';
    if (v.ch) {
      const d = document.createElement('button'); d.type = 'button'; d.textContent = 'Download';
      d.onclick = () => downloadVideos([v]);
      const a = document.createElement('button'); a.type = 'button'; a.textContent = 'Add to session';
      a.onclick = () => {
        const first = tracks.length === 0;
        addChannels(v.name.replace(/\.[^.]+$/, '') + '.wav', v.ch.map((c) => c.slice()));
        if (first) { const t = tracks[tracks.length - 1]; t.role = 'fullmix'; t.roleTouched = true; renderTracks(); }
        status(first ? `Added ${v.name} as a finished mix: hit Master to master it, or add stems.` : `Added ${v.name} to the session.`);
        $('sess-h').scrollIntoView({ behavior: 'smooth' });
      };
      btns.append(d, a);
    }
    const x = document.createElement('button'); x.type = 'button'; x.className = 'x'; x.textContent = '✕'; x.setAttribute('aria-label', 'Remove ' + v.name);
    x.onclick = () => { vitems = vitems.filter((y) => y !== v); renderVideos(); };
    btns.append(x);
    row.append(info, btns); host.append(row);
  }
  const ready = vitems.filter((v) => v.ch).length;
  $('vall').hidden = ready < 2; $('vclear').hidden = !vitems.length;
}
async function addVideos(files) {
  files = [...files]; if (!files.length) return;
  for (const f of files) {
    const v = { id: vid++, name: f.name }; vitems.push(v); renderVideos();
    try {
      const ab = await f.arrayBuffer();
      v.ch = await decodeToChannels(ab, rate());
      v.dur = v.ch[0].length / rate();
      v.lufs = E.lufs({ ch: v.ch }, rate());
    } catch (e) {
      v.error = 'No audio track found, or this browser can’t read it. Chrome handles MP4, MOV, WebM and MKV; Safari handles MP4 and MOV.';
    }
    renderVideos();
  }
}
function levelled(v) {
  const sig = { ch: v.ch.map((c) => c.slice()) }, mode = $('vnorm').value;
  if (sig.ch.length === 1) sig.ch.push(sig.ch[0].slice()); // export dual-mono as stereo so every meter agrees
  if (mode === 'peak') E.scale(sig, E.dbToLin(-1 - E.peakDb(sig)));
  else if (mode === 'lufs' && isFinite(v.lufs)) {
    E.scale(sig, E.dbToLin(-14 - v.lufs));
    const pk = E.peakDb(sig);
    if (pk > -1) { E.scale(sig, E.dbToLin(-1 - pk)); v.msg = `peaks limited loudness to ${(-14 - (pk + 1)).toFixed(1)} LUFS`; }
  }
  return sig;
}
async function encodeMp3(sig, sr, kbps, onProg) {
  const nch = sig.ch.length, enc = new lamejs.Mp3Encoder(nch, sr, kbps), out = [];
  const L = sig.ch[0], R = sig.ch[1] || L, block = 1152 * 20, n = L.length;
  const toI16 = (src, a, b) => { const o = new Int16Array(b - a); for (let i = a; i < b; i++) { const v = Math.max(-1, Math.min(1, src[i])); o[i - a] = v < 0 ? v * 32768 : v * 32767; } return o; };
  for (let i = 0; i < n; i += block) {
    const e = Math.min(n, i + block);
    const buf = nch === 1 ? enc.encodeBuffer(toI16(L, i, e)) : enc.encodeBuffer(toI16(L, i, e), toI16(R, i, e));
    if (buf.length) out.push(new Uint8Array(buf));
    if ((i / block) % 40 === 0) { onProg && onProg(i / n); await pause(); }
  }
  const end = enc.flush(); if (end.length) out.push(new Uint8Array(end));
  return new Blob(out, { type: 'audio/mpeg' });
}
async function renderVideoFile(v) {
  const fmt = $('vfmt').value, sr = rate(), base = v.name.replace(/\.[^.]+$/, '');
  const sig = levelled(v);
  if (fmt.startsWith('wav')) { const bits = fmt === 'wav24' ? 24 : 16; return { name: `${base}.wav`, blob: new Blob([E.encodeWav(sig, sr, bits, bits === 16)], { type: 'audio/wav' }) }; }
  const kbps = parseInt(fmt.split('-')[1], 10);
  const blob = await encodeMp3(sig, sr, kbps, (f) => { $('bar').style.width = Math.round(f * 100) + '%'; status(`Encoding ${v.name} to MP3… ${Math.round(f * 100)}%`); });
  return { name: `${base}.mp3`, blob };
}
async function downloadVideos(list) {
  if (busyFlag) return;
  setBusy(true, 'Converting…');
  try {
    const files = [];
    for (const v of list) files.push(await renderVideoFile(v));
    renderVideos();
    if (files.length === 1 && !dl) await save(files[0].blob, files[0].name);
    else {
      const zipName = files.length === 1 ? files[0].name.replace(/\.(wav|mp3)$/, '') + '.zip' : 'GhostMix - extracted audio.zip';
      const parts = [];
      const seen = {};
      for (const f of files) {
        let nm = f.name;
        if (seen[nm]) { seen[nm]++; nm = nm.replace(/(\.[^.]+)$/, ` (${seen[f.name]})$1`); } else seen[nm] = 1;
        parts.push({ name: nm, data: await f.blob.arrayBuffer() });
      }
      await save(E.zipStore(parts), zipName);
    }
  } catch (e) { status('Conversion failed: ' + e.message, true); }
  setBusy(false);
}
const vdrop = $('vdrop');
vdrop.onclick = () => $('vfile').click();
vdrop.onkeydown = (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); $('vfile').click(); } };
$('vfile').onchange = () => { addVideos($('vfile').files); $('vfile').value = ''; };
vdrop.ondragover = (e) => { e.preventDefault(); e.stopPropagation(); vdrop.classList.add('over'); };
vdrop.ondragleave = () => vdrop.classList.remove('over');
vdrop.ondrop = (e) => { e.preventDefault(); e.stopPropagation(); vdrop.classList.remove('over'); addVideos(e.dataTransfer.files); };
$('vall').onclick = () => downloadVideos(vitems.filter((v) => v.ch));
$('vclear').onclick = () => { vitems = []; renderVideos(); };

makeWorker();
renderTracks();
status('Add stems to begin, or load the demo.');
}
