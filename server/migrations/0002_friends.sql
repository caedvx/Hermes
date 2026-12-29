ALTER TABLE account ADD COLUMN name TEXT NOT NULL DEFAULT '';
-- What a friend types in, made when it is first asked for after a name was chosen.
ALTER TABLE account ADD COLUMN code TEXT;
CREATE UNIQUE INDEX account_code ON account(code);
-- Two rows for every pair.
CREATE TABLE friend (
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  friend INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  PRIMARY KEY (account, friend)
) WITHOUT ROWID;
CREATE INDEX friend_friend ON friend(friend);
-- A training session as friends see it. What nobody sums up is JSON in `detail`.
CREATE TABLE shared (
  uid TEXT PRIMARY KEY,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  cardio INTEGER NOT NULL,
  sport TEXT NOT NULL,
  start INTEGER NOT NULL,
  active INTEGER NOT NULL,
  meters REAL NOT NULL,
  climb REAL NOT NULL,
  sets INTEGER NOT NULL,
  grams INTEGER NOT NULL,
  detail TEXT NOT NULL
);
-- Sums and the order of the feed come from the index alone.
CREATE INDEX shared_account ON shared(account, start, uid, active, meters, grams);
-- Whose a uid is, also after the session was withdrawn.
CREATE TABLE owned (
  uid TEXT PRIMARY KEY,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE
) WITHOUT ROWID;
CREATE INDEX owned_account ON owned(account);
CREATE TABLE clap (
  uid TEXT NOT NULL REFERENCES shared(uid) ON DELETE CASCADE,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  PRIMARY KEY (uid, account)
) WITHOUT ROWID;
CREATE INDEX clap_account ON clap(account);
-- Numbers of deleted rows never come back, so a request sent twice cannot hit something newer.
CREATE TABLE comment (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  uid TEXT NOT NULL REFERENCES shared(uid) ON DELETE CASCADE,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  text TEXT NOT NULL,
  at INTEGER NOT NULL
);
CREATE INDEX comment_uid ON comment(uid, account, at);
CREATE INDEX comment_account ON comment(account);
CREATE TABLE challenge (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  title TEXT NOT NULL,
  measure TEXT NOT NULL,
  start INTEGER NOT NULL,
  until INTEGER NOT NULL
);
CREATE INDEX challenge_account ON challenge(account, until);
CREATE INDEX challenge_until ON challenge(until);
CREATE TABLE member (
  challenge INTEGER NOT NULL REFERENCES challenge(id) ON DELETE CASCADE,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  PRIMARY KEY (challenge, account)
) WITHOUT ROWID;
CREATE INDEX member_account ON member(account);
CREATE TABLE plan (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  title TEXT NOT NULL,
  at INTEGER,
  cardio INTEGER NOT NULL,
  sport TEXT NOT NULL,
  meters REAL NOT NULL,
  exercises TEXT NOT NULL
);
CREATE INDEX plan_account ON plan(account, at);
CREATE INDEX plan_at ON plan(at);
CREATE TABLE going (
  plan INTEGER NOT NULL REFERENCES plan(id) ON DELETE CASCADE,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  PRIMARY KEY (plan, account)
) WITHOUT ROWID;
CREATE INDEX going_account ON going(account);
