# Hermes: design

Date: 2026-12-28. Status: approved by the owner 2026-12-28; look direction picked the same day.

Items marked **(call)** are proposals made while writing, not owner decisions. Everything else was decided with the owner or follows from the code and sources listed at the end.

## Why

Hermes is a training log for a group of friends who do both cardio and gym work. They train on their own time, see and react to each other's sessions, compete, and plan together. It should also stand up as a portfolio piece. It replaces the May 2026 Expo app; no old code carries over.

## Goals

- Cardio and gym are equal halves: one session type, one feed, one history.
- A session is never lost: not to a dead phone, a killed app or a missing connection.
- The gym screen opens on today's routine with last time's weights filled in; finishing a set is one tap.
- One C++ code base for Android and iOS.
- Distance, time and splits that a friend with another tracker would accept.

## Non-goals

- Live shared workouts or live positions. No realtime server.
- Open sign-up for strangers, public profiles, or moderation tools.
- A website, until the phone app is good.
- Swimming (phone GPS is poor in water), heart-rate sensors and watch apps in stage 1.
- Automatic progression programmes (percentages, RPE, deloads).

## Anti-goals

- A running app with a gym tab bolted on, or the reverse.
- Any screen that needs the network to record or to show your own history.
- Unusual behaviour in ordinary things: scrolling, typing a number, going back, dragging a sheet.

## Stages

The project is too big for one plan. Each stage gets its own plan and is usable by itself.

| Stage | Contents | Needs |
|---|---|---|
| 0. Proof | Map, background GPS and number entry on both phones | The tester's Mac and iPhone |
| 1. Log | Both recorders, routines, history, records, import, export. Offline, no account | Stage 0 passed |
| 2. Friends | Accounts, invites, feed, reactions, comments, sync | Supabase project; paid Apple account for iPhone friends |
| 3. Compete | Challenges and boards | Stage 2 |
| 4. Plan | Shared routines, scheduled sessions, who is coming | Stage 2 |

This document specifies stages 0 and 1. Stages 2 to 4 are outlined so that stage 1 does not block them; each gets its own design before it is planned.

## Approaches

| Approach | Trade-off |
|---|---|
| Kotlin Multiplatform + Compose | Standard Android behaviour and good iPhone behaviour from the start; map library still in beta. Recommended first |
| Expo / React Native | Easiest iPhone testing; the recorder would still need separate Swift and Kotlin |
| SwiftUI + Compose over a shared core | Best feel on each phone; every screen built twice |
| **C++ with Qt Quick (picked)** | One C++ code base. Touch behaviour needs tuning by hand and the map library needs work |

The owner chose C++/Qt knowing the tuning cost. Afterwards we confirmed that Apollo's C++/Qt phone build already runs on the owner's Android phone, so its build scripts, touch code and UI foundation can be reused. That lowers the cost on Android. iOS remains new ground for Qt here.

**(call)** The interface is Qt Quick driven from C++, with no QML files, as in Apollo. That is what makes Apollo's components reusable.

## Constraints

- Development happens on Arch Linux. iOS is built in Xcode on a friend's MacBook and tested on that friend's iPhone. Their role is building, testing and reporting iOS problems, not writing a separate app.
- Qt's current documentation supports iOS 18 and later and Android 9 (API 28) and later. Those are the minimums. Pin one Qt version and its matching NDK for both platforms.
- App ID stays `com.caedvx.hermes`.
- Without the paid Apple account ($99 a year), iPhone installs expire after 7 days and only reach devices the tester signs for. That is enough for stages 0 and 1. Stage 2 needs TestFlight.
- The repository is public, so GitHub's macOS runners cost nothing. No secrets, routes or personal data in the repository or in test files.

## Architecture

```
                 app/      Qt Quick screens in C++
                  |
               services/   recorder, storage, import/export, timers
                  |                    |
                 core/              platform/
        plain C++: track maths,     android/  Java service, notifications
        gym maths, records          ios/      Objective-C++ equivalents
```

- `core/` has no Qt and no I/O. Same input, same result. It holds the filter, distance, splits, pauses, elevation, volume and records.
- `services/` owns SQLite and the running session. Screens observe it and send commands; they hold no session state.
- `platform/` is one small C++ interface with three implementations: Android, iOS and a desktop replay that feeds recorded tracks. Everything can therefore be developed and tested on Linux.
- The only non-C++ sources are the Android service shim in Java and the Objective-C++ files on iOS.
- Copy the parts needed from Apollo (scene items, text input, scrolling, sheets, animation, Android build script) instead of making a shared library now. **(call)** Two apps are too few to know what the shared interface should be.

## Stage 0: proof

Three questions could sink the project, so they are answered first with throwaway code on both phones.

1. **Map.** MapLibre Native Qt has a 3.0.0 release from 2024 with mobile builds for Qt 6.5 and 6.6. Version 4, with Metal and Vulkan, is marked unreleased. Show a vector map with a 10,000-point route, pan and zoom it, and drag a sheet over it. Pass: builds against our Qt version on both phones, no crash in ten minutes, and frame times that hold 60 frames per second.
2. **Background GPS.** Record 60 minutes with the screen locked. Pass: no gap over 10 seconds under open sky and the full track on disk after the app is killed.
3. **Number entry.** A list of sets with weight and rep fields. Pass: the keyboard never covers the active field, scrolling feels normal to both testers, and back gestures work.

