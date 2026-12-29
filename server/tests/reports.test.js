// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { digest, tidy } from '../src/worker.js';
import { DAY, NOW, session, setup, uid } from './setup.js';

const done = [204, null], gone = [404, { error: 'gone' }], body = [400, { error: 'body' }];
const kept = env => env.DB.raw.prepare('SELECT account, about, kind, ref, text FROM report ORDER BY id').all().map(row => ({ ...row }));

test('a friend reports a session or a comment, and a copy of it is kept', async () => {
  const { env, four, mails } = setup({ REPORT_TO: 'owner@example.com' });
  const { ann, bo } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session({ title: 'Rude', note: 'Very' }));
  const [, { id }] = await ann.ask(`POST /v1/sessions/${uid(1)}/comments`, { text: 'Ruder' });
  const before = mails.length;
  assert.deepEqual(await bo.ask('POST /v1/reports', { kind: 'session', ref: uid(1), text: '' }), done);
  assert.deepEqual(await bo.ask('POST /v1/reports', { kind: 'session', ref: uid(1), text: '' }), done);
  assert.deepEqual(await bo.ask('POST /v1/reports', { kind: 'comment', ref: String(id), text: '' }), done);
  assert.deepEqual(kept(env), [
    { account: bo.id, about: ann.id, kind: 'session', ref: uid(1), text: 'Ann\nRude\nVery' },
    { account: bo.id, about: ann.id, kind: 'comment', ref: String(id), text: 'Ann\nRuder' },
  ]);
  const sent = mails.slice(before);
  assert.deepEqual(sent.map(mail => mail.to), ['owner@example.com', 'owner@example.com']);
  // What was said and by whom stays on the server.
  assert.doesNotMatch(JSON.stringify(sent), /Ann|Rude|bo@/);
});

test('an answer of the help can be reported by its reader', async () => {
  const { env, member } = setup();
  const ann = await member('Ann');
  assert.deepEqual(await ann.ask('POST /v1/reports', { kind: 'answer', ref: '', text: 'Do 90 sets' }), done);
  assert.deepEqual(kept(env), [{ account: ann.id, about: null, kind: 'answer', ref: '', text: 'Do 90 sets' }]);
  assert.deepEqual(await ann.ask('POST /v1/reports', { kind: 'answer', ref: '', text: '' }), body);
});

test('nobody reports what they cannot see, or their own', async () => {
  const { env, four } = setup();
  const { ann, bo, cy } = await four();
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  const [, { id }] = await bo.ask(`POST /v1/sessions/${uid(1)}/comments`, { text: 'Hi' });
  for (const [who, kind, ref] of [[cy, 'session', uid(1)], [cy, 'comment', String(id)], [ann, 'session', uid(1)], [bo, 'comment', String(id)], [ann, 'comment', '99'], [ann, 'session', 'x']])
    assert.deepEqual(await who.ask('POST /v1/reports', { kind, ref, text: '' }), gone);
  assert.deepEqual(await ann.ask('POST /v1/reports', { kind: 'person', ref: '', text: '' }), body);
  assert.deepEqual(kept(env), []);
});

test('reports are limited, go after half a year, and go with the account they are about', async () => {
  const { env, four } = setup();
  const { ann, bo } = await four();
  for (let i = 0; i < 20; i++) assert.equal((await ann.ask('POST /v1/reports', { kind: 'answer', ref: '', text: `Bad ${i}` }))[0], 204);
  assert.deepEqual(await ann.ask('POST /v1/reports', { kind: 'answer', ref: '', text: 'Bad' }), [429, { error: 'wait' }]);
  await ann.ask(`PUT /v1/sessions/${uid(1)}`, session());
  await bo.ask('POST /v1/reports', { kind: 'session', ref: uid(1), text: '' });
  await ann.ask('DELETE /v1/account');
  // Without its reader an answer is about nobody.
  assert.deepEqual(new Set(kept(env).map(row => `${row.kind} ${row.account}`)), new Set(['answer null']));
  await tidy(env, NOW + 179 * DAY);
  assert.equal(kept(env).length, 20);
  await tidy(env, NOW + 181 * DAY);
  assert.equal(kept(env).length, 0);
});

test('a barred address gets no code', async () => {
  const { env, call, mails } = setup();
  env.DB.raw.prepare('INSERT INTO barred(hash, at) VALUES(?, ?)').run(await digest('bad@example.com'), NOW);
  assert.deepEqual(await call('POST /v1/code', { body: { email: ' Bad@example.com ' } }), { status: 403, body: { error: 'barred' } });
  assert.equal(mails.length, 0);
});
