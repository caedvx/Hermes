# Hermes Stage 0 (Proof) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Find out on one Android phone and one iPhone whether a C++/Qt app can show a real street map, record GPS with the screen locked, and make typing sets feel normal.

**Architecture:** A small app called Hermes Proof with three tabs: Map, Record, Sets. Maths lives in `core/` (no Qt), storage and location in `services/`, and platform code behind one `LocationSource` interface with a replay version for the desktop. Screens in `app/proof/` are throwaway; anything else is kept only if stage 1's plan takes it over.

**Tech Stack:** C++23, Qt 6.12.0 (Quick from C++, Sql), MapLibre Native Qt at a pinned commit, SQLite, Catch2 3.7.1, CMake, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-28-hermes-design.md`

## Global Constraints

- Minimum iOS 18, minimum Android 9 (API 28). Qt 6.12.0 on both phones; Android NDK 27.1.12297006, as Apollo's working phone build uses.
- No QML files. Non-C++ sources are limited to one Java service and Objective-C++ `.mm` files.
- App ID for this stage is `com.caedvx.hermes.proof`, so it installs beside the old Hermes instead of replacing it.
- `core/` includes no Qt headers and does no I/O.
- Every new source file starts with `SPDX-License-Identifier: AGPL-3.0-or-later`. Copied Apollo files keep theirs. Comments only where the reason is not obvious.
- Tiles come from OpenFreeMap: visible "OpenStreetMap" credit, User-Agent `HermesProof/0.1`, no API key.
- No real routes, names or secrets in the repository. Test tracks are synthetic.
- Never build with unbounded `-j`; use `-j3` on the Linux PC.
- Nothing is pushed until the owner says so. Tasks 1 to 6 need no push.

## Review Focus

1. Location permission refused, or only approximate location granted: the Record tab says which and offers Settings; it never shows "recording". (Task 4)
2. Location switched off in the middle of a recording: the screen says so, stored points stay, and recording continues when it returns. (Task 3)
3. No network when the Map tab opens: the route still draws on a plain ground. (Task 5)
4. The app dies while recording: on reopening, the unfinished recording is found and the lost time counts as a gap. (Task 3)
5. The phone's clock jumps back: distance and gaps never go negative. (Task 2)

## File Structure

| Path | Responsibility |
|---|---|
| `CMakeLists.txt`, `CMakePresets.json` | Presets `dev` (address and undefined-behaviour checks on) and `release` |
| `core/src/hermes/track.{hpp,cpp}` | `Fix`, distance, gaps, report |
| `services/src/hermes/fix_store.{hpp,cpp}` | SQLite storage for recordings |
| `services/src/hermes/location_source.hpp`, `replay_source.{hpp,cpp}` | The location interface; replay for desktop |
| `services/src/hermes/recorder.{hpp,cpp}` | Joins a source to the store |
| `services/src/hermes/android/`, `services/src/hermes/ios/` | Real location sources |
| `app/src/hermes/ui/` | Parts copied from Apollo, renamed to `hermes::ui` |
| `app/src/hermes/map/` | `MapItem` and the two style files |
| `app/proof/` | Three throwaway screens, `main.cpp`, `frame_meter` |
| `android/` | Manifest, icon, `LocationService.java` |
| `ios/Info.plist`, `docs/ios.md` | iPhone settings and the tester's steps |
| `docs/proof/results.md` | Measurements and the verdict |

---

### Task 1: Clean branch that builds and tests

**Files:**
- Create: `CMakeLists.txt`, `CMakePresets.json`, `core/CMakeLists.txt`, `core/src/hermes/track.hpp`, `core/tests/CMakeLists.txt`, `core/tests/track_test.cpp`, `LICENSE`, `README.md`, `.github/workflows/build.yml`
- Modify: `.gitignore`
- Delete: the Expo app's tracked files (they stay in history and under the tag)

**Interfaces:**
- Produces: `hermes::Fix { std::int64_t timeMs; double lat, lon; double accuracy; std::optional<double> altitude, speed; }` in `track.hpp`; library target `hermes_core`; test target `hermes_core_tests`.

- [ ] **Step 1: Keep the old app reachable.** Run `git tag expo-app master && git switch -c cpp`. Expected: `git show expo-app:package.json` prints the old file.
- [ ] **Step 2: Remove the old tracked files** with `git rm -r` on everything except `.gitignore` and `docs/`. Leave untracked `node_modules/`, `.expo/` and `android/` alone except: move the untracked generated `android/` to `~/Projects/Backups/hermes-expo-android-2026-12-28`, because Task 6 needs that path. Rewrite `.gitignore` for `build/`, `deps/`, `.superpowers/`, `node_modules/`, `.expo/`.
- [ ] **Step 3: Write a first test** in `track_test.cpp`: `TEST_CASE("a fix without altitude says so")` with `CHECK_FALSE(hermes::Fix{.timeMs = 1, .lat = 55.0, .lon = 12.0, .accuracy = 5.0}.altitude.has_value())`.
- [ ] **Step 4: Add the build files.** Warnings as in Apollo (`-Wall -Wextra -Wpedantic -Werror`), Catch2 through FetchContent at `v3.7.1`, `LICENSE` with the AGPL-3.0 text, and a README of a few lines: what Hermes is, that this branch is the rebuild, how to build.
- [ ] **Step 5: Build and test.** Run `cmake --preset dev && cmake --build --preset dev -j3 && ctest --preset dev`. Expected: `100% tests passed`.
- [ ] **Step 6: Add a Linux job** to `build.yml` running the same three commands on push to `cpp`, with Qt 6.12.0 from `jurplel/install-qt-action`. It runs only after the first push.
- [ ] **Step 7: Commit** as `Start the C++ rebuild`.

### Task 2: Distance and gaps

**Files:** Modify `core/src/hermes/track.hpp`, `core/tests/track_test.cpp`; create `core/src/hermes/track.cpp`.

**Interfaces:**
- Consumes: `Fix`.
- Produces: `double metersBetween(const Fix& a, const Fix& b)`; `struct TrackReport { double meters; std::int64_t durationMs, longestGapMs; int gapsOver10s; std::size_t fixes; }`; `TrackReport report(std::span<const Fix> fixes)`; `std::vector<Fix> syntheticTrack(std::size_t count, std::int64_t stepMs)`.

- [ ] **Step 1: Write failing tests** with these assertions:

```cpp
// one degree of latitude, mean Earth radius 6371008.8 m
CHECK(metersBetween(at(0, 0), at(1, 0)) == Approx(111195.08).margin(1));
// 0 s, 1 s, 2 s, then 14 s: one gap of 12 s, and no distance across it
CHECK(r.longestGapMs == 12000);  CHECK(r.gapsOver10s == 1);  CHECK(r.meters == Approx(twoSteps));
// exactly 10 s is not a gap
CHECK(tenSeconds.gapsOver10s == 0);
// a fix whose time is not after the previous accepted one is skipped
CHECK(clockJump.meters >= 0);  CHECK(clockJump.durationMs == 5000);
CHECK(report({}).fixes == 0);
CHECK(syntheticTrack(10'000, 1000).size() == 10'000);
```

- [ ] **Step 2: Run** `ctest --preset dev`. Expected: the build fails on the missing functions.
- [ ] **Step 3: Implement.** Haversine distance. `syntheticTrack` is a smooth closed loop in open sea at 0.05 N, 0.05 E, about 3 m per step, so it is nobody's street.
- [ ] **Step 4: Run again.** Expected: all pass.
- [ ] **Step 5: Commit** as `Measure distance and gaps in a track`.

### Task 3: Store every fix and survive being killed

**Files:** Create `services/CMakeLists.txt`, `services/src/hermes/fix_store.{hpp,cpp}`, `location_source.hpp`, `replay_source.{hpp,cpp}`, `recorder.{hpp,cpp}`, `services/tests/{fix_store_test,recorder_test,kill_test}.cpp`, `services/tests/kill_child.cpp`.

**Interfaces:**
- Consumes: `Fix`, `report`, `syntheticTrack`.
- Produces:

```cpp
enum class LocationState { Stopped, Starting, Recording, Denied, Approximate, ServicesOff };
class LocationSource : public QObject {  // signals: fix(const hermes::Fix&), stateChanged(hermes::LocationState)
public: virtual void start() = 0; virtual void stop() = 0; virtual LocationState state() const = 0;
};
class ReplaySource : public LocationSource { public: ReplaySource(std::vector<Fix> fixes, double speed); void setState(LocationState state); };
class FixStore { public: explicit FixStore(const QString& path);
  std::int64_t begin(std::int64_t startMs); void append(std::int64_t recording, const Fix& fix); void finish(std::int64_t recording);
  std::optional<std::int64_t> unfinished() const; std::vector<Fix> fixes(std::int64_t recording) const; };
class Recorder : public QObject { public: Recorder(FixStore& store, LocationSource& source);
  void start(); void resume(); void finish(); bool active() const; LocationState state() const; TrackReport report() const; /* signal: changed() */ };
```

- [ ] **Step 1: Write failing store tests:** ten appended fixes read back equal, including an absent altitude; `unfinished()` returns the recording until `finish()`; reopening the same file gives the same rows.
- [ ] **Step 2: Write failing recorder tests** with `ReplaySource`:
  - `ServicesOff` after 5 fixes, then `Recording` with 5 more: `active()` stays true, `state()` follows, and 10 fixes are stored.
  - `Denied` on start: `active()` is false and no recording row exists.
  - A new `Recorder` on a store with an unfinished recording, then `resume()`, with the next fix 60 s later: same recording, `report().longestGapMs == 60000`.
- [ ] **Step 3: Write the failing kill test.** `kill_child` appends fixes and prints each number after `append` returns. The test sends SIGKILL after 200 lines, reopens the file and checks that every printed number is stored.
- [ ] **Step 4: Implement.** Tables `recording(id, start_ms, finished)` and `fix(recording, seq, time_ms, lat, lon, accuracy, altitude, speed)`. SQLite with `journal_mode=WAL`, `synchronous=NORMAL`, one commit per fix.
- [ ] **Step 5: Run** `ctest --preset dev`. Expected: all pass with no sanitizer output.
- [ ] **Step 6: Commit** as `Keep every location fix on disk as it arrives`.

### Task 4: The app shell, Record tab and Sets tab

**Files:** Create `app/CMakeLists.txt`, `app/src/hermes/ui/**`, `app/proof/{main,proof_window,record_screen,sets_screen,frame_meter}.{hpp,cpp}`, `app/tests/{sets_test,record_test,frame_meter_test}.cpp`, `THIRD_PARTY.md`.

**Interfaces:**
- Consumes: `Recorder`, `ReplaySource`, `FixStore`.
- Produces: `ProofWindow(Recorder& recorder)` with `void addTab(const QString& name, QQuickItem* page)`; `FrameMeter(QQuickWindow& window)` with `void start(); FrameStats stop();` and `struct FrameStats { double medianMs, p95Ms, worstMs; int frames; }`; `double keyboardTop(const QQuickWindow& window)`.

- [ ] **Step 1: Copy from Apollo** (`../Apollo-cpp`, branch `main`): `scene/{fling,pressable,quad,rounded_material,rounded_rect,scroll_view,text,touch_drag}`, `anim/{spring,tween}`, the `TextField` class and `text_fields.cpp`, the shaders `rounded.*`, the Geist fonts with `OFL.txt`, and the parts of `theme/theme.*` they need. Rename the namespace to `hermes::ui`, drop glass and squish, and list the origins in `THIRD_PARTY.md`.
- [ ] **Step 2: Write failing tests:**
  - `sets_test`: with the keyboard top at y = 420 and a field at y = 600 to 648, the screen scrolls so the field's bottom is at or above 408 (12 px clear). With no keyboard, it does not move.
  - `sets_test`: "82,5" and "82.5" both store 82500 grams; an empty or non-numeric field keeps the previous value.
  - `record_test`: `Denied` shows "Location is off for Hermes" and an "Open settings" button; `Approximate` shows "Hermes needs precise location to draw your route"; neither shows "Recording".
  - `frame_meter_test`: intervals of 95 at 8 ms and 5 at 40 ms give a median of 8 and a worst of 40.
- [ ] **Step 3: Implement the screens.** Sets: six exercises with four rows each, last time in grey, weight and reps as `TextField`s with `Qt::ImhFormattedNumbersOnly`, touch targets at least 48 px, and Next moving to the next field. Record: state, time, distance, longest gap, number of fixes, Start, Finish, and a "Crash now" button that calls `std::abort()`. On launch with an unfinished recording, offer Continue or Finish.
- [ ] **Step 4: Run** `ctest --preset dev`, then `build/dev/app/hermes-proof --replay` on the headless output through `~/.claude/skills/ui-loop/capture/hypr.sh`. Expected: tests pass, and the captures show both tabs with no overlap or clipping.
- [ ] **Step 5: Commit** as `Add the proof app with recording and set entry`.

### Task 5: A real street map

**Files:** Create `app/src/hermes/map/{map_item,map_style}.{hpp,cpp}`, `app/src/hermes/map/{night,day}.json`, `app/proof/map_screen.{hpp,cpp}`, `app/tests/map_style_test.cpp`, `cmake/maplibre.cmake`.

**Interfaces:**
- Consumes: `syntheticTrack`, `FrameMeter`, `ProofWindow::addTab`.
- Produces: `class MapItem : public QQuickItem { public: void setStyle(MapStyle style); void setRoute(std::span<const Fix> fixes); void centerOn(double lat, double lon, double zoom); void panBy(QPointF px); void zoomBy(double factor, QPointF at); }`; `enum class MapStyle { Night, Day }`; `MapStyle styleFor(Qt::ColorScheme scheme)`; `QByteArray styleJson(MapStyle style)`.

- [ ] **Step 1: Bring in MapLibre Native Qt** at commit `399311ee6389c32240cc8bcaae7ad751749de1bb` with submodules, through FetchContent and `add_subdirectory`. Options: `MLN_QT_WITH_LOCATION=OFF`, `MLN_QT_WITH_WIDGETS=OFF`, `MLN_QT_WITH_QUICK_PLUGIN=ON` (it builds the texture nodes), `MLN_WITH_OPENGL=ON` on Linux and Android, `MLN_WITH_METAL=ON` and `MLN_QT_STATIC=ON` on iOS. The latest release (3.0.0) predates Metal and Qt 6.12, which is why a commit is pinned.
- [ ] **Step 2: Write failing style tests:** both files parse; every layer's `source` exists; both contain layers for roads, paths, buildings, water, parks and street names; `styleFor(Dark) == Night`, and `Light` and `Unknown` give `Day`.
- [ ] **Step 3: Move the two styles** out of `docs/design/2026-12-28-round-2.html` (function `style(k)`, palettes `P.night` and `P.day`) into the JSON files with the same colours and widths.
- [ ] **Step 4: Implement `MapItem`** on `QMapLibre::Map` with the library's own texture nodes, using `src/quick/plugins/map_quick_item.cpp` as the working example. The route is a GeoJSON source with a casing line and a coloured line, added again whenever a style finishes loading. One finger pans, two fingers zoom around their midpoint.
- [ ] **Step 5: Build the Map tab:** the map, the 10,000-point route, the credit, a sheet that drags over the map without moving it, and a "Measure" button that pans, zooms and drags the sheet by script for 20 s and shows `FrameStats`. The view centres on the route. A second button jumps to central Copenhagen, where there are streets to look at.
- [ ] **Step 6: Check on the PC.** Capture day and night with network, then run once with `unshare -rn` (no network). Expected: streets and names in both styles; without network, a plain ground with the route still drawn and no crash.
- [ ] **Step 7: Commit** as `Draw a street map with the route on it`.

### Task 6: Android

**Files:** Create `android/AndroidManifest.xml`, `android/res/**`, `android/src/com/caedvx/hermes/LocationService.java`, `services/src/hermes/android/android_source.{hpp,cpp}`, `app/android.cmake`, `scripts/android.sh`; modify `app/proof/main.cpp`.

**Interfaces:**
- Consumes: `LocationSource`, `Fix`.
- Produces: `class AndroidSource : public LocationSource`; `scripts/android.sh [install]`, building `build/android/app/android-build/hermes-proof.apk`.

- [ ] **Step 1: Adapt Apollo's `scripts/android.sh`, manifest and `app/android.cmake`.** Own lock file, `ANDROID_PLATFORM=android-28`, `-j3`, label "Hermes Proof". Permissions: `INTERNET`, `ACCESS_NETWORK_STATE`, `ACCESS_COARSE_LOCATION`, `ACCESS_FINE_LOCATION`, `FOREGROUND_SERVICE`, `FOREGROUND_SERVICE_LOCATION`, `POST_NOTIFICATIONS`, `WAKE_LOCK`. Not `ACCESS_BACKGROUND_LOCATION`.
- [ ] **Step 2: Write `LocationService.java`,** a foreground service with `foregroundServiceType="location"`. It asks `LocationManager.GPS_PROVIDER` for updates every 1000 ms with 0 m minimum distance, holds a partial wake lock, shows a notification with time and distance, and forwards each fix and each provider on/off change to C++ through static native methods. It is started only while the app is visible.
- [ ] **Step 3: Write `AndroidSource`.** Ask for permission on `start()`. Fine refused but coarse granted gives `Approximate`; both refused gives `Denied`. Fixes arrive on Android's main thread and are queued to Qt's thread as in Apollo's `media_session.cpp`.
- [ ] **Step 4: Build.** Run `scripts/android.sh`. Expected: `APK:` and a size.
- [ ] **Step 5: Install and check over adb** with the owner's phone connected: `scripts/android.sh install`, open each tab, refuse permission once, grant it, record five minutes with the screen off, press Crash now while recording, reopen, continue. Expected: correct messages, longest gap under 10 s before the crash, nothing already stored is missing.
- [ ] **Step 6: Commit** as `Run the proof on Android`.

### Task 7: iPhone

**Files:** Create `ios/Info.plist`, `ios/LaunchScreen.storyboard`, `services/src/hermes/ios/ios_source.{hpp,mm}`, `app/ios.cmake`, `docs/ios.md`; modify `.github/workflows/build.yml`, `app/proof/main.cpp`.

**Interfaces:**
- Consumes: `LocationSource`, `Fix`.
- Produces: `class IosSource : public LocationSource`; CMake options `HERMES_TEAM_ID` and `HERMES_BUNDLE_ID` (default `com.caedvx.hermes.proof`).

- [ ] **Step 1: Write `IosSource`** on `CLLocationManager`: `desiredAccuracy = kCLLocationAccuracyBest`, `activityType = CLActivityTypeFitness`, `distanceFilter = kCLDistanceFilterNone`, `allowsBackgroundLocationUpdates = YES`, `pausesLocationUpdatesAutomatically = NO`, `showsBackgroundLocationIndicator = YES`, while-using permission. `CLAccuracyAuthorizationReducedAccuracy` maps to `Approximate`.
- [ ] **Step 2: Write `Info.plist`:** `UIBackgroundModes` with `location`, and `NSLocationWhenInUseUsageDescription` "Hermes records your route while you train, also with the screen locked." Deployment target 18.0, automatic signing, team from `HERMES_TEAM_ID`.
- [ ] **Step 3: Add a macOS job** that installs Qt 6.12.0 for iOS and macOS, configures with `qt-cmake -G Xcode`, and builds for a device with `CODE_SIGNING_ALLOWED=NO`. If MapLibre does not build under the Xcode generator, build it first with its own `iOS` preset and `MLN_QT_STATIC=ON`, then link the result; record which way was used in `docs/ios.md`.
- [ ] **Step 4: Write `docs/ios.md`** for someone who knows Xcode but not this project: install Qt with aqtinstall, configure, open the project, pick a team, run on the iPhone, trust the developer profile, reinstall after 7 days, and what to send back (the results table, plus the crash log if it crashed).
- [ ] **Step 5: Commit** as `Build the proof for iPhone`.
- [ ] **Step 6: Ask the owner before pushing** the `cpp` branch. The repository is public.
- [ ] **Step 7: Push and check.** Expected: the Linux and macOS jobs are green. Commit and push fixes until they are.

### Task 8: Measure and decide

**Files:** Create `docs/proof/results.md`; modify the spec if a result changes it.

- [ ] **Step 1: Write the results table** with one column per phone and these rows:

| Check | Pass |
|---|---|
| Map: scripted 20 s run | 95% of frames at or under 16.7 ms |
| Map: ten minutes of use | No crash, streets and names correct |
| GPS: 60 minutes outdoors, screen locked | No gap over 10 s under open sky |
| GPS: Crash now after 10 minutes, reopen | Every stored fix still there |
| GPS: battery used in those 60 minutes | Written down, no limit yet |
| Typing: fill in all 24 sets | Keyboard never covers the field |
| Typing: scrolling and back gesture | Tester says it feels normal, or says what does not |

- [ ] **Step 2: Run the Android column.** adb covers the map and crash checks. The 60-minute walk and the feel of scrolling need the owner.
- [ ] **Step 3: The iPhone tester runs the iPhone column** from `docs/ios.md`.
- [ ] **Step 4: Fix and repeat** what fails, once per cause. If the map still fails, take the spec's fallback. If GPS or typing still fails on iOS, stop and take the evidence to the owner.
- [ ] **Step 5: Write the verdict** at the top of `results.md`: go, go with the map fallback, or stop, and which files stage 1 should keep.
- [ ] **Step 6: Commit** as `Record the proof results`.
