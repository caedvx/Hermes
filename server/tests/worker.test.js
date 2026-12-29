// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { most, read } from '../src/coach.js';
import { EVIDENCE } from '../src/evidence.js';
import { handle, readEmail, tidy } from '../src/worker.js';
import { DAY, MINUTE, NOW, setup } from './setup.js';

const question = { log: 'Today is 2026-12-28.', turns: [{ mine: true, text: 'What now?' }] };
const reply = (answer, usage = { input_tokens: 2000, output_tokens: 100 }) => async () =>
  Response.json({ output: [{ type: 'reasoning' }, { type: 'message', content: [{ type: 'output_text', text: JSON.stringify(answer) }] }], usage });

test('a mailed code signs in once', async () => {
  const { call, code, mails } = setup();
  await call('POST /v1/code', { body: { email: ' A@Example.com ' } });
  assert.equal(mails[0].to, 'a@example.com');
  assert.match(code(), /^\d{6}$/);
  const first = await call('POST /v1/session', { body: { email: 'a@example.com', code: code() } });
  assert.equal(first.status, 200);
  assert.equal(first.body.premium, false);
  assert.equal((await call('GET /v1/me', { token: first.body.token })).body.email, 'a@example.com');
  assert.equal((await call('POST /v1/session', { body: { email: 'a@example.com', code: code() } })).status, 401);
});

test('neither codes nor tokens are stored as they are', async () => {
  const { env, call, code, signIn } = setup();
  const token = await signIn();
  await call('POST /v1/code', { body: { email: 'b@example.com' } });
  const rows = JSON.stringify(['code', 'session'].map(t => env.DB.raw.prepare(`SELECT * FROM ${t}`).all()));
  assert.ok(!rows.includes(token) && !rows.includes(`"${code()}"`));
});

test('five wrong tries use a code up, also sent at once', async () => {
  const { call, code } = setup();
  await call('POST /v1/code', { body: { email: 'a@example.com' } });
  const wrong = code() === '000000' ? '000001' : '000000';
  await Promise.all(Array.from({ length: 5 }, () => call('POST /v1/session', { body: { email: 'a@example.com', code: wrong } })));
  assert.equal((await call('POST /v1/session', { body: { email: 'a@example.com', code: code() } })).status, 401);
});

test('a code is old after ten minutes and good for its own address only', async () => {
  const { call, code } = setup();
  await call('POST /v1/code', { body: { email: 'a@example.com' } });
  assert.equal((await call('POST /v1/session', { body: { email: 'b@example.com', code: code() } })).status, 401);
  assert.equal((await call('POST /v1/session', { body: { email: 'a@example.com', code: code() }, now: NOW + 10 * MINUTE })).status, 401);
});

test('an address gets three codes an hour', async () => {
  const { call, mails } = setup();
  for (let i = 0; i < 3; i++) assert.equal((await call('POST /v1/code', { body: { email: 'a@example.com' } })).status, 204);
  assert.equal((await call('POST /v1/code', { body: { email: 'a@example.com' } })).status, 429);
  assert.equal((await call('POST /v1/code', { body: { email: 'b@example.com' } })).status, 204);
  assert.equal((await call('POST /v1/code', { body: { email: 'a@example.com' }, now: NOW + 60 * MINUTE })).status, 204);
  assert.equal(mails.length, 5);
});

test('what is no address is refused', () => {
  for (const bad of ['', 'a', 'a@b', "a'@b.se", 'a b@c.se', 'a@b.se\nBcc: x@y.se', 'a@b.se,c@d.se', null, 5, `${'a'.repeat(250)}@b.se`])
    assert.equal(readEmail(bad), null, String(bad));
  assert.equal(readEmail('First.Last+gym@mail.example.se'), 'first.last+gym@mail.example.se');
});

test('an address mail cannot go to yet is told so', async () => {
  const closed = Object.assign(new Error('no'), { code: 'E_RECIPIENT_PLAN_RESTRICTED' });
  const { call } = setup({ EMAIL: { send: async () => { throw closed; } } });
  assert.deepEqual(await call('POST /v1/code', { body: { email: 'a@example.com' } }), { status: 503, body: { error: 'closed' } });
});

test('the coach answers premium accounts only, and never without a session', async () => {
  const { call, signIn, premium } = setup();
  const never = () => assert.fail('asked OpenAI');
  assert.equal((await call('POST /v1/coach', { body: question, fetcher: never })).status, 401);
  assert.equal((await call('POST /v1/coach', { body: question, token: 'x'.repeat(43), fetcher: never })).status, 401);
  const token = await signIn();
  assert.deepEqual(await call('POST /v1/coach', { body: question, token, fetcher: never }), { status: 403, body: { error: 'premium' } });
  premium('a@example.com');
  const answer = { reply: 'Rest.', workouts: [] };
  assert.deepEqual(await call('POST /v1/coach', { body: question, token, fetcher: reply(answer) }), { status: 200, body: answer });
  assert.equal((await call('POST /v1/coach', { body: question, token, now: NOW + 2e10, fetcher: never })).status, 403);
});

