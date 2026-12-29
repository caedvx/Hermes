// SPDX-License-Identifier: AGPL-3.0-or-later
import { DAY, HOUR, amount, circle, fields, flag, gone, list, near, no, number, oneOf, say, sport, text, whole } from './common.js';

const WEEK = 7 * DAY, BEFORE = 28 * DAY, STILL_SHOWN = 6 * HOUR;
const PLANS_EACH = 100, PLANS_SHOWN = 10, CHALLENGES_LIVE = 10, CHALLENGES_SHOWN = 5;
// With those of the last week, so that short ones cannot pile up.
const CHALLENGES_EACH = 40;

/**
 * Percent of the own usual: 100 * active / (usual * days / 28), at most 300. `usual` is the active time of the 28 days
 * before the period, at least 60 minutes for each of the four weeks; `days` is the length of the whole period.
 */
export const self = (active, before, days) =>
  Math.min(300, 100 * active / (Math.max(before, 4 * HOUR) * days / 28));

const MEASURES = {
  time: row => row.active,
  distance: row => row.meters,
  lifted: row => row.grams,
  sessions: row => row.sessions,
  self: (row, days) => self(row.active, row.before, days),
};

/** SQL: the ids of all of the asker's own that are `shown`, and of the first few of each friend. */
const listed = (table, shown, order, most) => `(
  SELECT id FROM ${table} WHERE account = ?1 AND ${shown} UNION ALL
  SELECT ${table}.id FROM friend CROSS JOIN ${table} ON ${table}.id IN
    (SELECT id FROM ${table} WHERE account = friend.friend AND ${shown} ORDER BY ${order} LIMIT ${most}) WHERE friend.account = ?1)`;

const ranked = (rows, measure, days) => rows
  .map(row => ({ who: { id: row.id, name: row.name }, value: MEASURES[measure](row, days) }))
  .sort((a, b) => b.value - a.value || (a.who.name < b.who.name ? -1 : a.who.name > b.who.name ? 1 : a.who.id - b.who.id));

async function boards({ db, who, now }) {
  const { results } = await db.prepare(
    `SELECT who.id, who.name,
       COALESCE(SUM(s.active) FILTER (WHERE s.start >= ?2), 0) AS active, COALESCE(SUM(s.meters) FILTER (WHERE s.start >= ?2), 0) AS meters,
       COALESCE(SUM(s.grams) FILTER (WHERE s.start >= ?2), 0) AS grams, COUNT(*) FILTER (WHERE s.start >= ?2) AS sessions,
       COALESCE(SUM(s.active) FILTER (WHERE s.start < ?2), 0) AS before
     FROM account who JOIN shared s ON s.account = who.id AND s.start >= ?3 AND s.start <= ?4
     WHERE who.id IN ${circle('?1')} GROUP BY who.id`).bind(who.id, now - WEEK, now - WEEK - BEFORE, now).all();
  return say(200, { boards: Object.fromEntries(Object.keys(MEASURES).map(measure =>
    [measure, ranked(results, measure, 7).filter(each => each.value > 0)])) });
}

/**
 * Adds up what each of `people` did, reading every session once however many challenges it counts in: the time is cut
 * where a challenge or the four weeks before one start or end, and each piece is summed. Gives, for a person, the sums
 * between two of those moments.
 */
async function sumsOf(db, people, moments, now) {
  const cuts = [...new Set(moments)].sort((a, b) => a - b);
  const pieces = cuts.slice(0, -1).map((from, i) => [from, Math.min(cuts[i + 1], now + 1)]).filter(([from]) => from <= now);
  const at = new Map(cuts.map((moment, i) => [moment, i]));
  const { results } = await db.prepare(
    `SELECT person.value AS id, piece.value ->> 0 AS start, SUM(s.active) AS active, SUM(s.meters) AS meters, SUM(s.grams) AS grams, COUNT(*) AS sessions
     FROM json_each(?1) AS person CROSS JOIN json_each(?2) AS piece
     CROSS JOIN shared s ON s.account = person.value AND s.start >= piece.value ->> 0 AND s.start < piece.value ->> 1
     GROUP BY person.value, piece.key`).bind(JSON.stringify(people), JSON.stringify(pieces)).all();
  const upTo = new Map();
  for (const [id, rows] of Map.groupBy(results, row => row.id)) {
    const found = new Map(rows.map(row => [at.get(row.start), row]));
    const running = [{ active: 0, meters: 0, grams: 0, sessions: 0 }];
    for (let i = 0; i < cuts.length - 1; i++) {
      const last = running[i], more = found.get(i);
      running.push(more ? { active: last.active + more.active, meters: last.meters + more.meters, grams: last.grams + more.grams,
        sessions: last.sessions + more.sessions } : last);
    }
    upTo.set(id, running);
  }
  return (id, from, to) => {
    const running = upTo.get(id);
    if (!running) return { active: 0, meters: 0, grams: 0, sessions: 0 };
    const one = running[at.get(from)], two = running[at.get(to)];
    // Taking sums from each other leaves crumbs far below a millimetre.
    return { active: two.active - one.active, meters: Math.round((two.meters - one.meters) * 1000) / 1000, grams: two.grams - one.grams,
      sessions: two.sessions - one.sessions };
  };
}

