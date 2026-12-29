// SPDX-License-Identifier: AGPL-3.0-or-later
export const MINUTE = 60_000, HOUR = 60 * MINUTE, DAY = 24 * HOUR;

export const say = (status, body) => new Response(body === undefined ? null : JSON.stringify(body), {
  status,
  headers: { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' },
});
export const no = (status, error) => say(status, { error });
/** The same for what never was and for what the asker may not know of. */
export const gone = () => no(404, 'gone');

/** Counts one more, unless `most` of them were done in this window already. */
export async function allow(db, what, span, most, now) {
  const slot = Math.floor(now / span);
  const row = await db.prepare(
    `INSERT INTO tally(what, slot, until, count) VALUES(?1, ?2, ?3, 1)
     ON CONFLICT(what, slot) DO UPDATE SET count = count + 1 WHERE count < ?4 RETURNING count`)
    .bind(what, slot, (slot + 1) * span, most).first();
  return row !== null;
}

/** At most `most` characters of JSON, never held in full when it is longer. */
export async function readBody(request, most) {
  // A character takes three bytes at most for each one that `length` counts.
  const bytes = 3 * most;
  if (!request.body || Number(request.headers.get('Content-Length')) > bytes) return null;
  const parts = [];
  let size = 0;
  for await (const part of request.body) {
    size += part.length;
    if (size > bytes) return null;
    parts.push(part);
  }
  const text = await new Blob(parts).text();
  if (text.length > most) return null;
  try { return JSON.parse(text); } catch { return null; }
}

// Readers give the value to keep, or undefined for one that is refused.

/** Exactly these fields, each through its own reader. */
export const fields = shape => value => {
  if (value === null || typeof value !== 'object' || Array.isArray(value)) return undefined;
  if (Object.keys(value).length !== Object.keys(shape).length) return undefined;
  const read = {};
  for (const [key, reader] of Object.entries(shape)) {
    if (!Object.hasOwn(value, key)) return undefined;
    read[key] = reader(value[key]);
    if (read[key] === undefined) return undefined;
  }
  return read;
};
export const list = (most, reader) => value => {
  if (!Array.isArray(value) || value.length > most) return undefined;
  const read = value.map(reader);
  return read.includes(undefined) ? undefined : read;
};
export const text = (least, most) => value => {
  if (typeof value !== 'string' || !value.isWellFormed() || /[^\P{Cc}\n]/u.test(value)) return undefined;
  const kept = value.trim();
  // Spaces and invisible characters alone do not fill what has to be filled.
  if (least > 0 && !/[^\p{C}\p{Z}]/u.test(kept)) return undefined;
  return kept.length <= most ? kept : undefined;
};
export const amount = most => value => (typeof value === 'number' && value >= 0 && value <= most ? value : undefined);
export const whole = most => value => (Number.isInteger(value) ? amount(most)(value) : undefined);
export const flag = value => (typeof value === 'boolean' ? value : undefined);
export const oneOf = names => value => (names.includes(value) ? value : undefined);
export const sport = oneOf(['run', 'ride', 'walk', 'hike']);

/** SQL: whether two accounts are the same or friends. */
export const near = (a, b) => `(${a} = ${b} OR EXISTS (SELECT 1 FROM friend WHERE account = ${a} AND friend = ${b}))`;
/** SQL: an account and its friends, to put behind IN. */
export const circle = a => `(SELECT ${a} AS id UNION ALL SELECT friend FROM friend WHERE account = ${a})`;

/** The number in a path, or 0, which nothing has. */
export const number = part => (/^[1-9]\d{0,14}$/.test(part) ? Number(part) : 0);
