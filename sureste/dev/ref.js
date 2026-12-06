// Renders the same notes with the original bank engines, 8 per engine and pitch.
// Run: node ref.js <path to Esporas/m4l/esporas-motores.js> <dir>
const fs = require('fs');
const M = require(require('path').resolve(process.argv[2]));
const dir = process.argv[3] || '.';
const SR = 150000000 / 4096, m2f = m => 440 * Math.pow(2, (m - 69) / 12);
const E = {  // bank args from banco-sonidos.html, vel = 1
  handpan: (o, f) => M.handpanModalRender(o, f, SR, .5, .5, 1),
  handpan_gu: (o, f) => M.handpanModalGuRender(o, f, SR, .5, .5, 1),
  gamelan: (o, f) => M.gamelanRender(o, f, SR, .5, .5, .5, 1),
  gambali: (o, f) => M.gambaliRender(o, f, SR, .5, .5, .5, 1),
  balafon: (o, f) => M.balafonRender(o, f, SR, .5, .5, .5, 1),
  likembe: (o, f) => M.likembeRender(o, f, SR, .5, .5, .5, 1),
  sanza: (o, f) => M.sanzaRender(o, f, SR, .5, .5, .3, 1),
  mbira: (o, f) => M.mbiraRender(o, f, SR, .5, .5, .55, 1),
  ronroco: (o, f) => M.ronrocoRender(o, f, SR, .35, .6, .4, 1),
  charango: (o, f) => M.charangoRender(o, f, SR, .8, .65, .4, 1),
  kora: (o, f) => M.koraRender(o, f, SR, .55, .5, .35, 1),
  koto: (o, f) => M.kotoRender(o, f, SR, .55, .5, .25, 1),
  guitarron: (o, f) => M.guitarronRender(o, f, SR, .5, .5, 0, 1),
  diablitos: (o, f) => M.diablitosRender(o, f, SR, .5, .5, .5, 1),
  pizz: (o, f) => M.pizzRender(o, f, SR, .5, .5, .4, 1),
  santur: (o, f) => M.santurRender(o, f, SR, .5, .45, .5, 1),
};
for (const [n, fn] of Object.entries(E))
  for (const mi of [48, 60, 72])
    for (let k = 0; k < 8; k++) {
      const o = new Float32Array(Math.round(SR * 3.5));
      fn(o, m2f(mi));
      fs.writeFileSync(`${dir}/js_${n}_${mi}_${k}.f32`, Buffer.from(o.buffer));
    }
