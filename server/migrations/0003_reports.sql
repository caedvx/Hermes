-- What someone reported, with a copy of it, kept for half a year.
CREATE TABLE report (
  id INTEGER PRIMARY KEY,
  account INTEGER REFERENCES account(id) ON DELETE SET NULL,
  about INTEGER REFERENCES account(id) ON DELETE CASCADE,
  kind TEXT NOT NULL,
  ref TEXT NOT NULL,
  text TEXT NOT NULL,
  at INTEGER NOT NULL
);
CREATE INDEX report_account ON report(account);
CREATE INDEX report_about ON report(about);
CREATE INDEX report_at ON report(at);
-- Hashes of addresses that may not have an account any more.
CREATE TABLE barred (
  hash TEXT PRIMARY KEY,
  at INTEGER NOT NULL
) WITHOUT ROWID;
