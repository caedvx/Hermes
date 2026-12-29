// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { DAY, HOUR, MINUTE, NOW, meet, session, setup, uid } from './setup.js';

const body = [400, { error: 'body' }], gone = [404, { error: 'gone' }], yours = [403, { error: 'yours' }], done = [204, null];
const feed = async (person, before) => (await person.ask(`GET /v1/feed${before === undefined ? '' : `?before=${before}`}`))[1];

test('a shared session comes back whole to its owner and to friends only', async () => {
  const { four } = setup();
  const { ann, bo, cy, dee } = await four();
  const lines = [{ exercise: 'Bench press', sets: '80 kg × 8, 8, 7' }];
  const sent = session({ cardio: false, sets: 3, grams: 1_840_000, note: 'Good.\nTired.', lines });
  assert.deepEqual(await ann.ask(`PUT /v1/sessions/${uid(1)}`, sent), done);
  const seen = { ...sent, uid: uid(1), who: ann.who, claps: 0, clapped: false, comments: 0 };
  for (const each of [ann, bo]) assert.deepEqual(await feed(each), { sessions: [seen], more: false });
  for (const each of [cy, dee]) assert.deepEqual(await feed(each), { sessions: [], more: false });
});

test('sharing needs a name', async () => {
  const { call, signIn } = setup();
  const token = await signIn();
  assert.deepEqual(await call(`PUT /v1/sessions/${uid(1)}`, { token, body: session() }), { status: 403, body: { error: 'name' } });
});

test('the same uid again replaces the session and keeps what was said', async () => {
  const { env, four } = setup();
  const { ann, bo, dee } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  await bo.ask(`PUT /v1/sessions/${uid(1)}/clap`);
  await bo.ask(`POST /v1/sessions/${uid(1)}/comments`, { text: 'Fast' });
  assert.deepEqual(await ann.ask(`PUT /v1/sessions/${uid(1)}`, session({ title: 'Renamed', meters: 6000 })), done);
  assert.deepEqual(await ann.ask(`PUT /v1/sessions/${uid(1)}`, session({ title: 'Renamed', meters: 6000 })), done);
  const { sessions } = await feed(ann);
  assert.equal(sessions.length, 1);
  assert.deepEqual([sessions[0].title, sessions[0].meters, sessions[0].claps, sessions[0].comments], ['Renamed', 6000, 1, 1]);
  for (const each of [bo, dee]) assert.deepEqual(await each.ask(`PUT /v1/sessions/${uid(1)}`, session({ title: 'Mine' })), [409, { error: 'taken' }]);
  assert.equal((await feed(ann)).sessions[0].title, 'Renamed');
  assert.equal(env.DB.raw.prepare('SELECT account FROM shared').get().account, ann.id);
});

test('sessions that do not read are refused', async () => {
  const { member } = setup();
  const ann = await member('Ann');
  const put = (extra, id = uid(1)) => ann.ask(`PUT /v1/sessions/${id}`, typeof extra === 'string' ? extra : session(extra));
  const long = n => 'x'.repeat(n);
  const line = { exercise: 'Row', sets: '5' };
  for (const extra of [
    { cardio: 1 }, { sport: 'swim' }, { sport: 'toString' }, { start: -1 }, { start: 1.5 }, { start: '5' }, { start: NOW + DAY + 1 }, { active: 48 * HOUR + 1 },
    { active: -1 }, { meters: -0.1 }, { meters: '5' }, { meters: 1e300 }, { climb: -1 }, { sets: 1.5 }, { sets: -1 }, { grams: -1 }, { grams: null }, { grams: 1e15 },
    { title: long(61) }, { title: null }, { note: long(501) }, { note: 'a\u0000' }, { note: 'a\tb' }, { splits: Array(201).fill(1) }, { splits: [-1] }, { splits: {} },
    { route: long(20_001) }, { route: 5 }, { lines: Array(61).fill(line) }, { lines: [{ ...line, exercise: long(61) }] }, { lines: [{ ...line, sets: long(201) }] },
    { lines: [{ exercise: 'Row' }] }, { lines: [{ ...line, extra: 1 }] }, { lines: [null] }, { muscles: { chest: 1 } }, { muscles: { 4: -1 } }, { muscles: { 4: '3' } },
    { muscles: { 100: 1 } }, { muscles: [1] }, { extra: 1 }, { uid: uid(1) }, { title: undefined }, '{"cardio": true', '',
  ]) assert.deepEqual(await put(extra), body, JSON.stringify(extra).slice(0, 80));
  for (const id of ['short', long(65), '%7B01900000-0000-7000-8000%7D', '2026-12-28']) assert.deepEqual(await put({}, id), body, id);
  assert.deepEqual(await put(JSON.stringify(session()) + ' '.repeat(60_000)), body);
  assert.deepEqual(await feed(ann), { sessions: [], more: false });
  assert.deepEqual(await put({
    title: ` ${long(60)} `, note: long(500), splits: Array(200).fill(1), route: long(20_000), start: NOW + DAY, active: 48 * HOUR,
    lines: Array(60).fill({ exercise: long(60), sets: long(200) }), muscles: { 0: 0.5, 18: 2 },
  }), done);
  assert.equal((await feed(ann)).sessions[0].title, long(60));
});

