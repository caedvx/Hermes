#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds the Android app (arm64, debug-signed) in build/android.
# Usage: scripts/android.sh [install]    with install: also put it on the connected phone
set -euo pipefail
cd "$(dirname "$0")/.."

qt=${HERMES_QT_ANDROID:-$HOME/Qt/6.12.0/android_arm64_v8a}
export ANDROID_SDK_ROOT=${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}
export ANDROID_NDK_ROOT=${ANDROID_NDK_ROOT:-$ANDROID_SDK_ROOT/ndk/27.1.12297006}
adb=$ANDROID_SDK_ROOT/platform-tools/adb
dir=build/android

export QT_ANDROID_KEYSTORE_PATH=$HOME/.android/debug.keystore
export QT_ANDROID_KEYSTORE_ALIAS=androiddebugkey
export QT_ANDROID_KEYSTORE_STORE_PASS=android
export QT_ANDROID_KEYSTORE_KEY_PASS=android

launcher=$(command -v ccache || true)
export CCACHE_BASEDIR="$PWD" CCACHE_NOHASHDIR=1
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/hermes-build.lock"
flock 9
if [ ! -f "$dir/build.ninja" ]; then
  "$qt/bin/qt-cmake" -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DQT_HOST_PATH="${QT_HOST_PATH:-/usr}" -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
    -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" -DANDROID_PLATFORM=android-28 -DQT_ANDROID_SIGN_APK=ON \
    ${launcher:+-DCMAKE_CXX_COMPILER_LAUNCHER="$launcher"}
fi
cmake --build "$dir" --target apk -j3
flock -u 9

apk=$dir/app/android-build/hermes-proof.apk
# Without the driver the app builds and installs, then stops at launch.
unzip -l "$apk" | grep sqldrivers_qsqlite >/dev/null || { echo "The APK has no SQLite driver." >&2; exit 1; }
echo "APK: $apk ($(du -h "$apk" | cut -f1))"

if [ "${1:-}" = install ]; then
  if ! "$adb" get-state >/dev/null 2>&1; then
    echo "No phone connected; not installed." >&2
    exit 1
  fi
  "$adb" install -r "$apk"
fi
