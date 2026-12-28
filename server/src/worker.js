// SPDX-License-Identifier: AGPL-3.0-or-later
import * as coach from './coach.js';

const MINUTE = 60_000, HOUR = 60 * MINUTE, DAY = 24 * HOUR;
const CODE_LIFE = 10 * MINUTE;
const TRIES = 5;
const SESSION_LIFE = 365 * DAY;
const CODES_AN_HOUR = 3, CODES_A_DAY = 10, MAILS_A_DAY = 200;
const BYTES = 100_000;

const say = (status, body) => new Response(body === undefined ? null : JSON.stringify(body), {
  status,
  headers: { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' },
});
const no = (status, error) => say(status, { error });
const month = now => new Date(now).toISOString().slice(0, 7);
const hex = bytes => [...new Uint8Array(bytes)].map(b => b.toString(16).padStart(2, '0')).join('');
const digest = async text => hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text)));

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

/** Counts one more, unless `most` of them were done in this window already. */
async function allow(db, what, span, most, now) {
  const slot = Math.floor(now / span);
  const row = await db.prepare(
    `INSERT INTO tally(what, slot, until, count) VALUES(?1, ?2, ?3, 1)
     ON CONFLICT(what, slot) DO UPDATE SET count = count + 1 WHERE count < ?4 RETURNING count`)
    .bind(what, slot, (slot + 1) * span, most).first();
  return row !== null;
}

async function sendCode(body, env, now) {
  const email = readEmail(body?.email);
  if (!email) return no(400, 'email');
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
    'SELECT account.id, account.email, account.premium_until FROM session JOIN account ON account.id = session.account WHERE hash = ? AND until > ?')
    .bind(hash, now).first();
  return row && { id: row.id, email: row.email, premium: row.premium_until > now, session: hash };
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

async function readBody(request) {
  if (Number(request.headers.get('Content-Length')) > BYTES) return null;
  const text = await request.text();
  if (text.length > BYTES) return null;
  try { return JSON.parse(text); } catch { return null; }
}

export async function handle(request, env, now = Date.now(), fetcher = fetch) {
  const route = `${request.method} ${new URL(request.url).pathname}`;
  if (route === 'GET /') return say(200, { hermes: 'server' });
  const { success } = await env.LIMIT.limit({ key: request.headers.get('CF-Connecting-IP') ?? 'none' });
  if (!success) return no(429, 'wait');
  if (route === 'POST /v1/code') return sendCode(await readBody(request), env, now);
  if (route === 'POST /v1/session') return signIn(await readBody(request), env, now);

  const known = ['GET /v1/me', 'DELETE /v1/session', 'DELETE /v1/account', 'POST /v1/coach'];
  if (!known.includes(route)) return no(404, 'route');
  const who = await whoIs(request, env, now);
  if (!who) return no(401, 'session');
  if (route === 'GET /v1/me') return say(200, { email: who.email, premium: who.premium });
  if (route === 'POST /v1/coach') return askCoach(await readBody(request), who, env, now, fetcher);
  if (route === 'DELETE /v1/session') {
    await env.DB.prepare('DELETE FROM session WHERE hash = ?').bind(who.session).run();
  } else {
    await env.DB.batch([
      env.DB.prepare('DELETE FROM session WHERE account = ?').bind(who.id),
      env.DB.prepare('DELETE FROM spending WHERE account = ?').bind(who.id),
      env.DB.prepare('DELETE FROM code WHERE email = ?').bind(who.email),
      env.DB.prepare('DELETE FROM account WHERE id = ?').bind(who.id),
    ]);
  }
  return say(204);
}

/** Old codes, sessions and counts, and spending from before last month. */
export async function tidy(env, now = Date.now()) {
  await env.DB.batch([
    env.DB.prepare('DELETE FROM code WHERE until <= ?').bind(now),
    env.DB.prepare('DELETE FROM session WHERE until <= ?').bind(now),
    env.DB.prepare('DELETE FROM tally WHERE until <= ?').bind(now),
    env.DB.prepare('DELETE FROM spending WHERE month < ?').bind(month(now - 35 * DAY)),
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
