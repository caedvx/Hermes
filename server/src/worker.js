// SPDX-License-Identifier: AGPL-3.0-or-later
import * as coach from './coach.js';
import { DAY, HOUR, MINUTE, allow, no, readBody, say } from './common.js';
import * as friends from './friends.js';
import * as reports from './reports.js';
import * as sessions from './sessions.js';
import * as together from './together.js';

const CODE_LIFE = 10 * MINUTE;
const TRIES = 5;
const SESSION_LIFE = 365 * DAY;
const CODES_AN_HOUR = 3, CODES_A_DAY = 10, MAILS_A_DAY = 200;
const BYTES = 100_000, SHARED_BYTES = 60_000;

const month = now => new Date(now).toISOString().slice(0, 7);
const hex = bytes => [...new Uint8Array(bytes)].map(b => b.toString(16).padStart(2, '0')).join('');
export const digest = async text => hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text)));

/** Six digits are quickly tried through, so a leaked table must not be enough to find them. */
async function seal(secret, email, code) {
  const key = await crypto.subtle.importKey('raw', new TextEncoder().encode(secret), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  return hex(await crypto.subtle.sign('HMAC', key, new TextEncoder().encode(`${email} ${code}`)));
}

function sixDigits() {
  // Values past the last whole million would make some codes likelier.
  const limit = 2 ** 32 - (2 ** 32 % 1_000_000);
  for (;;) {
    const [value] = crypto.getRandomValues(new Uint32Array(1));
    if (value < limit) return String(value % 1_000_000).padStart(6, '0');
  }
}

export function readEmail(value) {
  if (typeof value !== 'string') return null;
  const email = value.trim().toLowerCase();
  return email.length <= 254 && /^[a-z0-9.!#$%&*+/=?^_{|}~-]{1,64}@[a-z0-9-]+(\.[a-z0-9-]+)+$/.test(email) ? email : null;
}

async function sendCode(body, env, now) {
  const email = readEmail(body?.email);
  if (!email) return no(400, 'email');
  if (await env.DB.prepare('SELECT 1 FROM barred WHERE hash = ?').bind(await digest(email)).first()) return no(403, 'barred');
  if (!(await allow(env.DB, `hour ${email}`, HOUR, CODES_AN_HOUR, now)) ||
      !(await allow(env.DB, `day ${email}`, DAY, CODES_A_DAY, now)) ||
      !(await allow(env.DB, 'mails', DAY, MAILS_A_DAY, now))) return no(429, 'wait');
  const code = sixDigits();
  await env.DB.prepare('INSERT OR REPLACE INTO code(email, hash, until, tries) VALUES(?, ?, ?, 0)')
    .bind(email, await seal(env.CODE_SECRET, email, code), now + CODE_LIFE).run();
  try {
    await env.EMAIL.send({
      from: { email: env.SENDER, name: 'Hermes' },
      to: email,
      subject: `${code} is your Hermes code`,
      text: `${code} is your code to sign in to Hermes. It works for 10 minutes.\n\nIf you did not ask for it, ignore this mail. Nobody can sign in without the code.\n`,
    });
  } catch (error) {
    console.error('mail', error?.code);
    return no(503, error?.code === 'E_RECIPIENT_PLAN_RESTRICTED' ? 'closed' : 'mail');
  }
  return say(204);
}

async function signIn(body, env, now) {
  const email = readEmail(body?.email);
  const code = typeof body?.code === 'string' ? body.code.replace(/\s/g, '') : '';
  if (!email || !/^\d{6}$/.test(code)) return no(400, 'code');
  // The try is counted before the code is looked at, so guesses sent at once count too.
  const waiting = await env.DB.prepare('UPDATE code SET tries = tries + 1 WHERE email = ? AND until > ? AND tries < ? RETURNING hash')
    .bind(email, now, TRIES).first();
  if (!waiting || waiting.hash !== await seal(env.CODE_SECRET, email, code)) return no(401, 'code');
  const used = await env.DB.prepare('DELETE FROM code WHERE email = ? AND hash = ? RETURNING email').bind(email, waiting.hash).first();
  if (!used) return no(401, 'code');
  const account = await env.DB.prepare(
    'INSERT INTO account(email, created) VALUES(?, ?) ON CONFLICT(email) DO UPDATE SET email = email RETURNING id, email, premium_until')
    .bind(email, now).first();
  const token = btoa(String.fromCharCode(...crypto.getRandomValues(new Uint8Array(32)))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=/g, '');
  await env.DB.prepare('INSERT INTO session(hash, account, until) VALUES(?, ?, ?)')
    .bind(await digest(token), account.id, now + SESSION_LIFE).run();
  return say(200, { token, email, premium: account.premium_until > now });
}

async function whoIs(request, env, now) {
  const token = request.headers.get('Authorization')?.match(/^Bearer ([\w-]{43})$/)?.[1];
  if (!token) return null;
  const hash = await digest(token);
  const row = await env.DB.prepare(
    `SELECT account.id, account.email, account.premium_until, account.name, account.code, session.until
     FROM session JOIN account ON account.id = session.account WHERE hash = ? AND until > ?`)
    .bind(hash, now).first();
  if (!row) return null;
  if (row.until <= now + SESSION_LIFE - DAY)
    await env.DB.prepare('UPDATE session SET until = ? WHERE hash = ?').bind(now + SESSION_LIFE, hash).run();
  return { id: row.id, email: row.email, premium: row.premium_until > now, name: row.name, code: row.code, session: hash };
}

/** Who asks, or the answer to give instead. */
async function enter(request, env, now) {
  const who = await whoIs(request, env, now);
  if (!who) return { refusal: no(401, 'session') };
  const { success } = await env.LIMIT_ACCOUNT.limit({ key: String(who.id) });
  return success ? { who } : { refusal: no(429, 'wait') };
}

/** Adds to what an account has spent this month; false, and nothing added, when that would pass the limit. */
async function spend(db, account, micros, limit, now) {
  const row = await db.prepare(
    `INSERT INTO spending(account, month, micros) SELECT ?1, ?2, ?3 WHERE ?3 <= ?4
     ON CONFLICT(account, month) DO UPDATE SET micros = micros + ?3 WHERE micros + ?3 <= ?4 RETURNING micros`)
    .bind(account, month(now), micros, limit).first();
  return row !== null;
}

const giveBack = (db, account, micros, now) =>
  db.prepare('UPDATE spending SET micros = MAX(0, micros - ?) WHERE account = ? AND month = ?').bind(micros, account, month(now));

async function askCoach(body, who, env, now, fetcher) {
  if (!who.premium) return no(403, 'premium');
  const question = coach.read(body);
  if (!question) return no(400, 'question');
  if (!env.OPENAI_KEY) return no(503, 'coach');
  // The most it can cost is set aside first, so many questions at once cannot run past a limit.
  const held = coach.most(question);
  if (!(await spend(env.DB, who.id, held, Number(env.MICROS_EACH), now))) return no(429, 'month');
  if (!(await spend(env.DB, 0, held, Number(env.MICROS_ALL), now))) {
    await giveBack(env.DB, who.id, held, now).run();
    return no(503, 'full');
  }
  const { answer, micros } = await coach.ask(question, env.OPENAI_KEY, fetcher);
  // What nobody knows the price of stays counted in full.
  const rest = held - (micros ?? held);
  if (rest > 0) await env.DB.batch([giveBack(env.DB, who.id, rest, now), giveBack(env.DB, 0, rest, now)]);
  return answer ? say(200, answer) : no(502, 'coach');
}

const members = [...friends.routes, ...sessions.routes, ...together.routes, ...reports.routes].map(([route, answer, read]) =>
  ({ path: new RegExp(`^${route.replace(/:\w+/g, '([^/]+)')}$`), answer, read }));

async function askMembers(route, request, url, env, now) {
  const found = members.find(each => each.path.test(route));
  if (!found) return no(404, 'route');
  const { who, refusal } = await enter(request, env, now);
  if (refusal) return refusal;
  const body = found.read?.(await readBody(request, SHARED_BYTES));
  if (found.read && body === undefined) return no(400, 'body');
  return found.answer({ db: env.DB, env, who, body, now, url }, ...route.match(found.path).slice(1));
}

export async function handle(request, env, now = Date.now(), fetcher = fetch) {
  const url = new URL(request.url);
  const route = `${request.method} ${url.pathname}`;
  if (route === 'GET /') return say(200, { hermes: 'server' });
  const signingIn = route === 'POST /v1/code' || route === 'POST /v1/session';
  const { success } = await (signingIn ? env.LIMIT : env.LIMIT_MEMBERS).limit({ key: request.headers.get('CF-Connecting-IP') ?? 'none' });
  if (!success) return no(429, 'wait');
  if (route === 'POST /v1/code') return sendCode(await readBody(request, BYTES), env, now);
  if (route === 'POST /v1/session') return signIn(await readBody(request, BYTES), env, now);

  const known = ['DELETE /v1/session', 'DELETE /v1/account', 'POST /v1/coach'];
  if (!known.includes(route)) return askMembers(route, request, url, env, now);
  const { who, refusal } = await enter(request, env, now);
  if (refusal) return refusal;
  if (route === 'POST /v1/coach') return askCoach(await readBody(request, BYTES), who, env, now, fetcher);
  if (route === 'DELETE /v1/session') {
    await env.DB.prepare('DELETE FROM session WHERE hash = ?').bind(who.session).run();
  } else {
    await env.DB.batch([
      env.DB.prepare('DELETE FROM session WHERE account = ?').bind(who.id),
      env.DB.prepare('DELETE FROM spending WHERE account = ?').bind(who.id),
      env.DB.prepare('DELETE FROM code WHERE email = ?').bind(who.email),
      env.DB.prepare('DELETE FROM tally WHERE what IN (?, ?, ?)').bind(`join ${who.id}`, `talk ${who.id}`, `report ${who.id}`),
      // Everything shared, written, made and joined refers to the account and goes with it.
      env.DB.prepare('DELETE FROM account WHERE id = ?').bind(who.id),
    ]);
  }
  return say(204);
}

/** Old codes, sign-ins and counts, spending from before last month, and what is over. */
export async function tidy(env, now = Date.now()) {
  await env.DB.batch([
    env.DB.prepare('DELETE FROM code WHERE until <= ?').bind(now),
    env.DB.prepare('DELETE FROM session WHERE until <= ?').bind(now),
    env.DB.prepare('DELETE FROM tally WHERE until <= ?').bind(now),
    env.DB.prepare('DELETE FROM spending WHERE month < ?').bind(month(now - 35 * DAY)),
    reports.old(env.DB, now),
    ...together.over(env.DB, now),
  ]);
}

export default {
  async fetch(request, env) {
    try {
      return await handle(request, env);
    } catch (error) {
      console.error('failed', error?.message);
      return no(500, 'server');
    }
  },
  scheduled: (_event, env) => tidy(env),
};
