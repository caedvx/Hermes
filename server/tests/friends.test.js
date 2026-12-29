// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from 'node:assert/strict';
import { DatabaseSync } from 'node:sqlite';
import { test } from 'node:test';
import { HOUR, NOW, meet, migrations, session, setup, uid } from './setup.js';

const error = word => ({ error: word });

test('the new tables keep every account and sign-in there is', () => {
  const db = new DatabaseSync(':memory:');
  db.exec(migrations[0]);
  db.exec(`INSERT INTO account VALUES (3, 'a@example.com', 5, 9), (8, 'b@example.com', 6, 0); INSERT INTO session VALUES ('h', 3, 7);
    INSERT INTO spending VALUES (3, '2026-12', 40)`);
  db.exec(migrations[1]);
  assert.deepEqual(db.prepare('SELECT * FROM account ORDER BY id').all().map(row => ({ ...row })), [
    { id: 3, email: 'a@example.com', created: 5, premium_until: 9, name: '', code: null },
    { id: 8, email: 'b@example.com', created: 6, premium_until: 0, name: '', code: null }]);
  assert.equal(db.prepare('SELECT COUNT(*) n FROM session').get().n, 1);
  assert.equal(db.prepare('SELECT micros FROM spending').get().micros, 40);
});

test('everything needs a session', async () => {
  const { call } = setup();
  const u = uid(1);
  for (const route of ['GET /v1/me', 'PUT /v1/me', 'POST /v1/me/code', 'GET /v1/friends', 'POST /v1/friends', 'DELETE /v1/friends/1', 'GET /v1/feed',
    'GET /v1/sessions', `PUT /v1/sessions/${u}`, `DELETE /v1/sessions/${u}`, `PUT /v1/sessions/${u}/clap`, `DELETE /v1/sessions/${u}/clap`,
    `GET /v1/sessions/${u}/comments`, `POST /v1/sessions/${u}/comments`, 'DELETE /v1/comments/1', 'GET /v1/boards', 'GET /v1/challenges',
    'POST /v1/challenges', 'PUT /v1/challenges/1/me', 'DELETE /v1/challenges/1/me', 'DELETE /v1/challenges/1', 'GET /v1/plans',
    'POST /v1/plans', 'PUT /v1/plans/1/me', 'DELETE /v1/plans/1/me', 'DELETE /v1/plans/1'])
    assert.deepEqual(await call(route), { status: 401, body: error('session') }, route);
  for (const route of ['GET /v1/nothing', 'GET /v1/friends/1', 'GET /v1/feed/x', 'POST /v1/me'])
    assert.deepEqual(await call(route), { status: 404, body: error('route') }, route);
});

test('someone new has no name and no code, and with a name a code that stays', async () => {
  const { env, call, signIn } = setup();
  const token = await signIn();
  assert.deepEqual((await call('GET /v1/me', { token })).body, { email: 'a@example.com', premium: false, id: 1, name: '', code: '' });
  assert.deepEqual(await call('POST /v1/me/code', { token }), { status: 403, body: error('name') });
  assert.equal(env.DB.raw.prepare('SELECT code FROM account').get().code, null);
  await call('PUT /v1/me', { token, body: { name: 'Ann' } });
  const { body } = await call('GET /v1/me', { token });
  assert.match(body.code, /^[ACDEFGHJKMNPQRTUVWXY34679]{8}$/);
  assert.deepEqual(body, { email: 'a@example.com', premium: false, id: 1, name: 'Ann', code: body.code });
  assert.equal((await call('GET /v1/me', { token })).body.code, body.code);
});

test('a name is 1 to 30 characters', async () => {
  const { member } = setup();
  const ann = await member('Ann');
  const name = async () => (await ann.ask('GET /v1/me'))[1].name;
  assert.equal((await ann.ask('PUT /v1/me', { name: `  ${'å'.repeat(30)} ` }))[0], 204);
  assert.equal(await name(), 'å'.repeat(30));
  for (const body of [{}, { name: '' }, { name: '  ' }, { name: '\u200b' }, { name: 'x'.repeat(31) }, { name: 5 }, { name: null }, { name: 'a\u0007b' },
    { name: 'a\nb' }, { name: '\ud800' }, { name: 'Ann', email: 'x' }, [], null, 'no json', 'x'.repeat(60_001)])
    assert.deepEqual(await ann.ask('PUT /v1/me', body), [400, error('body')], JSON.stringify(body));
  assert.equal(await name(), 'å'.repeat(30));
});