test('the feed comes twenty at a time, newest first, none twice and none left out', async () => {
  const { four } = setup();
  const { ann, bo, cy } = await four();
  for (let i = 0; i < 45; i++) await [ann, bo, cy][i % 3].ask(`PUT /v1/sessions/${uid(i)}`, session({ start: NOW - i * HOUR }));
  const got = [];
  let before;
  for (const [size, more] of [[20, true], [20, true], [5, false]]) {
    const page = await feed(bo, before);
    assert.deepEqual([page.sessions.length, page.more], [size, more]);
    got.push(...page.sessions.map(each => each.uid));
    before = page.sessions.at(-1).start;
  }
  assert.deepEqual(got, Array.from({ length: 45 }, (_, i) => uid(i)));
  assert.deepEqual(await feed(bo, before), { sessions: [], more: false });
  assert.equal((await feed(ann)).sessions.length, 20);
  for (const bad of ['', 'x', '-1', '1.5', '9'.repeat(16)]) assert.deepEqual(await ann.ask(`GET /v1/feed?before=${bad}`), [400, { error: 'before' }]);
});

test('sessions of the same moment are not lost between two pages', async () => {
  const { member } = setup();
  const ann = await member('Ann');
  for (let i = 0; i < 24; i++) await ann.ask(`PUT /v1/sessions/${uid(i)}`, session({ start: NOW - Math.min(i, 18) * HOUR - (i > 21 ? HOUR : 0) }));
  const first = await feed(ann);
  assert.deepEqual([first.sessions.length, first.more], [18, true]);
  const second = await feed(ann, first.sessions.at(-1).start);
  assert.deepEqual([second.sessions.length, second.more], [6, false]);
});

test('an account keeps its newest thousand', async () => {
  const { env, member } = setup();
  const ann = await member('Ann'), bo = await member('Bo');
  const old = env.DB.raw.prepare(`INSERT INTO shared VALUES(?, ?, 1, 'run', ?, 0, 0, 0, 0, 0, '{}')`);
  for (let i = 0; i < 1000; i++) old.run(uid(i), ann.id, i);
  old.run(uid(5000), bo.id, 0);
  assert.deepEqual(await ann.ask(`PUT /v1/sessions/${uid(2000)}`, session()), done);
  const kept = id => env.DB.raw.prepare('SELECT COUNT(*) n, MIN(start) first FROM shared WHERE account = ?').get(id);
  assert.deepEqual({ ...kept(ann.id) }, { n: 1000, first: 1 });
  assert.equal(kept(bo.id).n, 1);
});

test('only the owner takes a session back', async () => {
  const { env, four } = setup();
  const { ann, bo, cy } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  await bo.ask(`PUT /v1/sessions/${uid(1)}/clap`);
  await bo.ask(`POST /v1/sessions/${uid(1)}/comments`, { text: 'Fast' });
  assert.deepEqual(await bo.ask(`DELETE /v1/sessions/${uid(1)}`), yours);
  assert.deepEqual(await cy.ask(`DELETE /v1/sessions/${uid(1)}`), done);
  assert.equal((await feed(ann)).sessions.length, 1);
  assert.deepEqual(await ann.ask(`DELETE /v1/sessions/${uid(1)}`), done);
  assert.deepEqual(await ann.ask(`DELETE /v1/sessions/${uid(1)}`), done);
  for (const table of ['shared', 'clap', 'comment']) assert.equal(env.DB.raw.prepare(`SELECT COUNT(*) n FROM ${table}`).get().n, 0, table);
});

test('a uid stays with its account when the session is gone', async () => {
  const { four } = setup();
  const { ann, bo, dee } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  await ann.ask(`DELETE /v1/sessions/${uid(1)}`);
  for (const each of [bo, dee]) assert.deepEqual(await each.ask(`PUT /v1/sessions/${uid(1)}`, session()), [409, { error: 'taken' }]);
  assert.deepEqual((await feed(bo)).sessions, []);
  assert.deepEqual(await ann.ask(`PUT /v1/sessions/${uid(1)}`, session()), done);
  await ann.ask('DELETE /v1/account');
  assert.deepEqual(await bo.ask(`PUT /v1/sessions/${uid(1)}`, session()), done);
});

