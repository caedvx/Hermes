# Building Hermes for iPhone

This builds the whole app from source: gym log, runs with GPS, history and friends. You need a Mac with a current Xcode, an iPhone on iOS 18 or newer, a cable, about 10 GB of free disk space, and any Apple ID.

## 1. Tools, once

```sh
brew install cmake pipx
pipx install aqtinstall
aqt install-qt -O ~/Qt mac ios 6.12.0 ios -m qtshadertools
aqt install-qt -O ~/Qt mac desktop 6.12.0 clang_64 -m qtshadertools
```

The second Qt runs on the Mac during the build; the first goes into the app.

## 2. The project

```sh
git clone --branch cpp https://github.com/caedvx/Hermes.git
cd Hermes
~/Qt/6.12.0/ios/bin/qt-cmake -S . -B build/ios -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DQT_HOST_PATH=$HOME/Qt/6.12.0/macos \
  -DHERMES_BUNDLE_ID=com.example.hermes.proof
open build/ios/hermes.xcodeproj
```

Replace `com.example` with something of your own: Apple gives an app ID to one team only. The first run downloads the map library, about 1.8 GB.

## 3. Run it

1. In Xcode, choose the `hermes-proof` scheme and your iPhone.
2. Under Signing & Capabilities for `hermes-proof`, tick automatic signing and pick your team. A free Apple ID shows up as "Personal Team".
3. For a fair test of speed, set Product > Scheme > Edit Scheme > Run > Build Configuration to Release.
4. Press Run. The first build also compiles the map library.
5. If the phone refuses to open the app, turn on Settings > Privacy & Security > Developer Mode, then allow your Apple ID under Settings > General > VPN & Device Management.

With a free Apple ID the app stops opening after 7 days. Press Run again to renew it. Recordings stay as long as you do not delete the app.

To avoid picking the team after every configure, add `-DHERMES_TEAM_ID=<team ID>` in step 2.

## 4. What to test and send back

The Linux version is tested; the rows below are what only an iPhone can show. The first three matter most.

| Test | How | Send |
|---|---|---|
| GPS | Run tab, start a run, allow location with Precise on. Lock the phone and walk for 60 minutes, then hold to finish. | Time, distance, how much battery it used, and whether the line on the map has straight jumps |
| Crash | During a run, close the app by swiping it away. Open it again, Run tab, continue. | Is the distance from before still there? |
| Rest alert | Start a workout, finish a set, lock the phone and wait for the rest to end. Once more with the app in front. | Did it make itself known both times? |
| Refusal | Turn off location for Hermes Proof in Settings, then start a run | Which message shows |
| Map | In Xcode, Product > Scheme > Edit Scheme > Run > Arguments, add `--measure`, press Run. Take it out again afterwards. | The line `frames … median …` from Xcode's console, and iPhone model |
| Keyboard | Type weights and notes in the last sets of a long workout | Does the keyboard ever cover the field? |
| Import | Save a GPX or FIT file in the Files app, then import it in Hermes | Does the session appear with the right date and distance? |
| Export | Make a backup, then open Files > On My iPhone > Hermes Proof | Is the backup there, and does restoring it work? |
| Friends | Sign in with your email, add a friend with an invite code, share one session, clap for one | Does each reach the other phone? With a run: are the first and last stretch missing on the friend's map? |
| Reminder | Plan a session for later today with a friend | Does the reminder arrive? |
| Light and large | Switch the iPhone between dark and light with the app open, then raise the text size in Settings > Display & Brightness | Anything cut off or hard to read |
| VoiceOver | Turn it on and log one set with your eyes shut | Where you got stuck |

If it crashes by itself, also send the log: Xcode > Window > Devices and Simulators > View Device Logs.
