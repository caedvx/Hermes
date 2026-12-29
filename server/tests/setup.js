// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { DatabaseSync } from 'node:sqlite';
import { handle } from '../src/worker.js';

const folder = new URL('../migrations/', import.meta.url);
export const migrations = readdirSync(folder).sort().map(name => readFileSync(new URL(name, folder), 'utf8'));

/** The part of D1 the server uses, on a real SQLite. */
function database() {
  const db = new DatabaseSync(':memory:');
  for (const each of migrations) db.exec(each);
  const asked = new Set();
  const prepare = (sql, values = []) => {
    asked.add(sql);
    const run = async () => ({ results: db.prepare(sql).all(...values).map(row => ({ ...row })) });
    return { bind: (...next) => prepare(sql, next), first: async () => (await run()).results[0] ?? null, run, all: run };
  };
  // One at a time and all or nothing, as D1 does it.
  let last = Promise.resolve();
  const batch = all => {
    const mine = last.then(async () => {
      db.exec('SAVEPOINT batch');
      try {
        const results = [];
        for (const each of all) results.push(await each.run());
        db.exec('RELEASE batch');
        return results;
      } catch (error) {
        db.exec('ROLLBACK TO batch; RELEASE batch');
        throw error;
      }
    });
    last = mine.catch(() => {});
    return mine;
  };
  return { prepare, batch, raw: db, asked };
}

export const NOW = Date.UTC(2026, 11, 28, 18);
export const MINUTE = 60_000, HOUR = 60 * MINUTE, DAY = 24 * HOUR;

export function setup(extra = {}) {
  const mails = [];
  const env = {
    DB: database(), CODE_SECRET: 'pepper', SENDER: 'code@example.com', OPENAI_KEY: 'sk-central',
    MICROS_EACH: '500000', MICROS_ALL: '5000000',
    LIMIT: { limit: async () => ({ success: true }) },
    LIMIT_MEMBERS: { limit: async () => ({ success: true }) },
    LIMIT_ACCOUNT: { limit: async () => ({ success: true }) },
    EMAIL: { send: async mail => void mails.push(mail) },
    ...extra,
  };
  const call = async (route, { body, token, now = NOW, fetcher } = {}) => {
    const [method, path] = route.split(' ');
    const headers = token ? { Authorization: `Bearer ${token}` } : {};
    const sent = body === undefined || typeof body === 'string' ? body : JSON.stringify(body);
    const response = await handle(new Request(`https://x${path}`, { method, headers, body: sent }), env, now, fetcher);
    const text = await response.text();
    return { status: response.status, body: text ? JSON.parse(text) : null };
  };
  const code = () => mails.at(-1).subject.slice(0, 6);
  const signIn = async (email = 'a@example.com', now = NOW) => {
    assert.equal((await call('POST /v1/code', { body: { email }, now })).status, 204);
    return (await call('POST /v1/session', { body: { email, code: code() }, now })).body.token;
  };
  const premium = email => env.DB.raw.prepare('UPDATE account SET premium_until = ? WHERE email = ?').run(NOW + 1e10, email);
  const spent = account => env.DB.raw.prepare('SELECT micros FROM spending WHERE account = ?').get(account)?.micros ?? 0;

  /** Someone signed in: `ask` sends as them and gives [status, body]. */
  const member = async (name, now = NOW) => {
    const token = await signIn(`${name.toLowerCase()}@example.com`, now);
    const ask = async (route, body, at = now) => {
      const { status, body: got } = await call(route, { token, body, now: at });
      return [status, got];
    };
    assert.deepEqual(await ask('PUT /v1/me', { name }), [204, null]);
    const [, { id, code }] = await ask('GET /v1/me');
    return { ask, id, code, token, who: { id, name } };
  };
  /** Ann and Bo are friends, Bo and Cy too; Ann and Cy do not know each other. Dee knows nobody. */
  const four = async () => {
    const ann = await member('Ann'), bo = await member('Bo'), cy = await member('Cy'), dee = await member('Dee');
    await meet(ann, bo);
    await meet(bo, cy);
    return { ann, bo, cy, dee };
  };
  return { env, mails, call, code, signIn, premium, spent, member, four };
}

export const meet = async (one, two) => assert.equal((await one.ask('POST /v1/friends', { code: two.code }))[0], 200);

export const uid = n => `01900000-0000-7000-8000-${String(n).padStart(12, '0')}`;
export const session = (extra = {}) => ({
  cardio: true, sport: 'run', start: NOW - HOUR, active: 30 * MINUTE, meters: 5000, climb: 12.5, sets: 0, grams: 0,
  title: 'Evening run', note: '', splits: [360_000, 355_000], route: '_p~iF~ps|U_ulL', lines: [], muscles: { 14: 3.5 }, ...extra,
});