If the map fails, stage 1 draws the route on a plain background and shows the map as a still image, while a better map is worked on separately. If GPS or number entry fails on iOS after a serious attempt, return to the owner with the evidence before going on.

## Stage 1: recording cardio

Sports: run, ride, walk, hike.

**Location source**
- Android: a foreground service of type `location`, started while the app is visible, using the system GPS provider so it does not depend on Google services. It shows a lasting notification with time and distance. It does not ask for "all the time" location access.
- iOS: `CLLocationManager` with background location updates enabled, automatic pausing off, and "while using" permission. The system's location indicator stays visible.
- Ask for permission when the user first starts a cardio session, with one sentence saying why. If refused, explain and link to settings. If only approximate location is granted, say that routes need precise location.

**Storage**
- Write every fix to SQLite as it arrives, including those the filter rejects. Raw data is never changed, so better maths later can recompute old sessions.
- On launch, an unfinished session offers Continue, Finish or Discard. Time while the app was dead counts as a gap, and no line is drawn across it.

**Maths (starting values, tuned on real tracks)**
- Reject a fix with accuracy worse than 30 m, a timestamp not after the previous one, or an implied speed above the limit for the sport: 12 m/s run, 30 m/s ride, 4 m/s walk and hike.
- Start a new segment after a gap over 10 seconds. Distance is summed inside segments only.
- Auto-pause after 10 seconds below 0.5 m/s (1 m/s for rides); resume after 3 seconds above it. It can be turned off.
- Elapsed time is finish minus start. Moving time is elapsed minus the union of manual pauses, automatic pauses and gaps, so no second is subtracted twice.
- Elevation gain counts climbs over 3 m on smoothed altitude.
- Compute totals step by step as fixes arrive. Recomputing from raw data must give the same result; a test checks this.

**While recording:** time, distance, current pace (speed for rides), average, kilometre splits and the map. Pause and Finish cannot be hit by accident **(call: hold to finish)**.

## Stage 1: logging gym

- **Routines.** A named list of exercises, each with target sets, a rep range and a rest time. Routines sit in a repeating order or on weekdays. The gym screen opens on the next one, and any other is one tap away. An empty session is possible.
- **Sets.** Each row shows last time's result and is pre-filled with it. Tap to finish; tap a number to change it. A set has a type: normal, warm-up or drop. Warm-ups do not count towards volume or records.
- **Exercise kinds.** Weight and reps, bodyweight and reps with optional added weight, and time. That covers planks and pull-ups without a second system.
- **Exercise list.** Ships with about 150 common exercises written for this project, with the muscles worked and equipment **(call)**, plus custom ones. No copied descriptions or images.
- **Changes mid-session.** Add, remove, reorder or swap exercises. On finish, ask once whether to save the changes to the routine.
- **Rest timer.** Starts when a set is finished. Stored as an end time, so it stays right if the app sleeps. It alerts through a system notification with the screen locked. If Android refuses exact alarms, use an inexact one and say it may be late.
- **Units.** Kilograms by default, pounds as a setting. Store whole grams.

Every tap is saved at once, with the same Continue, Finish or Discard choice after a crash. One session runs at a time.

## Stage 1: history and records

- One list of sessions, newest first, filtered by all, cardio or gym.
- Cardio detail: map, splits, pace and elevation charts. Gym detail: exercises, sets, volume.
- Weekly totals: sessions, active time, distance and volume. Distance and volume are never added together.
- Records: fastest 1, 5 and 10 km, half and full marathon anywhere within a run, longest distance per sport, and per exercise heaviest weight, most reps at a weight and best estimated one-rep max (Epley, sets of 12 reps or fewer).
- Edit title, note, sport and sets; delete with undo. Records are recomputed after any change.

## Stage 1: import and export

- Import GPX and FIT, one file or many. Skip a file whose sport, start time and duration match an existing session, and report what was skipped. A bad file never stops the rest.
- Export a cardio session as GPX, and everything as a zip of GPX files plus one documented JSON file. A test exports, imports into an empty database and compares.
- Warn that exported routes show where you live.

## Data

| Table | Holds |
|---|---|
| `session` | id, kind (cardio or gym), sport, title, note, state, start, end, UTC offset, summary numbers, updated, deleted |
| `track_point` | session, sequence, time, latitude, longitude, altitude, accuracy, speed, rejected reason |
| `pause` | session, start, end, manual or automatic |
| `exercise` | id, name, kind, equipment, custom flag |
| `exercise_muscle` | exercise, muscle, main or assisting; several rows per exercise |
| `routine`, `routine_exercise` | order or weekday, targets, rest |
| `session_exercise`, `gym_set` | order, type, weight, reps, duration, finished time |

IDs are UUIDv7 made on the phone, so sessions can be uploaded later without renumbering. Deletes are kept as marks so stage 2 can sync them. Every schema change is a numbered migration with a test that starts from the previous version.

