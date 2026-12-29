# Hermes server

Accounts, friends, and the AI help for premium accounts: a Cloudflare Worker with a D1 database at `hermes-api.caedvx.com`. The app trains without it.

- Sign-in is a six-digit code by mail. Codes are stored keyed-hashed, sessions hashed. A code lives ten minutes and five tries; an address gets three an hour.
- `POST /v1/coach` takes the log and the talk, and answers for premium accounts only. Rules, model and answer shape are set here, not by the app. The most a question can cost is set aside before it is asked and corrected after, so neither monthly limit can be passed: `MICROS_EACH` per account, `MICROS_ALL` together, in millionths of a dollar.
- The coach answers from `src/evidence.js`: guidelines, meta-analyses and a few trials, each checked against its abstract and linked. It may only cite from that list, and the server writes the source line, so a source cannot be made up. A wrong reading of a listed study is still possible.
- Questions, answers and addresses are never logged. Questions and answers are never stored.
- Friends are described in `API.md`. Only an account and its friends see what it shares, checked in the query of every request. Friends of one member who are not friends themselves do not see each other: not in comments or counts, not in standings, not among those going.
- Deleting an account deletes everything that refers to it in the tables. Codes asked for by an address stay counted for up to two days, against misuse.

```sh
npm test                         # needs Node 24
npx wrangler deploy              # new database tables first: npx wrangler d1 migrations apply hermes --remote
npx wrangler secret put OPENAI_KEY
npx wrangler secret put REPORT_TO   # where a mail goes when something is reported; optional
./premium someone@example.com    # also --off and --list
./reports                        # what was reported; also --remove, --bar and --done with its number
```

On Cloudflare's free plan, mail only reaches addresses verified under Email Routing in the account. Everyone else is told accounts are not open yet; the Workers Paid plan lifts that.
