# Proof results

Verdict: open. Checks still to run are marked "to do".

| Check | Pass | Android (OnePlus CPH2621, Android 16) | iPhone |
|---|---|---|---|
| Map: scripted 20 s run | 95% of frames at or under 16.7 ms | to do | to do |
| Map: ten minutes of use | No crash, streets and names correct | to do | to do |
| GPS: 60 minutes outdoors, screen locked | No gap over 10 s under open sky | to do | to do |
| GPS: Crash now after 10 minutes, reopen | Every stored fix still there | Pass after 40 seconds: 41 of 41 points kept, Continue went on. After 10 minutes: to do | to do |
| GPS: battery used in those 60 minutes | Written down, no limit yet | to do | to do |
| Typing: fill in all 24 sets | Keyboard never covers the field | Pass: all 48 fields stepped through with Next by script, each fully above the bar. Typing in every set by hand: to do | to do |
| Typing: scrolling and back gesture | Tester says it feels normal, or says what does not | to do | to do |

## Found on the phone

- With the screen off, Qt paused the app's event loop: GPS went on, but no point reached the disk. Fixed with `android.app.background_running` in the manifest; to be confirmed by the locked-screen runs.
- Map, first run in central Copenhagen on a 120 Hz screen: 95% of frames within 20.2 ms, usual 9.2, worst 26.3. Misses the target.
- Sitting still indoors for 40 seconds measured 0.04 km. Stage 1 needs to filter GPS noise.