async function challenges({ db, who, now }) {
  const shown = listed('challenge', 'until > ?2', 'id DESC', CHALLENGES_SHOWN);
  const values = [who.id, now - WEEK];
  const [{ results: all }, { results: members }] = await db.batch([
    db.prepare(
      `SELECT * FROM challenge WHERE id IN ${shown} ORDER BY CASE WHEN until <= ?3 THEN 2 ELSE start > ?3 END,
         CASE WHEN until <= ?3 THEN -until WHEN start > ?3 THEN start ELSE until END, id`).bind(...values, now),
    db.prepare(
      `SELECT challenge.id AS challenge, who.id, who.name
       FROM challenge JOIN member ON member.challenge = challenge.id JOIN account who ON who.id = member.account
       WHERE challenge.id IN ${shown} AND who.id IN ${circle('?1')} AND ${near('challenge.account', 'who.id')}`).bind(...values),
  ]);
  const usual = each => each.start - BEFORE;
  const moments = all.flatMap(each => [each.start, each.until, ...(each.measure === 'self' ? [usual(each)] : [])]);
  const between = await sumsOf(db, [...new Set(members.map(each => each.id))], moments, now);
  const crowds = Map.groupBy(members, each => each.challenge);
  return say(200, { challenges: all.map(each => {
    const { id, account, title, measure, start, until } = each;
    const crowd = (crowds.get(id) ?? []).map(person => ({
      ...person, ...between(person.id, start, until), before: measure === 'self' ? between(person.id, usual(each), start).active : 0 }));
    return { id, title, measure, start, end: until, mine: account === who.id, joined: crowd.some(person => person.id === who.id),
      standings: ranked(crowd, measure, (until - start) / DAY) };
  }) });
}

/** Puts it in once, however often it is sent, with its maker in it. */
async function make(db, table, crowd, columns, values, joins, room, limits = []) {
  const same = columns.map((column, i) => `${column} IS ?${i + 1}`).join(' AND ');
  const [, , kept] = await db.batch([
    db.prepare(
      `INSERT INTO ${table}(${columns}) SELECT ${columns.map((_, i) => `?${i + 1}`)}
       WHERE NOT EXISTS (SELECT 1 FROM ${table} WHERE ${same}) AND ${room}`).bind(...values, ...limits),
    db.prepare(`INSERT OR IGNORE INTO ${crowd}(${table}, account) SELECT id, account FROM ${table} WHERE ${joins} AND ${same}`).bind(...values),
    db.prepare(`SELECT id FROM ${table} WHERE ${same}`).bind(...values),
  ]);
  return kept.results.length ? say(200, { id: kept.results[0].id }) : no(409, 'full');
}

async function challenge({ db, who, body, now }) {
  const { title, measure, start, end } = body;
  // A day is an hour shorter or longer when the clocks change.
  if (end <= now || end - start < DAY - HOUR || end - start > 92 * DAY + HOUR) return no(400, 'body');
  return make(db, 'challenge', 'member', ['account', 'title', 'measure', 'start', 'until'], [who.id, title, measure, start, end], 'TRUE',
    `(SELECT COUNT(*) FROM challenge WHERE account = ?1 AND until > ?6) < ${CHALLENGES_LIVE}
     AND (SELECT COUNT(*) FROM challenge WHERE account = ?1 AND until > ?7) < ${CHALLENGES_EACH}`, [now, now - WEEK]);
}

