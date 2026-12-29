// SPDX-License-Identifier: AGPL-3.0-or-later
import { DAY, allow, circle, fields, gone, near, no, number, oneOf, say, text } from './common.js';

const A_DAY = 20, KEPT = 180 * DAY;

/** What is reported, as the asker sees it. */
const found = {
  session: (db, who, ref) => db.prepare(
    `SELECT shared.account AS about, name || char(10) || (detail ->> 'title') || char(10) || (detail ->> 'note') AS text
     FROM shared JOIN account ON account.id = shared.account WHERE uid = ?2 AND shared.account IN ${circle('?1')}`).bind(who.id, ref).first(),
  comment: (db, who, ref) => db.prepare(
    `SELECT comment.account AS about, name || char(10) || text AS text
     FROM comment JOIN shared ON shared.uid = comment.uid JOIN account ON account.id = comment.account
     WHERE comment.id = ?2 AND shared.account IN ${circle('?1')} AND comment.account IN ${circle('?1')} AND ${near('shared.account', 'comment.account')}`)
    .bind(who.id, number(ref)).first(),
};

async function report({ db, env, who, body, now }) {
  const { kind, ref } = body;
  if (kind === 'answer' && !body.text) return no(400, 'body');
  const it = kind === 'answer' ? { about: null, text: body.text } : await found[kind](db, who, ref);
  if (!it || it.about === who.id) return gone();
  if (!(await allow(db, `report ${who.id}`, DAY, A_DAY, now))) return no(429, 'wait');
  const row = await db.prepare(
    `INSERT INTO report(account, about, kind, ref, text, at) SELECT ?1, ?2, ?3, ?4, ?5, ?6
     WHERE NOT EXISTS (SELECT 1 FROM report WHERE account = ?1 AND kind = ?3 AND ref = ?4 AND text = ?5) RETURNING id`)
    .bind(who.id, it.about, kind, ref, it.text, now).first();
  if (row && env.REPORT_TO) {
    try {
      await env.EMAIL.send({ from: { email: env.SENDER, name: 'Hermes' }, to: env.REPORT_TO, subject: `Hermes report ${row.id}: ${kind}`,
        text: 'Something in Hermes was reported. Read it with server/reports.\n' });
    } catch (error) {
      console.error('report mail', error?.code);
    }
  }
  return say(204);
}

export const routes = [
  ['POST /v1/reports', report, fields({ kind: oneOf(['session', 'comment', 'answer']), ref: text(0, 64), text: text(0, 4000) })],
];

export const old = (db, now) => db.prepare('DELETE FROM report WHERE at < ?').bind(now - KEPT);
