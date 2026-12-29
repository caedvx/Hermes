// SPDX-License-Identifier: AGPL-3.0-or-later
// The app's muscle figure: 72 grey frames, each with a map of which muscle every point belongs to.
const WIDE = 324, HIGH = 850, FRAMES = 72, KEEP = 26;
const PIECES = [0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 9, 9, 10, 10, 10, 10, 12, 12, 12, 13, 13, 14, 14, 14, 14, 15, 15, 16, 16, 17, 17, 17, 17, 17, 17, 18, 18, 18, 18, 19, 19, 19, 19];
const NAMES = ['', 'Traps', 'Front delts', 'Side delts', 'Rear delts', 'Chest', 'Triceps', 'Biceps', 'Forearms', 'Lats', 'Upper back', 'Lower back', 'Abs', 'Obliques', 'Glutes', 'Abductors', 'Adductors', 'Quads', 'Hamstrings', 'Calves'];
const SKIN = [84, 92, 98], IDLE = [112, 122, 129], WORKED = [188, 20, 44];

export class Figure {
  constructor(canvas, base = '/fig/') {
    this.base = base;
    canvas.width = WIDE;
    canvas.height = HIGH;
    this.context = canvas.getContext('2d');
    this.out = this.context.createImageData(WIDE, HIGH);
    this.levels = new Float32Array(20);
    this.frames = new Map();
    this.frame = 0;
  }
  async load(k) {
    k = ((k % FRAMES) + FRAMES) % FRAMES;
    const had = this.frames.get(k);
    if (had) { this.frames.delete(k); this.frames.set(k, had); return had; }
    const promise = this.read(String(k).padStart(2, '0'));
    this.frames.set(k, promise);
    if (this.frames.size > KEEP) this.frames.delete(this.frames.keys().next().value);
    promise.catch(() => this.frames.delete(k));
    return promise;
  }
  async read(name) {
    const [light, parts] = await Promise.all(['l', 'p'].map(async kind => {
      const image = await createImageBitmap(await (await fetch(`${this.base}${kind}${name}.webp`)).blob(), { colorSpaceConversion: 'none' });
      const canvas = document.createElement('canvas');
      canvas.width = image.width; canvas.height = image.height;
      const context = canvas.getContext('2d', { willReadFrequently: true });
      context.drawImage(image, 0, 0);
      return context.getImageData(0, 0, image.width, image.height).data;
    }));
    const at = [], wide = WIDE * 2;
    for (let i = 0; i < WIDE * HIGH; i++) if (parts[((HIGH * 2 + (i / WIDE | 0)) * wide + i % WIDE) * 4]) at.push(i);
    const place = Uint32Array.from(at), bytes = new Uint8Array(at.length * 6);
    place.forEach((i, n) => {
      const x = i % WIDE, y = i / WIDE | 0, one = (2 * y * wide + 2 * x) * 4;
      bytes.set([PIECES[parts[one]] ?? 0, PIECES[parts[one + 4]] ?? 0, PIECES[parts[one + wide * 4]] ?? 0, PIECES[parts[one + wide * 4 + 4]] ?? 0,
        light[i * 4], parts[((HIGH * 2 + y) * wide + x) * 4]], n * 6);
      for (let s = 0; s < 4; s++) if (!parts[one + (s & 1) * 4 + (s >> 1) * wide * 4]) bytes[n * 6 + s] = 255;
    });
    return { place, bytes };
  }
  paint({ place, bytes }) {
    const colours = [SKIN];
    for (let g = 1; g < 20; g++) colours.push(IDLE.map((c, i) => c + (WORKED[i] - c) * this.levels[g]));
    const { data } = this.out;
    data.fill(0);
    for (let n = 0, b = 0; n < place.length; n++, b += 6) {
      let red = 0, green = 0, blue = 0, count = 0;
      for (let s = 0; s < 4; s++) {
        const group = bytes[b + s];
        if (group === 255) continue;
        const c = colours[group];
        red += c[0]; green += c[1]; blue += c[2]; count++;
      }
      if (!count) [red, green, blue] = SKIN, count = 1;
      const l = bytes[b + 4] / 255, times = (0.12 + 1.75 * l) / count, plus = Math.max(0, l - 0.56) * 150, o = place[n] * 4;
      data[o] = red * times + plus; data[o + 1] = green * times + plus; data[o + 2] = blue * times + plus; data[o + 3] = bytes[b + 5];
    }
    this.context.putImageData(this.out, 0, 0);
  }
  async show(k = this.frame) {
    this.frame = k;
    const frame = await this.load(k);
    if (this.frame === k) this.paint(frame);
  }
  static level(sets) { return sets <= 0 ? 0 : Math.min(1, 0.18 + 0.082 * sets); }
  static name(group) { return NAMES[group]; }
}
