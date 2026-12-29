# The Hermes export

"Export everything" makes one zip file with all your training in it. This page is for anyone who wants to read that data with their own script or move it to another program.

The export shows where you have been, and so probably where you live. Think before you pass it on.

```
hermes.zip
├── runs/
│   ├── 2026-12-28 0815 run.gpx
│   ├── 2026-12-28 0815 run 2.gpx     a second one from the same minute
│   └── 2026-12-29 1730 ride.gpx
└── hermes.json
```

## What the export is not

To move to a new phone, use the backup. It holds everything exactly as it was, and restoring it brings the gym log back. Choosing an export under import adds its recordings only: the GPX files are read and `hermes.json` is ignored. Removed recordings and removed workouts are not in the export.

## The GPX files

One file for each recording: GPX 1.1, in UTF-8. The name holds the start in the phone's local time and the sport, `run`, `ride`, `walk` or `hike`.

| Where | What |
|---|---|
| `metadata/time` | When the recording was started, which can be a little before the first point |
| `trk/name` | The title; left out when empty |
| `trk/desc` | The note; left out when empty |
| `trk/type` | `running`, `cycling`, `walking` or `hiking` |
| `trk/trkseg` | One segment for each stretch between breaks. A silence of more than 10 seconds is a break too. Points recorded during a break are left out |
| `trkpt` `lat`, `lon` | Degrees, WGS 84, seven decimals |
| `trkpt/ele` | Metres; left out when the phone gave none |
| `trkpt/time` | UTC, with milliseconds when there are any |
| `trkpt/extensions/hermes:accuracy` | How far off the position may be, in metres |
| `trkpt/extensions/hermes:speed` | Metres per second, as the phone measured it |

The two last ones are in the namespace `https://github.com/caedvx/Hermes/gpx/1`.

Hermes leaves points with an accuracy worse than 30 metres out of the distance, and measures nothing between two points more than 10 seconds apart. Other programs may therefore show a slightly different distance.

## hermes.json

UTF-8. Times are ISO 8601 in UTC with milliseconds, weights whole grams, lengths metres, and durations milliseconds unless the name says otherwise. `null` means there is no value. Later versions may add fields, so skip those you do not know; `version` goes up when the meaning of a field changes.

```json
{
  "format": "hermes",
  "version": 1,
  "exported": "2026-12-29T18:00:00.000Z",
  "recordings": [
    {
      "uid": "019b6a4e-5c00-7d3a-9a51-3f1c2b7e8d90",
      "sport": "run",
      "start": "2026-12-28T07:15:00.000Z",
      "title": "Easy one",
      "note": "",
      "imported": false,
      "file": "runs/2026-12-28 0815 run.gpx",
      "meters": 5012.4,
      "movingMs": 1650000,
      "durationMs": 1710000,
      "climbMeters": 34.5
    }
  ],
  "workouts": [
    { "name": "Push", "exercises": [ { "name": "Barbell Bench Press", "sets": 4 } ] }
  ],
  "exercises": [
    { "name": "Barbell Bench Press", "kind": "weighted", "own": false, "muscles": [ "Chest" ] }
  ],
  "days": [
    {
      "day": "2026-12-28",
      "title": "",
      "note": "Slept well",
      "started": "2026-12-28T16:02:11.000Z",
      "ended": "2026-12-28T17:01:40.000Z",
      "exercises": [
        {
          "name": "Barbell Bench Press",
          "sets": [
            { "grams": 40000, "reps": 10, "seconds": null, "kind": "warmup" },
            { "grams": 60500, "reps": 8, "seconds": null, "kind": "normal" }
          ]
        }
      ]
    }
  ]
}
```

**`recordings`**, newest first

| Field | Meaning |
|---|---|
| `uid` | The same for this recording on every device |
| `sport` | `run`, `ride`, `walk` or `hike` |
| `imported` | `true` when it came from a file and was not recorded by Hermes |
| `file` | Its GPX file in this zip; `null` when it has no points |
| `meters`, `climbMeters` | Distance, and height gained |
| `movingMs` | Time without breaks and gaps in the signal |
| `durationMs` | Time from the first point to the last |

**`workouts`**, in the order of the app. `sets` is how many sets the workout offers for that exercise.

**`exercises`**: every exercise that is in a workout, has sets, or is your own, by name.

| Field | Meaning |
|---|---|
| `kind` | `weighted`, `bodyweight` (grams are extra weight) or `timed` (seconds in place of reps) |
| `own` | `true` when you made it yourself |
| `muscles` | The muscles it trains most |

**`days`**: every day with sets, newest first. A day lasts until four in the morning, so a set done at 01:30 belongs to the day before. `started` and `ended` are when the first and the last set were entered, `null` when unknown. The `kind` of a set is `normal`, `warmup` or `drop`.

## An example

This adds up the kilometres of every month, with nothing but Python:

```python
import collections, json, zipfile

with zipfile.ZipFile("hermes.zip") as archive:
    data = json.loads(archive.read("hermes.json"))

months = collections.Counter()
for recording in data["recordings"]:
    months[recording["start"][:7]] += recording["meters"] / 1000
for month, km in sorted(months.items()):
    print(month, round(km, 1))
```

## What import accepts

- GPX 1.0 and 1.1 with times, and FIT activity files, each also packed as `.gz`.
- Zip files of these, such as this export or the one from Strava. A zip inside a zip is not opened.
- At most 200 MB for each file, unpacked.

A recording that is here already is skipped: the same sport, with start and moving time within five seconds. A sport Hermes does not have becomes a run, a ride or a walk, whichever fits its average speed. Points without a time, or with one that goes backwards, are left out.

Many watches store a point only every 10 to 60 seconds. Where two points of one segment are more than 10 seconds and at most 3 minutes apart, import adds points on the straight line between them, at most 5 seconds apart, so that the stretch counts. It does not when the line would be too fast for the sport. In a file whose points are mostly closer together, it also does not when the line would be slower than half the usual speed, since that was most likely a stop. Longer silences stay breaks.
