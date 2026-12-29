// SPDX-License-Identifier: AGPL-3.0-or-later
// Paints the figure away from the page: the nearest unpacked frame, in the colours asked for last.
const WIDE = 324, HIGH = 850, FRAMES = 72, GROUPS = 20;
const SKIN = [84, 92, 98], IDLE = [112, 122, 129], WORKED = [188, 20, 44];
const frames = new Map(), waiting = new Map();
// What a point of a muscle group looks like at each strength of light.
const looks = new Uint32Array(GROUPS * 256);
let context, out, target, base, want = 0, asked = 0, shown = '', edition = 0;

const unpackers = [0, 1].map(() => {
  const worker = new Worker('/frames.js');
  worker.onmessage = ({ data: { frame, packed } }) => {
    if (packed) { frames.set(frame, packed); ask(); }
    waiting.get(frame)?.();
    waiting.delete(frame);
  };
  return worker;
});
const load = frame => frames.has(frame) ? null : new Promise(done => {
  waiting.set(frame, done);
  unpackers[waiting.size % 2].postMessage({ frame, base });
});
// The angles furthest apart come first, so a turn is whole early and then gets finer.
async function loadAll(finest) {
  await load(0);
  for (const step of [12, 6, 3, 1]) {
    if (step < finest) break;
    for (let k = 0; k < FRAMES; k += step * 4) await Promise.all([0, 1, 2, 3].map(i => k + i * step).filter(f => f < FRAMES).map(load));
  }
}
function colour(levels) {
  for (let g = 0; g < GROUPS; g++) {
    const own = g ? IDLE.map((c, i) => c + (WORKED[i] - c) * levels[g]) : SKIN;
    for (let l = 0; l < 256; l++) {
      const times = 0.12 + 1.75 * l / 255, plus = Math.max(0, l / 255 - 0.56) * 150;
      const [red, green, blue] = own.map(c => Math.min(255, c * times + plus) | 0);
      looks[g * 256 + l] = red | green << 8 | blue << 16;
    }
  }
}
function paint(packed) {
  target.fill(0);
  for (let i = 0; i < packed.length; i++) {
    const point = packed[i];
    if (!point) continue;
    const light = point >>> 24, cover = (point >>> 20 & 15) * 17 << 24, a = point & 31;
    const b = point >>> 5 & 31, c = point >>> 10 & 31, d = point >>> 15 & 31;
    if (a === b && b === c && c === d) { target[i] = looks[(a === 31 ? 0 : a << 8) + light] | cover; continue; }
    let red = 0, green = 0, blue = 0, count = 0;
    for (const group of [a, b, c, d]) {
      if (group === 31) continue;
      const look = looks[(group << 8) + light];
      red += look & 255; green += look >>> 8 & 255; blue += look >>> 16 & 255; count++;
    }
    target[i] = red / count | (green / count | 0) << 8 | (blue / count | 0) << 16 | cover;
  }
  context.putImageData(out, 0, 0);
}
function draw() {
  asked = 0;
  let best = -1, least = FRAMES;
  for (const k of frames.keys()) {
    const away = Math.abs(k - want), near = Math.min(away, FRAMES - away);
    if (near < least) least = near, best = k;
  }
  if (best < 0 || shown === `${best} ${edition}`) return;
  shown = `${best} ${edition}`;
  paint(frames.get(best));
  postMessage(best);
}
function ask() { asked ||= requestAnimationFrame(draw); }

onmessage = ({ data }) => {
  if (data.canvas) {
    context = data.canvas.getContext('2d');
    out = context.createImageData(WIDE, HIGH);
    target = new Uint32Array(out.data.buffer);
    base = data.base;
    loadAll(data.finest);
  }
  if (data.levels) { colour(data.levels); edition++; }
  if (data.frame !== undefined) want = data.frame;
  ask();
};