test('a code makes friends both ways, however often and however typed', async () => {
  const { member } = setup();
  const ann = await member('ann'), bo = await member('Bo');
  assert.deepEqual(await ann.ask('POST /v1/friends', { code: bo.code }), [200, { friend: bo.who }]);
  assert.deepEqual(await ann.ask('POST /v1/friends', { code: ` ${bo.code.slice(0, 4).toLowerCase()}-${bo.code.slice(4)} ` }), [200, { friend: bo.who }]);
  assert.deepEqual(await bo.ask('POST /v1/friends', { code: ann.code }), [200, { friend: ann.who }]);
  assert.deepEqual(await bo.ask('GET /v1/friends'), [200, { friends: [ann.who] }]);
  const cy = await member('Cy');
  await meet(cy, bo);
  assert.deepEqual(await bo.ask('GET /v1/friends'), [200, { friends: [ann.who, cy.who] }]);
  assert.deepEqual(await ann.ask('GET /v1/friends'), [200, { friends: [bo.who] }]);
});

test('codes that make no friend', async () => {
  const { member, signIn, call } = setup();
  const ann = await member('Ann');
  assert.deepEqual(await ann.ask('POST /v1/friends', { code: 'ACDEFGHJ' }), [404, error('code')]);
  assert.deepEqual(await ann.ask('POST /v1/friends', { code: ann.code }), [409, error('self')]);
  for (const body of [{}, { code: 12345678 }, { code: '' }, { code: 'x'.repeat(41) }, { code: ann.code, id: 1 }])
    assert.deepEqual(await ann.ask('POST /v1/friends', body), [400, error('body')]);
  const token = await signIn('nameless@example.com');
  assert.deepEqual(await call('POST /v1/friends', { token, body: { code: ann.code } }), { status: 403, body: error('name') });
});

test('a new code replaces the old one', async () => {
  const { member } = setup();
  const ann = await member('Ann'), bo = await member('Bo');
  const [status, { code }] = await ann.ask('POST /v1/me/code');
  assert.equal(status, 200);
  assert.notEqual(code, ann.code);
  assert.deepEqual(await bo.ask('POST /v1/friends', { code: ann.code }), [404, error('code')]);
  assert.equal((await bo.ask('POST /v1/friends', { code }))[0], 200);
});

test('twenty tries an hour, wrong ones too, and also when sent at once', async () => {
  const { member } = setup();
  const ann = await member('Ann'), bo = await member('Bo');
  const tries = await Promise.all(Array.from({ length: 25 }, () => ann.ask('POST /v1/friends', { code: 'WRONG' })));
  assert.equal(tries.filter(([status]) => status === 404).length, 20);
  assert.deepEqual(await ann.ask('POST /v1/friends', { code: bo.code }), [429, error('wait')]);
  assert.equal((await bo.ask('POST /v1/friends', { code: ann.code }))[0], 200);
  assert.equal((await ann.ask('POST /v1/friends', { code: bo.code }, NOW + HOUR))[0], 200);
});

test('a hundred friends are the most, for either side', async () => {
  const { env, member } = setup();
  const ann = await member('Ann'), bo = await member('Bo'), cy = await member('Cy');
  await meet(ann, bo);
  for (let id = 101; id < 200; id++) {
    env.DB.raw.exec(`INSERT INTO account(id, email, created, name) VALUES(${id}, 'n${id}@example.com', 0, 'N${id}');
      INSERT INTO friend VALUES(${ann.id}, ${id}), (${id}, ${ann.id})`);
  }
  assert.deepEqual(await ann.ask('POST /v1/friends', { code: cy.code }), [409, error('full')]);
  assert.deepEqual(await cy.ask('POST /v1/friends', { code: ann.code }), [409, error('full')]);
  assert.equal((await ann.ask('POST /v1/friends', { code: bo.code }))[0], 200);
  assert.deepEqual(await cy.ask('GET /v1/friends'), [200, { friends: [] }]);
  await ann.ask(`DELETE /v1/friends/${bo.id}`);
  const [, { code }] = await ann.ask('GET /v1/me');
  assert.equal((await cy.ask('POST /v1/friends', { code }))[0], 200);
});