test('sixty comments an hour, five hundred on a session', async () => {
  const { env, four } = setup();
  const { ann, bo } = await four();
  const path = `POST /v1/sessions/${uid(1)}/comments`;
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  const all = await Promise.all(Array.from({ length: 65 }, (_, i) => bo.ask(path, { text: `n${i}` })));
  assert.equal(all.filter(([status]) => status === 200).length, 60);
  assert.deepEqual(await bo.ask(path, { text: 'more' }), [429, { error: 'wait' }]);
  assert.equal((await ann.ask(path, { text: 'mine' }))[0], 200);
  const add = env.DB.raw.prepare('INSERT INTO comment(uid, account, text, at) VALUES(?, ?, ?, 0)');
  for (let i = 61; i < 499; i++) add.run(uid(1), ann.id, 'x');
  assert.equal((await bo.ask(path, { text: 'last' }, NOW + HOUR))[0], 200);
  assert.deepEqual(await ann.ask(path, { text: 'over' }, NOW + HOUR), [409, { error: 'full' }]);
  assert.equal((await bo.ask(path, { text: 'last' }, NOW + HOUR))[0], 200);
});

test('a clap counts once and can be taken back', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  for (let i = 0; i < 2; i++) assert.deepEqual(await bo.ask(`PUT /v1/sessions/${uid(1)}/clap`), done);
  const claps = async person => { const [{ claps, clapped }] = (await feed(person)).sessions; return [claps, clapped]; };
  assert.deepEqual(await claps(bo), [1, true]);
  assert.deepEqual(await claps(ann), [1, false]);
  for (let i = 0; i < 2; i++) assert.deepEqual(await bo.ask(`DELETE /v1/sessions/${uid(1)}/clap`), done);
  assert.deepEqual(await claps(bo), [0, false]);
});

test('comments: written, sent twice, listed, taken back', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  const path = `/v1/sessions/${uid(1)}/comments`;
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  assert.deepEqual(await bo.ask(`POST ${path}`, { text: ' Fast\nrun ' }), [200, { id: 1, at: NOW }]);
  assert.deepEqual(await bo.ask(`POST ${path}`, { text: 'Fast\nrun' }, NOW + MINUTE), [200, { id: 1, at: NOW }]);
  assert.deepEqual(await ann.ask(`POST ${path}`, { text: 'Fast\nrun' }, NOW + MINUTE), [200, { id: 2, at: NOW + MINUTE }]);
  assert.deepEqual(await bo.ask(`POST ${path}`, { text: 'Fast\nrun' }, NOW + HOUR), [200, { id: 3, at: NOW + HOUR }]);
  for (const each of [ann, bo]) {
    assert.deepEqual(await each.ask(`GET ${path}`), [200, { comments: [
      { id: 1, who: bo.who, text: 'Fast\nrun', at: NOW }, { id: 2, who: ann.who, text: 'Fast\nrun', at: NOW + MINUTE }, { id: 3, who: bo.who, text: 'Fast\nrun', at: NOW + HOUR }] }]);
  }
  for (const bad of [{}, { text: '' }, { text: ' \n ' }, { text: 'x'.repeat(501) }, { text: 5 }, { text: 'a\u001b[31m' }, { text: 'a', at: 1 }])
    assert.deepEqual(await bo.ask(`POST ${path}`, bad), body, JSON.stringify(bad));
  assert.deepEqual(await bo.ask('DELETE /v1/comments/2'), yours);
  assert.deepEqual(await bo.ask('DELETE /v1/comments/1'), done);
  assert.deepEqual(await bo.ask('DELETE /v1/comments/1'), gone);
  assert.deepEqual(await ann.ask('DELETE /v1/comments/3'), done);
  assert.deepEqual((await bo.ask(`GET ${path}`))[1].comments.map(each => each.id), [2]);
  assert.equal((await feed(bo)).sessions[0].comments, 1);
});

test('of many comments the last two hundred are listed, oldest first', async () => {
  const { env, member } = setup();
  const ann = await member('Ann');
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  const add = env.DB.raw.prepare('INSERT INTO comment(uid, account, text, at) VALUES(?, ?, ?, ?)');
  for (let i = 1; i <= 205; i++) add.run(uid(1), ann.id, `n${i}`, i);
  const { comments } = (await ann.ask(`GET /v1/sessions/${uid(1)}/comments`))[1];
  assert.deepEqual([comments.length, comments[0].text, comments.at(-1).text], [200, 'n6', 'n205']);
});

