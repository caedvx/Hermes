// SPDX-License-Identifier: AGPL-3.0-or-later
import { DAY, HOUR, MINUTE, allow, amount, circle, fields, flag, gone, list, near, no, number, say, sport, text, whole } from './common.js';

const PAGE = 20, KEPT = 1000, COMMENTS = 200, COMMENTS_EACH = 500, COMMENTS_AN_HOUR = 60;
const TWICE = 10 * MINUTE;
const isUid = uid => /^[\w-]{16,64}$/.test(uid);

function muscles(value) {
  if (value === null || typeof value !== 'object' || Array.isArray(value)) return undefined;
  const all = Object.entries(value);
  return all.every(([key, sets]) => /^(0|[1-9]\d?)$/.test(key) && amount(1000)(sets) !== undefined) ? Object.fromEntries(all) : undefined;
}

const line = fields({ exercise: text(0, 60), sets: text(0, 200) });
const session = fields({
  cardio: flag, sport, start: whole(Number.MAX_SAFE_INTEGER), active: whole(48 * HOUR),
  meters: amount(1e9), climb: amount(1e9), sets: whole(1e6), grams: whole(1e12),
  title: text(0, 60), note: text(0, 500), splits: list(200, whole(1e9)),
  route: value => (text(0, 20_000)(value) === undefined ? undefined : value),
  lines: list(60, line), muscles,
});

/** Whose session this is, or null when the asker may not see it. */
const owner = (db, who, uid) => db.prepare(`SELECT account AS id FROM shared WHERE uid = ?2 AND account IN ${circle('?1')}`)
  .bind(who.id, uid).first();

async function feed({ db, who, url }) {
  const asked = url.searchParams.get('before');
  if (asked !== null && !/^\d{1,15}$/.test(asked)) return no(400, 'before');
  const before = asked === null ? Number.MAX_SAFE_INTEGER : Number(asked);
  // The newest few of each friend are enough, however much they have shared. Reactions count when their writer is a
  // friend of the asker and still one of the owner.
  const reactions = table => `(SELECT COUNT(*) FROM ${circle('?1')} AS near CROSS JOIN ${table} c ON c.uid = s.uid AND c.account = near.id
    WHERE ${near('s.account', 'near.id')})`;
  const { results } = await db.prepare(
    `SELECT s.*, who.name, ${reactions('clap')} AS claps,
       EXISTS (SELECT 1 FROM clap c WHERE c.uid = s.uid AND c.account = ?1) AS clapped,
       ${reactions('comment')} AS comments
     FROM (SELECT shared.uid, shared.start FROM ${circle('?1')} AS near CROSS JOIN shared ON shared.uid IN
         (SELECT uid FROM shared WHERE account = near.id AND start < ?2 ORDER BY start DESC, uid DESC LIMIT ${PAGE + 1})
       ORDER BY shared.start DESC, shared.uid DESC LIMIT ${PAGE + 1}) AS page
     JOIN shared s ON s.uid = page.uid JOIN account who ON who.id = s.account
     ORDER BY s.start DESC, s.uid DESC`).bind(who.id, before).all();
  let page = results.slice(0, PAGE);
  // The next page starts before the last one here, so sessions of the same moment stay on one page.
  if (results.length > PAGE && results[PAGE].start === page.at(-1).start) {
    const whole = page.filter(each => each.start > results[PAGE].start);
    if (whole.length) page = whole;
  }
  const sessions = page.map(({ account, name, detail, cardio, clapped, ...rest }) =>
    ({ ...rest, ...JSON.parse(detail), who: { id: account, name }, cardio: !!cardio, clapped: !!clapped }));
  return say(200, { sessions, more: results.length > page.length });
}

async function own({ db, who }) {
  const { results } = await db.prepare('SELECT uid, start FROM shared WHERE account = ? ORDER BY start DESC, uid DESC').bind(who.id).all();
  return say(200, { sessions: results });
}

