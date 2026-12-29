// SPDX-License-Identifier: AGPL-3.0-or-later
import { Figure } from './figure.js';

const still = matchMedia('(prefers-reduced-motion: reduce)').matches;
const $ = (selector, from = document) => from.querySelector(selector);

// Sets each workout gives a muscle; one that only assists gets half.
const WORK = {
  push: { 5: 8.5, 2: 7, 6: 8.5, 3: 4.5 },
  pull: { 9: 8, 10: 7.5, 7: 7, 4: 5, 1: 3.5, 8: 2 },
  legs: { 17: 8, 14: 6.5, 18: 7, 19: 4, 16: 3.5, 11: 1.5 },
};
const man = $('.man'), list = $('.sets'), figure = new Figure($('canvas', man));
const on = new Set(['push', 'legs']);
let angle = 0, turning = 0, colouring = 0;

function totals() {
  const sets = {};
  for (const name of on) for (const [group, count] of Object.entries(WORK[name])) sets[group] = (sets[group] ?? 0) + count;
  return sets;
}
function setAngle(to) {
  angle = to;
  figure.show(((Math.round(to / 5) % 72) + 72) % 72);
}
function turnTo(to, ms = 620) {
  cancelAnimationFrame(turning);
  if (still) return setAngle(to);
  const from = angle, start = performance.now();
  const step = now => {
    const t = Math.min(1, (now - start) / ms);
    setAngle(from + (to - from) * (1 - (1 - t) ** 4));
    if (t < 1) turning = requestAnimationFrame(step);
  };
  turning = requestAnimationFrame(step);
}
function colour(animated = true) {
  const sets = totals(), from = Float32Array.from(figure.levels), start = performance.now();
  const rows = Object.entries(sets).sort((a, b) => b[1] - a[1]).slice(0, 7);
  list.replaceChildren(...rows.map(([group, count], i) => {
    const row = document.createElement('li');
    row.style.animationDelay = `${i * 28}ms`;
    const number = document.createElement('b');
    number.textContent = count;
    row.append(number, Figure.name(group));
    return row;
  }));
  $('canvas', man).setAttribute('aria-label', `Muscle figure. ${rows.map(([group, count]) => `${Figure.name(group)} ${count} sets`).join(', ') || 'Nothing trained yet'}`);
  cancelAnimationFrame(colouring);
  const step = now => {
    const t = animated && !still ? Math.min(1, (now - start) / 420) : 1, part = 1 - (1 - t) ** 3;
    for (let g = 1; g < 20; g++) figure.levels[g] = from[g] + (Figure.level(sets[g] ?? 0) - from[g]) * part;
    figure.show();
    if (t < 1) colouring = requestAnimationFrame(step);
  };
  step(start);
}
for (const button of document.querySelectorAll('.pick button')) {
  button.addEventListener('click', () => {
    const { work } = button.dataset, add = !on.has(work);
    on[add ? 'add' : 'delete'](work);
    button.setAttribute('aria-pressed', add);
    colour();
    if (add) turnTo(Math.round(angle / 360) * 360 + (work === 'pull' ? 180 : 0));
  });
}
let held = null, all = false;
man.addEventListener('pointerdown', event => {
  if (event.button) return;
  cancelAnimationFrame(turning);
  held = { x: event.clientX, from: angle, last: event.clientX, speed: 0 };
  man.setPointerCapture(event.pointerId);
});
man.addEventListener('pointermove', event => {
  if (!held) return;
  held.speed = event.clientX - held.last;
  held.last = event.clientX;
  setAngle(held.from + (event.clientX - held.x) * 0.9);
});
const drop = () => {
  if (!held) return;
  const moved = Math.abs(held.last - held.x);
  const to = moved < 5 ? angle + 180 : angle + Math.max(-90, Math.min(90, held.speed * 6));
  held = null;
  turnTo(moved < 5 ? Math.round(to / 180) * 180 : to);
};
man.addEventListener('pointerup', drop);
man.addEventListener('pointercancel', drop);
man.addEventListener('keydown', event => {
  const by = { ArrowLeft: -45, ArrowRight: 45 }[event.key];
  if (by) { event.preventDefault(); turnTo(Math.round((angle + by) / 45) * 45, 300); }
});
async function rest() {
  if (all) return;
  all = true;
  for (let k = 0; k < 72; k += 1) await fetch(`/fig/l${String(k).padStart(2, '0')}.webp`).then(() => fetch(`/fig/p${String(k).padStart(2, '0')}.webp`)).catch(() => {});
}
colour(false);
if (!still) {
  figure.frame = 64;
  Promise.all([64, 65, 66, 67, 68, 69, 70, 71, 0].map(k => figure.load(k))).then(() => { if (!held && !angle) { setAngle(-40); turnTo(0, 1500); } }).catch(() => figure.show(0));
}
setTimeout(rest, 2500);