test('to a stranger a session looks like one that never was', async () => {
  const { four } = setup();
  const { ann, bo, cy, dee } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  await bo.ask(`POST /v1/sessions/${uid(1)}/comments`, { text: 'Fast' });
  const everything = async (person, id, comment) => [
    await person.ask(`PUT /v1/sessions/${id}/clap`), await person.ask(`DELETE /v1/sessions/${id}/clap`), await person.ask(`GET /v1/sessions/${id}/comments`),
    await person.ask(`POST /v1/sessions/${id}/comments`, { text: 'Hi' }), await person.ask(`DELETE /v1/comments/${comment}`)];
  for (const each of [cy, dee]) {
    assert.deepEqual(await everything(each, uid(1), 1), Array(5).fill(gone));
    assert.deepEqual(await everything(each, uid(9), 9), Array(5).fill(gone));
  }
  const [seen] = (await feed(ann)).sessions;
  assert.deepEqual([seen.claps, seen.comments], [0, 1]);
});

test('friends who do not know each other do not meet under a session', async () => {
  const { four } = setup();
  const { ann, bo, cy } = await four();
  const path = `/v1/sessions/${uid(1)}`;
  await bo.ask(`PUT ${path}`, session());
  for (const each of [ann, cy]) {
    await each.ask(`PUT ${path}/clap`);
    await each.ask(`POST ${path}/comments`, { text: each.who.name });
  }
  const view = async person => {
    const [{ claps, clapped, comments }] = (await feed(person)).sessions;
    return [claps, clapped, comments, (await person.ask(`GET ${path}/comments`))[1].comments.map(each => each.text)];
  };
  assert.deepEqual(await view(bo), [2, false, 2, ['Ann', 'Cy']]);
  assert.deepEqual(await view(ann), [1, true, 1, ['Ann']]);
  assert.deepEqual(await view(cy), [1, true, 1, ['Cy']]);
  assert.deepEqual(await ann.ask('DELETE /v1/comments/2'), gone);
});

test('a removed friend loses sight of everything, both ways', async () => {
  const { four } = setup();
  const { ann, bo, cy } = await four();
  await meet(ann, cy);
  for (const [i, each] of [ann, bo].entries()) await each.ask(`PUT /v1/sessions/${uid(i)}`, session());
  await bo.ask(`PUT /v1/sessions/${uid(0)}/clap`);
  await bo.ask(`POST /v1/sessions/${uid(0)}/comments`, { text: 'Mine, on hers' });
  await ann.ask(`DELETE /v1/friends/${bo.id}`);
  for (const [person, other] of [[ann, 1], [bo, 0]]) {
    assert.deepEqual((await feed(person)).sessions.map(each => each.who.name), [person.who.name]);
    assert.deepEqual(await person.ask(`PUT /v1/sessions/${uid(other)}/clap`), gone);
    assert.deepEqual(await person.ask(`DELETE /v1/sessions/${uid(other)}/clap`), gone);
    assert.deepEqual(await person.ask(`GET /v1/sessions/${uid(other)}/comments`), gone);
    assert.deepEqual(await person.ask(`POST /v1/sessions/${uid(other)}/comments`, { text: 'Hi' }), gone);
  }
  // Cy knows both, yet what Bo said to Ann is gone from under her session.
  const [hers] = (await feed(cy)).sessions.filter(each => each.who.id === ann.id);
  assert.deepEqual([hers.claps, hers.comments], [0, 0]);
  assert.deepEqual(await cy.ask(`GET /v1/sessions/${uid(0)}/comments`), [200, { comments: [] }]);
  assert.deepEqual(await cy.ask('DELETE /v1/comments/1'), gone);
  // One's own words can always be taken back.
  assert.deepEqual(await bo.ask('DELETE /v1/comments/1'), done);
});

test('a member lists all of their own sessions, and nobody else\'s', async () => {
  const { four } = setup();
  const { ann, bo } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session({ start: 1000 }));
  await ann.ask(`PUT /v1/sessions/${uid(2)}`, session({ start: 2000 }));
  await bo.ask(`PUT /v1/sessions/${uid(3)}`, session({ start: 3000 }));
  assert.deepEqual(await ann.ask('GET /v1/sessions'), [200, { sessions: [{ uid: uid(2), start: 2000 }, { uid: uid(1), start: 1000 }] }]);
  await ann.ask(`DELETE /v1/sessions/${uid(2)}`);
  assert.deepEqual(await ann.ask('GET /v1/sessions'), [200, { sessions: [{ uid: uid(1), start: 1000 }] }]);
});
