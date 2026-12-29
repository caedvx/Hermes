// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { self } from '../src/together.js';
import { tidy } from '../src/worker.js';
import { DAY, HOUR, MINUTE, NOW, meet, session, setup, uid } from './setup.js';

const body = [400, { error: 'body' }], gone = [404, { error: 'gone' }], yours = [403, { error: 'yours' }], done = [204, null];
let count = 0;
const share = async (person, extra) => assert.deepEqual(await person.ask(`PUT /v1/sessions/${uid(++count)}`, session(extra)), done);
const rows = (...pairs) => pairs.map(([person, value]) => ({ who: person.who, value }));
const boards = async (person, now) => (await person.ask('GET /v1/boards', undefined, now))[1].boards;
const challenge = (extra = {}) => ({ title: 'January', measure: 'time', start: NOW - DAY, end: NOW + 6 * DAY, ...extra });
const plan = (extra = {}) => ({ title: 'Long run', at: NOW + DAY, cardio: true, sport: 'run', meters: 12_000, exercises: [], ...extra });

test('self, by hand', () => {
  // Four hours in four weeks are one hour a week, so one hour in seven days is the usual.
  assert.equal(self(HOUR, 4 * HOUR, 7), 100);
  // Eight hours before: two a week, three now.
  assert.equal(self(3 * HOUR, 8 * HOUR, 7), 150);
  // Somebody new, and somebody back from a break with 20 minutes in four weeks: both against 60 minutes a week.
  assert.equal(self(90 * MINUTE, 0, 7), 150);
  assert.equal(self(30 * MINUTE, 20 * MINUTE, 7), 50);
  assert.equal(self(0, 8 * HOUR, 7), 0);
  assert.equal(self(10 * HOUR, 0, 7), 300);
  // Fourteen days: twice as much is usual. One day: a seventh.
  assert.equal(self(3 * HOUR, 12 * HOUR, 14), 50);
  assert.equal(self(HOUR, 28 * HOUR, 1), 100);
});

test('the boards add up the last seven days of the asker and friends', async () => {
  const { four } = setup();
  const { ann, bo, cy, dee } = await four();
  await share(ann, { start: NOW - DAY, active: 2 * HOUR, meters: 10_000.5 });
  await share(ann, { start: NOW - 7 * DAY, active: HOUR, meters: 5000 });
  await share(ann, { start: NOW - 7 * DAY - 1, active: 6 * HOUR, meters: 90_000 });
  await share(ann, { start: NOW - 35 * DAY, active: 2 * HOUR, meters: 90_000 });
  await share(ann, { start: NOW - 35 * DAY - 1, active: 40 * HOUR });
  await share(ann, { start: NOW + HOUR, active: 40 * HOUR });
  await share(bo, { cardio: false, active: 30 * MINUTE, meters: 0, sets: 9, grams: 7_200_000 });
  await share(cy, { active: 5 * HOUR, meters: 1 });
  assert.deepEqual(await boards(ann), {
    time: rows([ann, 3 * HOUR], [bo, 30 * MINUTE]),
    distance: rows([ann, 15_000.5]),
    lifted: rows([bo, 7_200_000]),
    sessions: rows([ann, 2], [bo, 1]),
    self: rows([ann, 150], [bo, 50]),
  });
  assert.deepEqual((await boards(bo)).time, rows([cy, 5 * HOUR], [ann, 3 * HOUR], [bo, 30 * MINUTE]));
  assert.deepEqual(await boards(dee), { time: [], distance: [], lifted: [], sessions: [], self: [] });
  // A week later only the one from an hour ahead is left; the week of rest gives Bo no value at all.
  assert.deepEqual((await boards(ann, NOW + 7 * DAY)).self, rows([ann, 300]));
  await ann.ask(`DELETE /v1/friends/${bo.id}`);
  assert.deepEqual((await boards(ann)).time, rows([ann, 3 * HOUR]));
  assert.deepEqual((await boards(bo)).time, rows([cy, 5 * HOUR], [bo, 30 * MINUTE]));
});

