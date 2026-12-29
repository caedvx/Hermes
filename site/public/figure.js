// SPDX-License-Identifier: AGPL-3.0-or-later
// The app's muscle figure. Its painter works in its own thread, so turning it never waits for the page.
const NAMES = ['', 'Traps', 'Front delts', 'Side delts', 'Rear delts', 'Chest', 'Triceps', 'Biceps', 'Forearms', 'Lats', 'Upper back', 'Lower back', 'Abs', 'Obliques', 'Glutes', 'Abductors', 'Adductors', 'Quads', 'Hamstrings', 'Calves'];

export class Figure {
  constructor(canvas, base = '/fig/') {
    canvas.width = 324;
    canvas.height = 850;
    this.levels = new Float32Array(20);
    this.painter = new Worker('/painter.js');
    const own = canvas.transferControlToOffscreen();
    this.painter.postMessage({ canvas: own, base, finest: matchMedia('(pointer: coarse)').matches && navigator.deviceMemory < 4 ? 3 : 1 }, [own]);
  }
  turn(frame) { this.painter.postMessage({ frame }); }
  colour() { this.painter.postMessage({ levels: this.levels }); }
  static level(sets) { return sets <= 0 ? 0 : Math.min(1, 0.18 + 0.082 * sets); }
  static name(group) { return NAMES[group]; }
}