async function plans({ db, who, now }) {
  const shown = listed('plan', '(at IS NULL OR at >= ?2)', 'at IS NULL, at, id DESC', PLANS_SHOWN);
  const values = [who.id, now - STILL_SHOWN];
  const [all, crowd] = await db.batch([
    db.prepare(`SELECT plan.*, who.name FROM plan JOIN account who ON who.id = plan.account WHERE plan.id IN ${shown}
      ORDER BY plan.at IS NULL, plan.at, plan.id DESC`).bind(...values),
    db.prepare(
      `SELECT plan.id AS plan, who.id, who.name FROM plan JOIN going ON going.plan = plan.id JOIN account who ON who.id = going.account
       WHERE plan.id IN ${shown} AND who.id IN ${circle('?1')} AND ${near('plan.account', 'who.id')} ORDER BY who.name COLLATE NOCASE, who.id`).bind(...values),
  ]);
  const going = Map.groupBy(crowd.results, row => row.plan);
  return say(200, { plans: all.results.map(({ id, account, name, title, at, cardio, sport, meters, exercises }) => {
    const people = (going.get(id) ?? []).map(each => ({ id: each.id, name: each.name }));
    return { id, who: { id: account, name }, title, at, cardio: !!cardio, sport, meters, exercises: JSON.parse(exercises),
      going: people, me: people.some(each => each.id === who.id) };
  }) });
}

const plan = ({ db, who, body: { title, at, cardio, sport, meters, exercises } }) =>
  make(db, 'plan', 'going', ['account', 'title', 'at', 'cardio', 'sport', 'meters', 'exercises'],
    [who.id, title, at, Number(cardio), sport, meters, JSON.stringify(exercises)], 'at IS NOT NULL',
    `(SELECT COUNT(*) FROM plan WHERE account = ?1) < ${PLANS_EACH}`);

const maker = (db, table, who, id) => db.prepare(`SELECT account AS id FROM ${table} WHERE id = ?2 AND account IN ${circle('?1')}`)
  .bind(who.id, number(id)).first();

const join = (table, crowd) => async ({ db, who }, id) => {
  if (!(await maker(db, table, who, id))) return gone();
  await db.prepare(`INSERT OR IGNORE INTO ${crowd}(${table}, account) SELECT id, ? FROM ${table} WHERE id = ?`).bind(who.id, number(id)).run();
  return say(204);
};
const leave = (table, crowd) => async ({ db, who }, id) => {
  if (!(await maker(db, table, who, id))) return gone();
  await db.prepare(`DELETE FROM ${crowd} WHERE ${table} = ? AND account = ?`).bind(number(id), who.id).run();
  return say(204);
};
const drop = table => async ({ db, who }, id) => {
  const found = await maker(db, table, who, id);
  if (!found) return gone();
  if (found.id !== who.id) return no(403, 'yours');
  await db.prepare(`DELETE FROM ${table} WHERE id = ?`).bind(number(id)).run();
  return say(204);
};

const moment = whole(Number.MAX_SAFE_INTEGER);

export const routes = [
  ['GET /v1/boards', boards],
  ['GET /v1/challenges', challenges],
  ['POST /v1/challenges', challenge, fields({ title: text(1, 60), measure: oneOf(Object.keys(MEASURES)), start: moment, end: moment })],
  ['PUT /v1/challenges/:id/me', join('challenge', 'member')],
  ['DELETE /v1/challenges/:id/me', leave('challenge', 'member')],
  ['DELETE /v1/challenges/:id', drop('challenge')],
  ['GET /v1/plans', plans],
  ['POST /v1/plans', plan, fields({
    title: text(0, 60), at: value => (value === null ? null : moment(value)), cardio: flag, sport, meters: amount(1e9),
    exercises: list(40, fields({ name: text(1, 60), sets: whole(1000) })),
  })],
  ['PUT /v1/plans/:id/me', join('plan', 'going')],
  ['DELETE /v1/plans/:id/me', leave('plan', 'going')],
  ['DELETE /v1/plans/:id', drop('plan')],
];

/** What no list shows any more. */
export const over = (db, now) => [
  db.prepare('DELETE FROM challenge WHERE until <= ?').bind(now - WEEK),
  db.prepare('DELETE FROM plan WHERE at < ?').bind(now - STILL_SHOWN),
];