async function share({ db, who, body, now }, uid) {
  if (!isUid(uid) || body.start > now + DAY) return no(400, 'body');
  if (!who.name) return no(403, 'name');
  const { cardio, sport, start, active, meters, climb, sets, grams, ...detail } = body;
  const [, mine] = await db.batch([
    db.prepare('INSERT OR IGNORE INTO owned(uid, account) VALUES(?, ?)').bind(uid, who.id),
    db.prepare(
      `INSERT INTO shared(uid, account, cardio, sport, start, active, meters, climb, sets, grams, detail)
       SELECT ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11 WHERE EXISTS (SELECT 1 FROM owned WHERE uid = ?1 AND account = ?2)
       ON CONFLICT(uid) DO UPDATE SET cardio = excluded.cardio, sport = excluded.sport, start = excluded.start, active = excluded.active,
         meters = excluded.meters, climb = excluded.climb, sets = excluded.sets, grams = excluded.grams, detail = excluded.detail
       WHERE account = excluded.account RETURNING uid`)
      .bind(uid, who.id, Number(cardio), sport, start, active, meters, climb, sets, grams, JSON.stringify(detail)),
    db.prepare(`DELETE FROM shared WHERE uid IN (SELECT uid FROM shared WHERE account = ? ORDER BY start DESC, uid DESC LIMIT -1 OFFSET ${KEPT})`)
      .bind(who.id),
  ]);
  return mine.results.length ? say(204) : no(409, 'taken');
}

async function unshare({ db, who }, uid) {
  const found = await owner(db, who, uid);
  if (found && found.id !== who.id) return no(403, 'yours');
  await db.prepare('DELETE FROM shared WHERE uid = ? AND account = ?').bind(uid, who.id).run();
  return say(204);
}

async function clap({ db, who }, uid) {
  if (!(await owner(db, who, uid))) return gone();
  await db.prepare('INSERT OR IGNORE INTO clap(uid, account) SELECT uid, ? FROM shared WHERE uid = ?').bind(who.id, uid).run();
  return say(204);
}

async function unclap({ db, who }, uid) {
  if (!(await owner(db, who, uid))) return gone();
  await db.prepare('DELETE FROM clap WHERE uid = ? AND account = ?').bind(uid, who.id).run();
  return say(204);
}

async function comments({ db, who }, uid) {
  const found = await owner(db, who, uid);
  if (!found) return gone();
  const { results } = await db.prepare(
    `SELECT comment.id, account AS person, name, text, at FROM comment JOIN account ON account.id = comment.account
     WHERE uid = ?2 AND comment.account IN ${circle('?1')} AND comment.account IN ${circle('?3')}
     ORDER BY comment.id DESC LIMIT ${COMMENTS}`).bind(who.id, uid, found.id).all();
  return say(200, { comments: results.reverse().map(({ id, person, name, text, at }) => ({ id, who: { id: person, name }, text, at })) });
}

async function comment({ db, who, body, now }, uid) {
  if (!(await owner(db, who, uid))) return gone();
  if (!(await allow(db, `talk ${who.id}`, HOUR, COMMENTS_AN_HOUR, now))) return no(429, 'wait');
  // A phone that lost the answer sends it again.
  const same = 'uid = ?1 AND account = ?2 AND text = ?3 AND at > ?4';
  const values = [uid, who.id, body.text, now - TWICE];
  const [, kept] = await db.batch([
    db.prepare(`INSERT INTO comment(uid, account, text, at) SELECT uid, ?2, ?3, ?5 FROM shared
      WHERE uid = ?1 AND NOT EXISTS (SELECT 1 FROM comment WHERE ${same})
        AND (SELECT COUNT(*) FROM comment WHERE uid = ?1) < ${COMMENTS_EACH}`).bind(...values, now),
    db.prepare(`SELECT id, at FROM comment WHERE ${same} ORDER BY id DESC LIMIT 1`).bind(...values),
  ]);
  return kept.results.length ? say(200, kept.results[0]) : no(409, 'full');
}

async function uncomment({ db, who }, id) {
  const found = await db.prepare(
    `SELECT comment.account AS writer, shared.account AS owner,
       shared.account IN ${circle('?1')} AND comment.account IN ${circle('?1')} AND ${near('shared.account', 'comment.account')} AS seen
     FROM comment JOIN shared ON shared.uid = comment.uid WHERE comment.id = ?2`).bind(who.id, number(id)).first();
  const own = found && (found.writer === who.id || found.owner === who.id);
  if (!own) return found?.seen ? no(403, 'yours') : gone();
  await db.prepare('DELETE FROM comment WHERE id = ?').bind(number(id)).run();
  return say(204);
}

export const routes = [
  ['GET /v1/feed', feed],
  ['GET /v1/sessions', own],
  ['PUT /v1/sessions/:uid', share, session],
  ['DELETE /v1/sessions/:uid', unshare],
  ['PUT /v1/sessions/:uid/clap', clap],
  ['DELETE /v1/sessions/:uid/clap', unclap],
  ['GET /v1/sessions/:uid/comments', comments],
  ['POST /v1/sessions/:uid/comments', comment, fields({ text: text(1, 500) })],
  ['DELETE /v1/comments/:id', uncomment],
];