// One set, as in the app: drag the ruler, finish, rest.
const set = $('.set'), [lifting, resting] = set.querySelectorAll('.face');
class Ruler {
  constructor(box, { value, last, step, each, max, wide }, changed) {
    Object.assign(this, { box, value, last, step, each, max, wide, changed, at: value });
    this.canvas = $('canvas', box);
    box.addEventListener('pointerdown', event => { this.held = { x: event.clientX, from: this.at }; cancelAnimationFrame(this.run); box.setPointerCapture(event.pointerId); });
    box.addEventListener('pointermove', event => { if (this.held) this.go(this.held.from - (event.clientX - this.held.x) / this.gap * this.step); });
    const up = () => { if (this.held) { this.held = null; this.settle(this.value); } };
    box.addEventListener('pointerup', up);
    box.addEventListener('pointercancel', up);
    box.addEventListener('keydown', event => {
      const by = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[event.key];
      if (by) { event.preventDefault(); this.go(this.value + by * this.step); this.settle(this.value); }
    });
    new ResizeObserver(() => this.draw()).observe(box);
    this.go(value);
  }
  get gap() { return this.wide ?? 22; }
  go(to) {
    this.at = Math.max(this.step, Math.min(this.max, to));
    this.value = Math.round(this.at / this.step) * this.step;
    this.box.setAttribute('aria-valuenow', this.value);
    this.changed(this.value);
    this.draw();
  }
  settle(to) {
    const from = this.at, start = performance.now();
    const step = now => {
      const t = still ? 1 : Math.min(1, (now - start) / 220);
      this.at = from + (to - from) * (1 - (1 - t) ** 3);
      this.draw();
      if (t < 1) this.run = requestAnimationFrame(step);
    };
    this.run = requestAnimationFrame(step);
  }
  draw() {
    const dpr = Math.min(3, devicePixelRatio), w = this.box.clientWidth, h = this.box.clientHeight;
    if (this.canvas.width !== Math.round(w * dpr)) { this.canvas.width = Math.round(w * dpr); this.canvas.height = Math.round(h * dpr); }
    const c = this.canvas.getContext('2d');
    c.setTransform(dpr, 0, 0, dpr, 0, 0);
    c.clearRect(0, 0, w, h);
    c.textAlign = 'center';
    c.font = '500 14px Geist, sans-serif';
    const middle = w / 2, first = Math.ceil((this.at - middle / this.gap * this.step) / this.step), many = Math.ceil(w / this.gap) + 1;
    for (let i = Math.max(this.step === 1 ? 1 : 0, first); i < first + many; i++) {
      const v = i * this.step, x = middle + (v - this.at) / this.step * this.gap, whole = i % this.each === 0;
      c.fillStyle = whole ? '#c3c8ca' : '#5a6368';
      c.fillRect(x - 0.75, whole ? 4 : 12, 1.5, whole ? 30 : 22);
      if (whole) { c.fillStyle = '#969da1'; c.fillText(v, x, 56); }
    }
    const x = middle + (this.last - this.at) / this.step * this.gap;
    c.fillStyle = '#e02a46'; c.fillRect(x - 1.5, 8, 3, 28);
    c.fillStyle = '#f2f3f3'; c.fillRect(middle - 1.75, 0, 3.5, 40);
  }
}
const kg = $('#kg'), reps = $('#reps'), marks = set.querySelectorAll('.lifting .done i'), restMarks = set.querySelectorAll('.rest .done i');
const weight = new Ruler($('#kg-rule'), { value: 82.5, last: 80, step: 2.5, each: 4, max: 300 }, v => { kg.textContent = v; });
const count = new Ruler($('#reps-rule'), { value: 7, last: 6, step: 1, each: 1, max: 30, wide: 40 }, v => { reps.textContent = v; });
document.fonts.ready.then(() => { weight.draw(); count.draw(); });
const REST = 120, clock = $('#clock'), water = $('.water');
let finished = 1, ends = 0, ticking = 0;
const mark = () => { for (const all of [marks, restMarks]) all.forEach((each, i) => each.classList.toggle('on', i < finished)); $('#nth').textContent = `Set ${finished + 1} of 4`; $('#finish').textContent = `Finish set ${finished + 1}`; };
function tick() {
  const left = Math.max(0, ends - performance.now()) / 1000, shown = Math.ceil(left);
  clock.textContent = `${shown / 60 | 0}:${String(shown % 60).padStart(2, '0')}`;
  water.style.transform = `scaleY(${Math.min(1, left / REST)})`;
  if (left > 0) ticking = requestAnimationFrame(tick); else back();
}
function back() {
  cancelAnimationFrame(ticking);
  if (finished > 3) finished = 0;
  mark();
  resting.hidden = true; lifting.hidden = false;
}
$('#finish').addEventListener('click', () => {
  finished++;
  $('#then').firstChild.data = finished > 3 ? 'Then overhead press' : `Then ${weight.value} kg × ${count.value}`;
  mark();
  if (finished > 3) $('#nth').textContent = 'All 4 sets';
  ends = performance.now() + REST * 1000;
  lifting.hidden = true; resting.hidden = false;
  tick();
});
$('#more').addEventListener('click', () => { ends += 15000; });
$('#skip').addEventListener('click', back);
mark();