test('a challenge: made, joined, counted within its days, left, deleted', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  assert.deepEqual(await ann.ask('POST /v1/challenges', challenge()), [200, { id: 1 }]);
  assert.deepEqual(await ann.ask('POST /v1/challenges', challenge()), [200, { id: 1 }]);
  const seen = async (person, now) => (await person.ask('GET /v1/challenges', undefined, now))[1].challenges;
  const plain = { id: 1, title: 'January', measure: 'time', start: NOW - DAY, end: NOW + 6 * DAY };
  assert.deepEqual(await seen(bo), [{ ...plain, mine: false, joined: false, standings: rows([ann, 0]) }]);
  for (let i = 0; i < 2; i++) assert.deepEqual(await bo.ask('PUT /v1/challenges/1/me'), done);
  await share(bo, { start: NOW - DAY, active: HOUR });
  await share(bo, { start: NOW - DAY - 1, active: 9 * HOUR });
  await share(ann, { start: NOW - HOUR, active: 20 * MINUTE });
  assert.deepEqual(await seen(ann), [{ ...plain, mine: true, joined: true, standings: rows([bo, HOUR], [ann, 20 * MINUTE]) }]);
  await share(ann, { start: NOW + DAY, active: 47 * HOUR });
  assert.equal((await seen(ann))[0].standings[0].who.name, 'Bo');
  assert.equal((await seen(ann, NOW + DAY))[0].standings[0].who.name, 'Ann');
  for (let i = 0; i < 2; i++) assert.deepEqual(await bo.ask('DELETE /v1/challenges/1/me'), done);
  assert.deepEqual((await seen(bo))[0].standings.map(each => each.who.name), ['Ann']);
  assert.deepEqual(await bo.ask('DELETE /v1/challenges/1'), yours);
  assert.deepEqual(await ann.ask('DELETE /v1/challenges/1'), done);
  assert.deepEqual(await ann.ask('DELETE /v1/challenges/1'), gone);
  assert.deepEqual(await seen(ann), []);
  assert.deepEqual(await ann.ask('POST /v1/challenges', challenge()), [200, { id: 2 }]);
});

test('every measure ranks a challenge, self against the four weeks before it', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  await share(ann, { start: NOW - DAY, active: 3 * HOUR, meters: 9000 });
  await share(ann, { start: NOW - 2 * DAY, active: 12 * HOUR });
  await share(ann, { start: NOW - 29 * DAY - 1, active: 40 * HOUR });
  await share(bo, { start: NOW - HOUR, active: HOUR, meters: 0, grams: 500, sets: 1 });
  await share(bo, { start: NOW - 2 * HOUR, active: HOUR, meters: 0, grams: 500, sets: 1 });
  // Fourteen days: Ann's usual is six hours, Bo's the least there is, two.
  const want = { time: [[ann, 3 * HOUR], [bo, 2 * HOUR]], distance: [[ann, 9000], [bo, 0]], lifted: [[bo, 1000], [ann, 0]],
    sessions: [[bo, 2], [ann, 1]], self: [[bo, 100], [ann, 50]] };
  for (const measure of Object.keys(want)) {
    const [, { id }] = await ann.ask('POST /v1/challenges', challenge({ measure, end: NOW + 13 * DAY }));
    await bo.ask(`PUT /v1/challenges/${id}/me`);
  }
  for (const each of (await bo.ask('GET /v1/challenges'))[1].challenges) assert.deepEqual(each.standings, rows(...want[each.measure]), each.measure);
});

test('running challenges come first, then coming ones, then those over for less than a week', async () => {
  const { env, member } = setup();
  const ann = await member('Ann');
  const make = (title, start, end, now) => ann.ask('POST /v1/challenges', challenge({ title, start, end }), now);
  await make('Old', NOW - 9 * DAY, NOW - 7 * DAY, NOW - 8 * DAY);
  await make('Over', NOW - 9 * DAY, NOW - 7 * DAY + 1, NOW - 8 * DAY);
  await make('Later', NOW + 3 * DAY, NOW + 5 * DAY);
  await make('Soon', NOW + DAY, NOW + 90 * DAY);
  await make('Long', NOW, NOW + 50 * DAY);
  await make('Short', NOW - DAY, NOW + DAY);
  const titles = async () => (await ann.ask('GET /v1/challenges'))[1].challenges.map(each => each.title);
  assert.deepEqual(await titles(), ['Short', 'Long', 'Soon', 'Later', 'Over']);
  await tidy(env, NOW);
  assert.deepEqual(await titles(), ['Short', 'Long', 'Soon', 'Later', 'Over']);
  assert.equal(env.DB.raw.prepare('SELECT COUNT(*) n FROM challenge').get().n, 5);
});