test('the central key goes to OpenAI and nowhere else', async () => {
  const { call, signIn, premium } = setup();
  const token = await signIn();
  premium('a@example.com');
  let sent;
  const answer = await call('POST /v1/coach', { body: question, token, fetcher: async (url, options) => {
    sent = { url, options, body: JSON.parse(options.body) };
    return new Response('{"error":{"message":"sk-central is wrong","code":"invalid_api_key"}}', { status: 401 });
  } });
  assert.equal(sent.url, 'https://api.openai.com/v1/responses');
  assert.equal(sent.options.headers.Authorization, 'Bearer sk-central');
  assert.equal(sent.body.store, false);
  assert.ok(!JSON.stringify(sent.body).includes('a@example.com'));
  assert.deepEqual(answer, { status: 502, body: { error: 'coach' } });
});

test('the coach is given the checked evidence and can only cite from it', async () => {
  const { call, signIn, premium } = setup();
  const token = await signIn();
  premium('a@example.com');
  let sent;
  const answer = { reply: 'Do 10 sets a week.', sources: ['acsm2026', 'pelland2025', 'acsm2026', 'broscience'], workouts: [] };
  const got = await call('POST /v1/coach', { body: question, token, fetcher: (url, options) => {
    sent = JSON.parse(options.body);
    return reply(answer)(url, options);
  } });
  for (const [id, { topic, says }] of Object.entries(EVIDENCE)) assert.ok(sent.instructions.includes(`${id}, ${topic}: ${says}`), id);
  assert.deepEqual(sent.text.format.schema.properties.sources.items.enum, Object.keys(EVIDENCE));
  assert.deepEqual(got.body, { reply: 'Do 10 sets a week.\n\nSources: ACSM 2026, Pelland 2025', workouts: [] });
});