## Later stages

- **Friends.** A new Supabase project of its own, with row rules so only you and accepted friends can read a session. Friends join by invite code. Sessions are private until shared, with a default you can set. Uploads go through a retrying queue, and tracks are stored as compressed files, not rows, to keep traffic low. Start and end of a route near home are cut on the phone before upload, so the server never sees them.
- **Compete.** Challenges are scored against your own recent baseline so a runner and a lifter can share one. Separate boards cover distance and lifts. Imported and edited sessions are marked. The formula needs its own design.
- **Plan.** Share a routine as a copy, schedule a session, answer yes or no, get a reminder.

## Pulled forward from later stages

Asked for by the owner on 2026-12-28 and built the same day, ahead of stage 1.

- **Exercise library.** 148 exercises to pick from, each with its muscles and equipment. Nobody has to type or rename an exercise; one that is missing can still be added with muscles of its own.
- **Muscle tracking.** The gym start shows a body from the front and behind, for today or the last seven days. A set counts one for each targeted muscle and a half for each assisting one; the colour is full from eight sets. Cardio does not count yet.
- **Accounts and premium.** An account is a mail address, signed in with a mailed code. Logging, history, muscles and, later, friends are free, and logging needs no account. AI help is premium. Premium is given by command (`server/premium`); nothing is sold yet. The server is a Cloudflare Worker with D1 in `server/`. Stage 2 should build friends on these accounts instead of a Supabase project **(call)**.
- **AI help.** Questions about training, and workouts planned, changed or reordered, on OpenAI's `gpt-6-luna`.
  - One central key, held by the server and never in the app. Each account may use $0.50 a month and everyone together $5, both enforced before a question is asked.
  - A question sends the workouts, the latest 21 gym days, sets per muscle and the library, with `store` off. The mail address, runs and location are never sent. The app says so on the account page.
  - It only suggests. A workout changes when the user accepts it, and logged sets cannot be changed at all.
  - It does not diagnose pain or injury and points to a doctor or physiotherapist.
- **Before anything is sold:** Apple's paid account, a privacy policy, tax, in-app purchase checked by the server, and the store exception to the licence.

## Look

Two rounds of mockups with the owner: `docs/design/2026-12-28-directions.html`, then `docs/design/2026-12-28-round-2.html`, which is the current reference.

- **A real street map** under the route: roads, paths, buildings, water, parks and street names, in our own map style. The shaded relief map from round 1 was rejected.
- **No drawn barbell or other showpiece.** The owner called it gimmicky. The gym screen leads with the current set, with last time's sets beside today's. Which plates to load is one line of text.
- **Comparison with last time** on runs and sets, as plain information. An easy day must not read as a failure, so being behind never gets a warning colour.
- Near-black neutral ground, one plain typeface, large numbers. The route is the only strong colour.

The map follows the phone: light in light mode, dark in dark mode. The owner called round 2 a good base that needs refining, so spacing, weight, colour and motion are settled with one-variable A/B pairs before stage 1 screens.

Stage 1 must support light and dark, large system text, screen-reader labels, and touch targets of at least 44 points.

## Maps

OpenFreeMap for tiles: no key and no request limit listed, credit required, unique User-Agent required. It gives no uptime promise, so the style address is a setting in the build and a missing map never blocks recording. Offline map areas are not in stage 1.

## Testing

- `core/`: unit tests, including hand-checked tracks for pauses, gaps, jumps and splits.
- Services: kill the process mid-session and check that nothing already stored is missing.
- Desktop replay: feed whole recorded tracks through the real app at high speed.
- Every push: tests on Linux, an Android build, and an iOS build on a GitHub Mac.
- On phones before stage 1 ends: a one-hour locked-screen session on each, compared with another tracker or a measured route. Target: distance within 2%.
- Test tracks are synthetic or moved away from their real place.

## Repository and licence

- Work on a new branch in `caedvx/Hermes`. Tag the old app before it is replaced, so nothing is lost. `Hermes-Web` stays untouched.
- `docs/ios.md` lists the exact Xcode steps from a clean Mac to a running iPhone.
- **(call)** AGPL-3.0-or-later; the repository has no licence today. Whether GPL-family apps fit Apple's store terms is disputed, so add an extra permission for app stores before outside code is accepted, and record contributors' agreement to it. Qt and every bundled library are listed with their licences. Check the Qt modules used and iOS linking against Qt's own terms before any store release.

## Left to the builder

Class layout, SQL details, chart drawing, exact filter smoothing, wording of notices, and tuning of the starting values above when real tracks show better ones.

## Sources

- Qt supported platforms: https://doc.qt.io/qt-6/supported-platforms.html
- Qt positioning on Android: https://doc.qt.io/qt-6/qtpositioning-android.html
- MapLibre Native Qt releases: https://github.com/maplibre/maplibre-native-qt/releases
- MapLibre Native Qt changelog: https://github.com/maplibre/maplibre-native-qt/blob/main/CHANGELOG.md
- OpenFreeMap: https://openfreemap.org/