test('challenges that do not read are refused', async () => {
  const { member } = setup();
  const ann = await member('Ann');
  for (const extra of [{ title: '' }, { title: 'x'.repeat(61) }, { measure: 'climb' }, { measure: ['time'] }, { start: null }, { start: -1 }, { end: 'x' }, { extra: 1 },
    { end: undefined }, { start: NOW - 9 * DAY, end: NOW }, { start: NOW + DAY, end: NOW + HOUR }, { start: NOW, end: NOW + 22 * HOUR }, { start: NOW, end: NOW + 93 * DAY }])
    assert.deepEqual(await ann.ask('POST /v1/challenges', challenge(extra)), body, JSON.stringify(extra));
  // The days the clocks change.
  for (const length of [23 * HOUR, 92 * DAY + HOUR]) assert.equal((await ann.ask('POST /v1/challenges', challenge({ start: NOW, end: NOW + length })))[0], 200);
  for (let i = 2; i < 10; i++) assert.equal((await ann.ask('POST /v1/challenges', challenge({ title: `n${i}` })))[0], 200);
  assert.deepEqual(await ann.ask('POST /v1/challenges', challenge({ title: 'One more' })), [409, { error: 'full' }]);
  assert.equal((await ann.ask('POST /v1/challenges', challenge({ title: 'n2' })))[0], 200);
  // Those that are over make room.
  assert.equal((await ann.ask('POST /v1/challenges', challenge({ title: 'One more', end: NOW + 20 * DAY }), NOW + 6 * DAY))[0], 200);
});

test('all of the own are listed, and of each friend the newest 5 challenges and the first 10 plans', async () => {
  const { four } = setup();
  const { ann, bo, cy } = await four();
  await ann.ask('POST /v1/challenges', challenge({ title: 'Ann' }));
  await ann.ask('POST /v1/plans', plan({ title: 'Ann', at: null }));
  for (const each of [bo, cy]) for (let i = 0; i < 10; i++) await each.ask('POST /v1/challenges', challenge({ title: `${each.who.name} ${i}`, end: NOW + (20 - i) * DAY }));
  for (let i = 0; i < 8; i++) await bo.ask('POST /v1/plans', plan({ title: `Bo ${i}`, at: NOW + (20 - i) * DAY }));
  for (let i = 8; i < 12; i++) await bo.ask('POST /v1/plans', plan({ title: `Bo ${i}`, at: null }));
  const titles = async (person, what) => (await person.ask(`GET /v1/${what}`))[1][what].map(each => each.title);
  const names = (name, ...numbers) => numbers.map(i => `${name} ${i}`);
  assert.deepEqual((await titles(ann, 'challenges')).sort(), ['Ann', ...names('Bo', 5, 6, 7, 8, 9)]);
  assert.deepEqual((await titles(bo, 'challenges')).sort(), ['Ann', ...names('Bo', 0, 1, 2, 3, 4, 5, 6, 7, 8, 9), ...names('Cy', 5, 6, 7, 8, 9)]);
  assert.deepEqual(await titles(ann, 'plans'), [...names('Bo', 7, 6, 5, 4, 3, 2, 1, 0, 11, 10), 'Ann']);
  assert.equal((await titles(bo, 'plans')).length, 13);
});

