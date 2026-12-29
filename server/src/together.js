// SPDX-License-Identifier: AGPL-3.0-or-later
import { DAY, HOUR, amount, circle, fields, flag, gone, list, near, no, number, oneOf, say, sport, text, whole } from './common.js';

const WEEK = 7 * DAY, BEFORE = 28 * DAY, STILL_SHOWN = 6 * HOUR;
const LISTED = 100, CHALLENGES_EACH = 50, PLANS_EACH = 100;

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

/** SQL: what everyone did from `start` on, and their active time before it. */
const sums = start => `
  COALESCE(SUM(s.active) FILTER (WHERE s.start >= ${start}), 0) AS active,
  COALESCE(SUM(s.meters) FILTER (WHERE s.start >= ${start}), 0) AS meters,
  COALESCE(SUM(s.grams) FILTER (WHERE s.start >= ${start}), 0) AS grams,
  COUNT(s.uid) FILTER (WHERE s.start >= ${start}) AS sessions,
  COALESCE(SUM(s.active) FILTER (WHERE s.start < ${start}), 0) AS before`;

const ranked = (rows, measure, days) => rows
  .map(row => ({ who: { id: row.id, name: row.name }, value: MEASURES[measure](row, days) }))
  .sort((a, b) => b.value - a.value || (a.who.name < b.who.name ? -1 : a.who.name > b.who.name ? 1 : a.who.id - b.who.id));

async function boards({ db, who, now }) {
  const { results } = await db.prepare(
    `SELECT who.id, who.name, ${sums('?2')} FROM account who JOIN shared s ON s.account = who.id AND s.start >= ?3 AND s.start <= ?4
     WHERE who.id IN ${circle('?1')} GROUP BY who.id`).bind(who.id, now - WEEK, now - WEEK - BEFORE, now).all();
  return say(200, { boards: Object.fromEntries(Object.keys(MEASURES).map(measure =>
    [measure, ranked(results, measure, 7).filter(each => each.value > 0)])) });
}

async function challenges({ db, who, now }) {
  const shown = `SELECT * FROM challenge WHERE account IN ${circle('?1')} AND until > ?2
    ORDER BY CASE WHEN until <= ?3 THEN 2 ELSE start > ?3 END, CASE WHEN until <= ?3 THEN -until WHEN start > ?3 THEN start ELSE until END, id
    LIMIT ${LISTED}`;
  const values = [who.id, now - WEEK, now];
  const [all, standings] = await db.batch([
    db.prepare(`SELECT shown.*, EXISTS (SELECT 1 FROM member WHERE challenge = shown.id AND account = ?1) AS joined FROM (${shown}) AS shown`)
      .bind(...values),
    db.prepare(
      `SELECT shown.id AS challenge, who.id, who.name, ${sums('shown.start')}
       FROM (${shown}) AS shown JOIN member ON member.challenge = shown.id JOIN account who ON who.id = member.account
       LEFT JOIN shared s ON s.account = who.id AND s.start >= shown.start - ${BEFORE} AND s.start < shown.until AND s.start <= ?3
       WHERE who.id IN ${circle('?1')} AND ${near('shown.account', 'who.id')} GROUP BY shown.id, who.id`).bind(...values),
  ]);
  const rows = Map.groupBy(standings.results, row => row.challenge);
  return say(200, { challenges: all.results.map(({ id, account, title, measure, start, until, joined }) => ({
    id, title, measure, start, end: until, mine: account === who.id, joined: !!joined,
    standings: ranked(rows.get(id) ?? [], measure, (until - start) / DAY),
  })) });
}

/** Puts it in once, however often it is sent, with its maker in it. */
async function make(db, table, crowd, columns, values, most, joins) {
  const same = columns.map((column, i) => `${column} IS ?${i + 1}`).join(' AND ');
  const [, , kept] = await db.batch([
    db.prepare(
      `INSERT INTO ${table}(${columns}) SELECT ${columns.map((_, i) => `?${i + 1}`)}
       WHERE NOT EXISTS (SELECT 1 FROM ${table} WHERE ${same}) AND (SELECT COUNT(*) FROM ${table} WHERE account = ?1) < ${most}`).bind(...values),
    db.prepare(`INSERT OR IGNORE INTO ${crowd}(${table}, account) SELECT id, account FROM ${table} WHERE ${joins} AND ${same}`).bind(...values),
    db.prepare(`SELECT id FROM ${table} WHERE ${same}`).bind(...values),
  ]);
  return kept.results.length ? say(200, { id: kept.results[0].id }) : no(409, 'full');
}

async function challenge({ db, who, body, now }) {
  const { title, measure, start, end } = body;
  // A day is an hour shorter or longer when the clocks change.
  if (end <= now || end - start < DAY - HOUR || end - start > 92 * DAY + HOUR) return no(400, 'body');
  return make(db, 'challenge', 'member', ['account', 'title', 'measure', 'start', 'until'], [who.id, title, measure, start, end], CHALLENGES_EACH, 'TRUE');
}

async function plans({ db, who, now }) {
  const shown = `SELECT * FROM plan WHERE account IN ${circle('?1')} AND (at IS NULL OR at >= ?2)
    ORDER BY at IS NULL, at, id DESC LIMIT ${LISTED}`;
  const values = [who.id, now - STILL_SHOWN];
  const [all, crowd] = await db.batch([
    db.prepare(`SELECT shown.*, who.name FROM (${shown}) AS shown JOIN account who ON who.id = shown.account
      ORDER BY shown.at IS NULL, shown.at, shown.id DESC`).bind(...values),
    db.prepare(
      `SELECT shown.id AS plan, who.id, who.name FROM (${shown}) AS shown JOIN going ON going.plan = shown.id JOIN account who ON who.id = going.account
       WHERE who.id IN ${circle('?1')} AND ${near('shown.account', 'who.id')} ORDER BY who.name COLLATE NOCASE, who.id`).bind(...values),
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
    [who.id, title, at, Number(cardio), sport, meters, JSON.stringify(exercises)], PLANS_EACH, 'at IS NOT NULL');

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
