# Hermes server: friends

JSON over HTTPS, `Authorization: Bearer <token>` on everything here. Errors are `{"error": "<word>"}` as in the rest of the server: 400 for a body that does not read, 401 `session`, 403 for what is not yours to do, 404 for what is not there or not visible to you, 409 for a clash, 429 `wait`. Unknown fields in a body are refused. Times are milliseconds since 1970, distances metres, weights grams. A person is `{"id", "name"}`; the mail address is never sent to anyone else.

Only you and your friends see what you share. Every read checks that again, so a removed friend loses sight of everything at once.

| Request | Body | Answer |
|---|---|---|
| `GET /v1/me` | | as before, plus `id`, `name` (may be ""), `code` ("" until there is a name) |
| `PUT /v1/me` | `{name}`, 1 to 30 characters after trimming | 204 |
| `POST /v1/me/code` | | `{code}`; the old one stops working; 403 `name` without a name |
| `GET /v1/friends` | | `{friends: [person]}` by name |
| `POST /v1/friends` | `{code}` | `{friend: person}`, friends both ways at once; 404 `code`, 409 `self`; again is no error; 403 `name` without a name of your own; at most 100 friends, else 409 `full`; at most 20 tries an hour |
| `DELETE /v1/friends/:id` | | 204, both ways; the asker gets a new code, so the old one does not let the friend back in |
| `GET /v1/feed?before=<startMs>` | | `{sessions: [session], more}`: yours and your friends', newest start first, 20 at a time |
| `GET /v1/sessions` | | `{sessions: [{uid, start}]}`: all of your own, newest start first |
| `PUT /v1/sessions/:uid` | session body below | 204; the same uid again replaces it, claps and comments stay; 403 `name` without a name; 409 `taken` when the uid is someone else's |
| `DELETE /v1/sessions/:uid` | | 204, with its claps and comments; also when it is not there |
| `PUT` / `DELETE /v1/sessions/:uid/clap` | | 204 |
| `GET /v1/sessions/:uid/comments` | | `{comments: [{id, who, text, at}]}`, oldest first, the last 200 |
| `POST /v1/sessions/:uid/comments` | `{text}`, 1 to 500 characters | `{id, at}`; 60 an hour, else 429; 500 on one session, else 409 `full` |
| `DELETE /v1/comments/:id` | | 204, for its writer and for the session's owner |
| `GET /v1/boards` | | `{boards: {time, distance, lifted, sessions, self}}`, each `[{who, value}]`, best first, everyone with a value, from what was shared and started in the last 7 days |
| `GET /v1/challenges` | | `{challenges: [{id, title, measure, start, end, mine, joined, standings: [{who, value}]}]}`: running, coming, and over for less than 7 days; all of yours, and the 5 newest of each friend |
| `POST /v1/challenges` | `{title, measure, start, end}`; title 1 to 60, `measure` one of the board names, 1 to 92 days long, end in the future | `{id}`; the maker has joined; at most 10 of your own not over yet and 40 counting those over for less than 7 days, else 409 `full` |
| `PUT` / `DELETE /v1/challenges/:id/me` | | 204, join or leave |
| `DELETE /v1/challenges/:id` | | 204, its maker only |
| `GET /v1/plans` | | `{plans: [plan]}`: with a time from 6 hours ago on, soonest first, then those without one, newest first; all of yours, and the first 10 of each friend |
| `POST /v1/plans` | `{title, at, cardio, sport, meters, exercises: [{name, sets}]}`; `at` may be null; at most 40 exercises | `{id}`; with a time the maker is going; at most 100 of your own, else 409 `full` |
| `PUT` / `DELETE /v1/plans/:id/me` | | 204, going or not |
| `DELETE /v1/plans/:id` | | 204, its maker only |
| `POST /v1/reports` | `{kind, ref, text}`; `kind` is `session` (`ref` its uid), `comment` (`ref` its id) or `answer` (`text` the AI answer, up to 4,000 characters) | 204, also when reported before; 404 for what the asker cannot see and for their own; 20 a day, else 429; kept 180 days |

An address that was barred gets 403 `barred` when it asks for a sign-in code.

A plan is `{id, who, title, at, cardio, sport, meters, exercises, going: [person], me}`, `me` true when you are going.

Session body, and what the feed gives back with `uid`, `who`, `claps`, `clapped` and `comments` (a number) added:

```json
{"cardio": true, "sport": "run", "start": 0, "active": 0, "meters": 0, "climb": 0, "sets": 0, "grams": 0,
 "title": "", "note": "", "splits": [320000], "route": "", "lines": [{"exercise": "", "sets": ""}], "muscles": {"4": 3.5}}
```

`sport` is run, ride, walk or hike. `muscles` maps the number of `hermes::Muscle` to sets. Limits: title 60, note 500, splits 200, route 20,000 characters, lines 60 of 60 and 200 characters, whole body 60,000 characters. `start` may not lie more than a day ahead, `active` at most 48 hours, numbers never negative.

`self` is active time in the period, as a percentage of what the person's own four weeks before it would give for as many days. Those four weeks count as at least 60 minutes a week, so nobody wins by starting from nothing, and 300 is the most.

A uid stays with the account that first used it, also after the session was withdrawn. Each account may make 120 requests a minute.

An account's last 1,000 sessions are kept. Deleting the account deletes all of this. A sign-in lasts a year from when it was last used, renewed at most once a day.