test('challenges with overlapping days are each counted by their own', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  // An hour on every day from 40 days ago to now, 1 km each.
  for (let i = 0; i <= 40; i++) await share(ann, { start: NOW - i * DAY, active: HOUR, meters: 1000.1 });
  const want = { a: 5, b: 9, c: 1, d: 3 };
  await bo.ask('POST /v1/challenges', challenge({ title: 'a', measure: 'sessions', start: NOW - 5 * DAY, end: NOW }), NOW - DAY);
  await bo.ask('POST /v1/challenges', challenge({ title: 'b', measure: 'sessions', start: NOW - 8 * DAY }));
  await bo.ask('POST /v1/challenges', challenge({ title: 'c', measure: 'sessions', start: NOW }));
  await bo.ask('POST /v1/challenges', challenge({ title: 'd', measure: 'distance', start: NOW - 2 * DAY }));
  // 9 hours; the 28 hours before give 14 in 14 days.
  await bo.ask('POST /v1/challenges', challenge({ title: 'e', measure: 'self', start: NOW - 8 * DAY }));
  const all = (await bo.ask('GET /v1/challenges'))[1].challenges;
  for (const { id } of all) await ann.ask(`PUT /v1/challenges/${id}/me`);
  const got = Object.fromEntries((await bo.ask('GET /v1/challenges'))[1].challenges.map(each => [each.title, each.standings]));
  assert.deepEqual(got, {
    a: rows([ann, want.a], [bo, 0]), b: rows([ann, want.b], [bo, 0]), c: rows([ann, want.c], [bo, 0]),
    d: rows([ann, 3000.3], [bo, 0]), e: rows([ann, 100 * 9 / 14], [bo, 0]) });
});

test('a plan: made, joined, left, deleted', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  const exercises = [{ name: 'Squat', sets: 4 }, { name: 'Row', sets: 3 }];
  assert.deepEqual(await ann.ask('POST /v1/plans', plan()), [200, { id: 1 }]);
  assert.deepEqual(await ann.ask('POST /v1/plans', plan()), [200, { id: 1 }]);
  assert.deepEqual(await ann.ask('POST /v1/plans', plan({ title: 'Legs', at: null, cardio: false, meters: 0, exercises })), [200, { id: 2 }]);
  assert.deepEqual(await ann.ask('POST /v1/plans', plan({ title: 'Legs', at: null, cardio: false, meters: 0, exercises })), [200, { id: 2 }]);
  const seen = async person => (await person.ask('GET /v1/plans'))[1].plans;
  for (let i = 0; i < 2; i++) assert.deepEqual(await bo.ask('PUT /v1/plans/1/me'), done);
  const first = { id: 1, who: ann.who, ...plan(), going: [ann.who, bo.who], me: true };
  assert.deepEqual(await seen(bo), [first, { id: 2, who: ann.who, title: 'Legs', at: null, cardio: false, sport: 'run', meters: 0, exercises, going: [], me: false }]);
  for (let i = 0; i < 2; i++) assert.deepEqual(await bo.ask('DELETE /v1/plans/1/me'), done);
  assert.deepEqual((await seen(bo))[0], { ...first, going: [ann.who], me: false });
  assert.deepEqual(await bo.ask('DELETE /v1/plans/1'), yours);
  assert.deepEqual(await ann.ask('DELETE /v1/plans/1'), done);
  assert.deepEqual(await ann.ask('DELETE /v1/plans/1'), gone);
  assert.deepEqual((await seen(ann)).map(each => each.id), [2]);
});

test('plans with a time come soonest first until six hours after, then the others newest first', async () => {
  const { env, member } = setup();
  const ann = await member('Ann');
  for (const [title, at] of [['Late', NOW + 9 * DAY], ['Copy', null], ['Now', NOW - 6 * HOUR], ['Past', NOW - 6 * HOUR - 1], ['Copy 2', null], ['Next', NOW + HOUR]])
    assert.equal((await ann.ask('POST /v1/plans', plan({ title, at })))[0], 200);
  const titles = async () => (await ann.ask('GET /v1/plans'))[1].plans.map(each => each.title);
  assert.deepEqual(await titles(), ['Now', 'Next', 'Late', 'Copy 2', 'Copy']);
  await tidy(env, NOW);
  assert.deepEqual(await titles(), ['Now', 'Next', 'Late', 'Copy 2', 'Copy']);
  assert.equal(env.DB.raw.prepare('SELECT COUNT(*) n FROM plan').get().n, 5);
});

test('plans that do not read are refused', async () => {
  const { member } = setup();
  const ann = await member('Ann');
  const squat = { name: 'Squat', sets: 4 };
  for (const extra of [{ title: 'x'.repeat(61) }, { at: undefined }, { at: 1.5 }, { at: 'now' }, { cardio: null }, { sport: '' }, { meters: -1 }, { exercises: null }, { who: 1 },
    { exercises: Array(41).fill(squat) }, { exercises: [{ ...squat, name: '' }] }, { exercises: [{ ...squat, sets: 1.5 }] }, { exercises: [{ ...squat, reps: 5 }] }])
    assert.deepEqual(await ann.ask('POST /v1/plans', plan(extra)), body, JSON.stringify(extra).slice(0, 80));
  assert.equal((await ann.ask('POST /v1/plans', plan({ exercises: Array(40).fill(squat) })))[0], 200);
  for (let i = 1; i < 100; i++) await ann.ask('POST /v1/plans', plan({ title: `n${i}` }));
  assert.deepEqual(await ann.ask('POST /v1/plans', plan({ title: 'One more' })), [409, { error: 'full' }]);
});