test('every piece of evidence can be looked up', () => {
  for (const [id, { name, topic, link, says }] of Object.entries(EVIDENCE)) {
    assert.match(name, /^[A-Z].* 20\d\d$/, id);
    assert.match(link, /^https:\/\//, id);
    assert.ok(topic && says.length > 40, id);
  }
});

test('an answer costs what it used, a failed one nothing, an unknown one the most', async () => {
  const { call, signIn, premium, spent } = setup();
  const token = await signIn();
  premium('a@example.com');
  const ask = fetcher => call('POST /v1/coach', { body: question, token, fetcher });
  await ask(reply({ reply: 'Yes.', workouts: [] }, { input_tokens: 2000, input_tokens_details: { cached_tokens: 1000 }, output_tokens: 100 }));
  assert.equal(spent(1), 160);
  assert.equal(spent(0), 160);
  await ask(async () => new Response('{}', { status: 500 }));
  assert.equal(spent(1), 160);
  await ask(async () => { throw new Error('timeout'); });
  assert.ok(spent(1) > 3000);
});

test('questions sent at once cannot pass the monthly limit', async () => {
  const budget = Math.floor(most(read(question)) * 2.5);
  const { call, signIn, premium, spent } = setup({ MICROS_EACH: String(budget) });
  const token = await signIn();
  premium('a@example.com');
  let asked = 0;
  const all = await Promise.all(Array.from({ length: 10 }, () => call('POST /v1/coach', { body: question, token, fetcher: async () => { asked++; throw new Error(); } })));
  assert.equal(asked, 2);
  assert.equal(all.filter(each => each.status === 429).length, 8);
  assert.ok(spent(1) <= budget);
  assert.equal((await call('POST /v1/coach', { body: question, token, now: Date.UTC(2027, 0, 1), fetcher: reply({ reply: 'New month.', workouts: [] }) })).status, 200);
});

test('the limit for everyone holds and leaves the own one alone', async () => {
  const { call, signIn, premium, spent } = setup({ MICROS_ALL: '100' });
  const token = await signIn();
  premium('a@example.com');
  assert.deepEqual(await call('POST /v1/coach', { body: question, token, fetcher: () => assert.fail() }), { status: 503, body: { error: 'full' } });
  assert.equal(spent(1), 0);
});

test('a question of another shape or size is refused before it costs anything', async () => {
  const { call, signIn, premium, spent } = setup();
  const token = await signIn();
  premium('a@example.com');
  for (const body of [{}, { log: 'x' }, { log: 'x'.repeat(40_001), turns: question.turns }, { log: '', turns: [] },
    { log: '', turns: [{ mine: false, text: 'x' }] }, { log: '', turns: [{ role: 'system', text: 'x' }] },
    { log: '', turns: Array(13).fill({ mine: true, text: 'x' }) }])
    assert.equal((await call('POST /v1/coach', { body, token, fetcher: () => assert.fail() })).status, 400);
  assert.equal(spent(1), 0);
});

test('signing out ends one session, deleting the account removes all of it', async () => {
  const { env, call, signIn, premium } = setup();
  const one = await signIn(), two = await signIn();
  await call('DELETE /v1/session', { token: one });
  assert.equal((await call('GET /v1/me', { token: one })).status, 401);
  premium('a@example.com');
  await call('POST /v1/coach', { body: question, token: two, fetcher: reply({ reply: 'x', workouts: [] }) });
  assert.equal((await call('DELETE /v1/account', { token: two })).status, 204);
  assert.equal((await call('GET /v1/me', { token: two })).status, 401);
  for (const table of ['account', 'session', 'code']) assert.equal(env.DB.raw.prepare(`SELECT COUNT(*) n FROM ${table}`).get().n, 0, table);
  const again = await signIn();
  assert.equal((await call('GET /v1/me', { token: again })).body.premium, false);
});

test('tidying drops only what is over', async () => {
  const { env, call, signIn } = setup();
  const token = await signIn();
  await call('POST /v1/code', { body: { email: 'b@example.com' } });
  await tidy(env, NOW + 2 * 24 * 60 * MINUTE);
  assert.equal(env.DB.raw.prepare('SELECT COUNT(*) n FROM code').get().n, 0);
  assert.equal(env.DB.raw.prepare('SELECT COUNT(*) n FROM tally').get().n, 0);
  assert.equal((await call('GET /v1/me', { token })).status, 200);
});

test('a sign-in lasts a year from its last use, written down once a day', async () => {
  const { env, call, signIn } = setup();
  const token = await signIn();
  const until = () => env.DB.raw.prepare('SELECT until FROM session').get().until;
  const use = async now => (await call('GET /v1/me', { token, now })).status;
  assert.equal(await use(NOW + DAY - 1), 200);
  assert.equal(until(), NOW + 365 * DAY);
  assert.equal(await use(NOW + 300 * DAY), 200);
  assert.equal(until(), NOW + 665 * DAY);
  assert.equal(await use(NOW + 600 * DAY), 200);
  assert.equal(await use(NOW + 965 * DAY), 401);
});

test('signing in and everything else are counted apart', async () => {
  const { call } = setup({ LIMIT: { limit: async () => ({ success: false }) } });
  assert.equal((await call('POST /v1/code', { body: { email: 'a@example.com' } })).status, 429);
  assert.equal((await call('GET /v1/me')).status, 401);
  const busy = setup({ LIMIT_MEMBERS: { limit: async () => ({ success: false }) } });
  const token = await busy.signIn();
  assert.equal((await busy.call('GET /v1/me', { token })).status, 429);
});

test('an account has its own limit, whatever address it asks from', async () => {
  const keys = [];
  const { call, signIn } = setup({ LIMIT_ACCOUNT: { limit: async ({ key }) => ({ success: keys.push(key) <= 2 }) } });
  const token = await signIn();
  assert.equal((await call('GET /v1/me')).status, 401);
  for (const route of ['GET /v1/me', 'GET /v1/feed']) assert.equal((await call(route, { token })).status, 200);
  for (const route of ['GET /v1/me', 'POST /v1/coach', 'DELETE /v1/account'])
    assert.deepEqual(await call(route, { token }), { status: 429, body: { error: 'wait' } });
  assert.deepEqual(keys, Array(5).fill('1'));
});

test('a body without a length is read no further than it may be long', async () => {
  const { env } = setup();
  let sent = 0;
  const long = new ReadableStream({ pull(to) { sent += 10_000; to.enqueue(new Uint8Array(10_000).fill(32)); if (sent === 2_000_000) to.close(); } });
  const post = body => handle(new Request('https://x/v1/code', { method: 'POST', body, duplex: 'half' }), env, NOW);
  assert.equal((await post(long)).status, 400);
  assert.ok(sent < 400_000);
  const [one, two] = [new TextEncoder().encode('{"email":"a@exam'), new TextEncoder().encode('ple.com"}')];
  assert.equal((await post(new ReadableStream({ start(to) { to.enqueue(one); to.enqueue(two); to.close(); } }))).status, 204);
});