test('parting works both ways, and strangers look like nobody', async () => {
  const { four } = setup();
  const { ann, bo, cy } = await four();
  for (const id of [cy.id, ann.id, 999, 0, 'x', '1e3']) assert.deepEqual(await ann.ask(`DELETE /v1/friends/${id}`), [404, error('gone')], String(id));
  assert.deepEqual(await bo.ask(`DELETE /v1/friends/${ann.id}`), [204, null]);
  assert.deepEqual(await bo.ask(`DELETE /v1/friends/${ann.id}`), [404, error('gone')]);
  assert.deepEqual(await ann.ask('GET /v1/friends'), [200, { friends: [] }]);
  assert.deepEqual(await bo.ask('GET /v1/friends'), [200, { friends: [cy.who] }]);
});

test('a removed friend does not come back with the old code', async () => {
  const { four } = setup();
  const { ann, bo, cy } = await four();
  const code = async person => (await person.ask('GET /v1/me'))[1].code;
  await ann.ask(`DELETE /v1/friends/${cy.id}`);
  assert.equal(await code(ann), ann.code);
  await ann.ask(`DELETE /v1/friends/${bo.id}`);
  const fresh = await code(ann);
  assert.match(fresh, /^\w{8}$/);
  assert.notEqual(fresh, ann.code);
  assert.deepEqual(await bo.ask('POST /v1/friends', { code: ann.code }), [404, error('code')]);
  assert.equal(await code(bo), bo.code);
  await ann.ask(`DELETE /v1/friends/${bo.id}`);
  assert.equal(await code(ann), fresh);
});

test('a deleted account leaves nothing behind in any table', async () => {
  const { env, four, premium } = setup();
  const { ann, bo, cy } = await four();
  await meet(ann, cy);
  premium('ann@example.com');
  for (const [i, each] of [ann, bo].entries()) {
    assert.equal((await each.ask(`PUT /v1/sessions/${uid(i)}`, session()))[0], 204);
    assert.equal((await each.ask('POST /v1/challenges', { title: 'Go', measure: 'time', start: NOW, end: NOW + 48 * HOUR }))[0], 200);
    assert.equal((await each.ask('POST /v1/plans', { title: 'Go', at: NOW + HOUR, cardio: true, sport: 'run', meters: 0, exercises: [] }))[0], 200);
  }
  for (const each of [ann, bo, cy]) {
    for (const i of [0, 1]) {
      assert.equal((await each.ask(`PUT /v1/sessions/${uid(i)}/clap`))[0], 204);
      assert.equal((await each.ask(`POST /v1/sessions/${uid(i)}/comments`, { text: 'Well done' }))[0], 200);
      assert.equal((await each.ask(`PUT /v1/challenges/${i + 1}/me`))[0], 204);
      assert.equal((await each.ask(`PUT /v1/plans/${i + 1}/me`))[0], 204);
    }
  }
  env.DB.raw.exec(`INSERT INTO spending VALUES (${ann.id}, '2026-12', 40)`);
  const db = env.DB.raw;
  const tables = db.prepare(`SELECT name FROM sqlite_schema WHERE type = 'table' AND name NOT LIKE 'sqlite_%'`).all().map(row => row.name);
  const theirs = () => tables.flatMap(table => {
    const columns = db.prepare(`PRAGMA table_info(${table})`).all().map(row => row.name);
    const people = columns.filter(name => ['account', 'friend'].includes(name));
    if (table === 'account') people.push('id');
    const where = [...people.map(name => `${name} = ${ann.id}`), ...(table === 'tally' ? [`what IN ('join ${ann.id}', 'talk ${ann.id}')`] : [])];
    return where.length && db.prepare(`SELECT COUNT(*) n FROM ${table} WHERE ${where.join(' OR ')}`).get().n ? [table] : [];
  });
  assert.deepEqual(theirs().sort(), ['account', 'challenge', 'clap', 'comment', 'friend', 'going', 'member', 'owned', 'plan', 'session', 'shared', 'spending', 'tally']);
  assert.equal((await ann.ask('DELETE /v1/account'))[0], 204);
  assert.deepEqual(theirs(), []);
  assert.equal(db.prepare(`SELECT COUNT(*) n FROM tally WHERE what LIKE 'talk %'`).get().n, 2);
  assert.deepEqual(db.prepare('PRAGMA foreign_key_check').all(), []);
  const left = table => db.prepare(`SELECT COUNT(*) n FROM ${table}`).get().n;
  assert.deepEqual(['shared', 'clap', 'comment', 'challenge', 'member', 'plan', 'going'].map(left), [1, 2, 2, 1, 2, 1, 2]);
  assert.deepEqual(await cy.ask('GET /v1/friends'), [200, { friends: [bo.who] }]);
});
