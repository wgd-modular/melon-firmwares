// Compares cpp_* with js_* renders averaged over 8 notes: level at several
// times (dB), brightness (spectral centroid, Hz) and peak. Writes one WAV pair
// per engine and pitch (note 0) for listening. Run: node compare.js <dir>
const fs = require('fs');
const dir = process.argv[2] || '.';
const SR = 150000000 / 4096;
const load = p => new Float32Array(fs.readFileSync(p).buffer.slice(0));
const ts = [0.02, 0.2, 0.5, 1, 2, 3];
const env = x => ts.map(t => { const a = Math.round(t * SR), b = a + Math.round(0.1 * SR); let s = 0; for (let i = a; i < b; i++) s += x[i] * x[i]; return s / (b - a); });
function centroid(x, t, N = 2048) {
  const a = Math.round(t * SR); let num = 0, den = 0;
  for (let k = 1; k < N / 2; k += 2) {
    let re = 0, im = 0;
    for (let n = 0; n < N; n++) { const v = x[a + n] * (0.5 - 0.5 * Math.cos(2 * Math.PI * n / N)), ph = 2 * Math.PI * k * n / N; re += v * Math.cos(ph); im -= v * Math.sin(ph); }
    const m = Math.hypot(re, im); num += m * k * SR / N; den += m;
  }
  return num / den;
}
function wav(path, x) {
  const b = Buffer.alloc(44 + x.length * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + x.length * 2, 4); b.write('WAVEfmt ', 8);
  b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22);
  b.writeUInt32LE(Math.round(SR), 24); b.writeUInt32LE(Math.round(SR) * 2, 28);
  b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(x.length * 2, 40);
  for (let i = 0; i < x.length; i++) b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, x[i])) * 32767), 44 + i * 2);
  fs.writeFileSync(path, b);
}
const names = [...new Set(fs.readdirSync(dir).filter(f => f.startsWith('cpp_')).map(f => f.split('_').slice(1, -2).join('_')))];
const d = x => x.map(e => (10 * Math.log10(e + 1e-12)).toFixed(1).padStart(6)).join('');
for (const n of names) for (const mi of [48, 60, 72]) {
  const J = ts.map(() => 0), C = ts.map(() => 0); let cj = [0, 0], cc = [0, 0], pj = 0, pc = 0;
  for (let k = 0; k < 8; k++) {
    const j = load(`${dir}/js_${n}_${mi}_${k}.f32`), c = load(`${dir}/cpp_${n}_${mi}_${k}.f32`);
    env(j).forEach((e, i) => J[i] += e / 8); env(c).forEach((e, i) => C[i] += e / 8);
    if (k < 3) { cj[0] += centroid(j, 0.03) / 3; cc[0] += centroid(c, 0.03) / 3; cj[1] += centroid(j, 0.4) / 3; cc[1] += centroid(c, 0.4) / 3; }
    pj = Math.max(pj, ...j.subarray(0, 40000).map(Math.abs)); pc = Math.max(pc, ...c.subarray(0, 40000).map(Math.abs));
    if (k === 0) { wav(`${dir}/${n}_${mi}_banco.wav`, j); wav(`${dir}/${n}_${mi}_melon.wav`, c); }
  }
  console.log(`${n.padEnd(11)}${mi}  dB js ${d(J)} | brillo ${cj.map(v => v.toFixed(0)).join('/')} | pico ${pj.toFixed(2)}`);
  console.log(`${''.padEnd(13)}  cpp ${d(C)} | brillo ${cc.map(v => v.toFixed(0)).join('/')} | pico ${pc.toFixed(2)}`);
}