test('strangers and removed friends meet in no challenge and no plan', async () => {
  const { four } = setup();
  const { ann, bo, cy, dee } = await four();
  await bo.ask('POST /v1/challenges', challenge());
  await bo.ask('POST /v1/plans', plan());
  const all = ['PUT /v1/challenges/1/me', 'DELETE /v1/challenges/1/me', 'DELETE /v1/challenges/1', 'PUT /v1/plans/1/me', 'DELETE /v1/plans/1/me', 'DELETE /v1/plans/1'];
  const shut = async person => {
    for (const route of all) for (const each of [route, route.replace('/1', '/99'), route.replace('/1', '/x')]) assert.deepEqual(await person.ask(each), gone, each);
    assert.deepEqual(await person.ask('GET /v1/challenges'), [200, { challenges: [] }]);
    assert.deepEqual(await person.ask('GET /v1/plans'), [200, { plans: [] }]);
  };
  await shut(dee);
  for (const each of [ann, cy]) for (const route of [all[0], all[3]]) assert.deepEqual(await each.ask(route), done);
  const people = async person => {
    const [{ standings }] = (await person.ask('GET /v1/challenges'))[1].challenges, [{ going }] = (await person.ask('GET /v1/plans'))[1].plans;
    const names = standings.map(each => each.who.name).sort();
    assert.deepEqual(going.map(each => each.name), names);
    return names;
  };
  // Ann and Cy both take part and are not told of each other.
  assert.deepEqual(await people(bo), ['Ann', 'Bo', 'Cy']);
  assert.deepEqual(await people(ann), ['Ann', 'Bo']);
  assert.deepEqual(await people(cy), ['Bo', 'Cy']);
  await meet(ann, cy);
  assert.deepEqual(await people(cy), ['Ann', 'Bo', 'Cy']);
  await bo.ask(`DELETE /v1/friends/${ann.id}`);
  await shut(ann);
  assert.deepEqual(await people(bo), ['Bo', 'Cy']);
  assert.deepEqual(await people(cy), ['Bo', 'Cy']);
});

test('no request reads a whole table', async () => {
  const { env, four } = setup();
  const { ann, bo } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(900)}`, session());
  const [, { id }] = await bo.ask(`POST /v1/sessions/${uid(900)}/comments`, { text: 'Fast' });
  await ann.ask('POST /v1/challenges', challenge());
  await ann.ask('POST /v1/plans', plan());
  for (const route of ['GET /v1/me', 'GET /v1/friends', 'GET /v1/feed', `GET /v1/sessions/${uid(900)}/comments`, 'GET /v1/boards', 'GET /v1/challenges', 'GET /v1/plans',
    `PUT /v1/sessions/${uid(900)}/clap`, `DELETE /v1/sessions/${uid(900)}/clap`, `DELETE /v1/comments/${id}`, 'PUT /v1/challenges/1/me', 'DELETE /v1/challenges/1/me',
    'DELETE /v1/challenges/1', 'PUT /v1/plans/1/me', 'DELETE /v1/plans/1/me', 'DELETE /v1/plans/1', `DELETE /v1/sessions/${uid(900)}`, `DELETE /v1/friends/${bo.id}`])
    assert.ok((await ann.ask(route))[0] < 300, route);
  // Steps through a result put together before are fine; these are the names those go by.
  const small = /^SCAN (person|piece|page|shown|near|CONSTANT ROW|2-ROW VALUES CLAUSE|\(subquery-\d+\)|column\w*)/;
  for (const sql of env.DB.asked) {
    const steps = env.DB.raw.prepare(`EXPLAIN QUERY PLAN ${sql}`).all().map(row => row.detail);
    assert.deepEqual(steps.filter(step => step.startsWith('SCAN') && !small.test(step)), [], sql);
  }
});
