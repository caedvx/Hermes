// SPDX-License-Identifier: AGPL-3.0-or-later
import { HOUR, allow, fields, gone, no, number, say, text } from './common.js';

const FRIENDS = 100, TRIES_AN_HOUR = 20;
// Without 0 O, 1 I L, 2 Z, 5 S and 8 B.
const LETTERS = 'ACDEFGHJKMNPQRTUVWXY34679';

function eight() {
  // Bytes past the last whole round would make some letters likelier.
  const limit = 256 - (256 % LETTERS.length);
  let code = '';
  while (code.length < 8)
    for (const byte of crypto.getRandomValues(new Uint8Array(16)))
      if (byte < limit && code.length < 8) code += LETTERS[byte % LETTERS.length];
  return code;
}

/** Someone else may have the same code, then nothing is written and another is tried. */
async function giveCode(db, account, value) {
  for (let i = 0; i < 5; i++) {
    const row = await db.prepare(`UPDATE OR IGNORE account SET code = ${value} WHERE id = ?2 RETURNING code`).bind(eight(), account).first();
    if (row) return row.code;
  }
  throw new Error('no code');
}

const me = async ({ db, who }) => say(200, {
  email: who.email, premium: who.premium, id: who.id, name: who.name, code: who.code ?? await giveCode(db, who.id, 'COALESCE(code, ?1)'),
});

async function rename({ db, who, body }) {
  await db.prepare('UPDATE account SET name = ? WHERE id = ?').bind(body.name, who.id).run();
  return say(204);
}

const renew = async ({ db, who }) => say(200, { code: await giveCode(db, who.id, '?1') });

async function friends({ db, who }) {
  const { results } = await db.prepare(
    `SELECT account.id, account.name FROM friend JOIN account ON account.id = friend.friend
     WHERE friend.account = ? ORDER BY account.name COLLATE NOCASE, account.id LIMIT ${FRIENDS}`).bind(who.id).all();
  return say(200, { friends: results });
}

async function befriend({ db, who, body, now }) {
  if (!who.name) return no(403, 'name');
  if (!(await allow(db, `join ${who.id}`, HOUR, TRIES_AN_HOUR, now))) return no(429, 'wait');
  const friend = await db.prepare('SELECT id, name FROM account WHERE code = ?')
    .bind(body.code.toUpperCase().replace(/[\s-]/g, '')).first();
  if (!friend) return no(404, 'code');
  if (friend.id === who.id) return no(409, 'self');
  const [, found] = await db.batch([
    db.prepare(
      `INSERT OR IGNORE INTO friend(account, friend) SELECT column1, column2 FROM (VALUES (?1, ?2), (?2, ?1))
       WHERE (SELECT COUNT(*) FROM friend WHERE account = ?1) < ${FRIENDS} AND (SELECT COUNT(*) FROM friend WHERE account = ?2) < ${FRIENDS}`)
      .bind(who.id, friend.id),
    db.prepare('SELECT 1 FROM friend WHERE account = ? AND friend = ?').bind(who.id, friend.id),
  ]);
  return found.results.length ? say(200, { friend }) : no(409, 'full');
}

async function part({ db, who }, id) {
  const row = await db.prepare(
    'DELETE FROM friend WHERE (account = ?1 AND friend = ?2) OR (account = ?2 AND friend = ?1) RETURNING account')
    .bind(who.id, number(id)).first();
  return row ? say(204) : gone();
}

const name = value => (typeof value === 'string' && value.trim().includes('\n') ? undefined : text(1, 30)(value));

export const routes = [
  ['GET /v1/me', me],
  ['PUT /v1/me', rename, fields({ name })],
  ['POST /v1/me/code', renew],
  ['GET /v1/friends', friends],
  ['POST /v1/friends', befriend, fields({ code: text(1, 40) })],
  ['DELETE /v1/friends/:id', part],
];
