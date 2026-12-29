# Building Hermes for iPhone

This builds the proof app: a test of the map, GPS with the screen locked, and typing in sets. You need a Mac with a current Xcode, an iPhone on iOS 18 or newer, a cable, about 10 GB of free disk space, and any Apple ID.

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

| Test | How | Send |
|---|---|---|
| Map | Map tab, Copenhagen, then Measure. Leave the phone alone for 20 seconds. | The line with the frame times, and iPhone model |
| Sheet | Drag the sheet up and down over the map | Does it stick to your finger? |
| GPS | Run tab, Start run, allow location with Precise on. Lock the phone and walk for 60 minutes, then hold to finish. | Time, and the GPS line at the foot of the run |
| Crash | During a run, close the app by swiping it away. Open it again, Run tab, Continue. | Is the distance from before still there? |
| Refusal | Turn off location for Hermes Proof in Settings, press Start run | Which message shows |
| Sets | Sets tab: change the weight in every row, using Next | Does the keyboard ever cover the field? Anything that felt wrong? |

If it crashes by itself, also send the log: Xcode > Window > Devices and Simulators > View Device Logs.
