CREATE TABLE account (
  id INTEGER PRIMARY KEY,
  email TEXT NOT NULL UNIQUE,
  created INTEGER NOT NULL,
  premium_until INTEGER NOT NULL DEFAULT 0
);
-- One waiting code per address.
CREATE TABLE code (
  email TEXT PRIMARY KEY,
  hash TEXT NOT NULL,
  until INTEGER NOT NULL,
  tries INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;
-- How often something was done in a window of time: codes per address, mails in all.
CREATE TABLE tally (
  what TEXT NOT NULL,
  slot INTEGER NOT NULL,
  until INTEGER NOT NULL,
  count INTEGER NOT NULL,
  PRIMARY KEY (what, slot)
) WITHOUT ROWID;
CREATE TABLE session (
  hash TEXT PRIMARY KEY,
  account INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  until INTEGER NOT NULL
) WITHOUT ROWID;
CREATE INDEX session_account ON session(account);
-- In millionths of a dollar. Account 0 is everyone together.
CREATE TABLE spending (
  account INTEGER NOT NULL,
  month TEXT NOT NULL,
  micros INTEGER NOT NULL,
  PRIMARY KEY (account, month)
) WITHOUT ROWID;
