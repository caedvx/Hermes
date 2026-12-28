#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Puts MapLibre Native Qt at the pinned commit in third_party/, shallow, shared by every build folder.
set -euo pipefail
commit=399311ee6389c32240cc8bcaae7ad751749de1bb
root=$(cd "$(dirname "$0")/.." && pwd)
into=$root/third_party/maplibre-native-qt
# Without it, tiles that arrive while the map is still are only drawn at the next touch: the check for a scheduler
# on the render thread creates one itself, so the library never sets up its own wake-up there.
wake=$root/cmake/maplibre-wake.patch
# Xcode renames objects whose sources share a file name, and an object library then loses them; an archive does not.
core=$root/cmake/maplibre-core.patch
have="$commit $(git hash-object "$wake") $(git hash-object "$core")"
[ "$(cat "$into/.fetched" 2>/dev/null)" = "$have" ] && exit 0
mkdir -p "$into"
cd "$into"
[ -d .git ] || git init -q
git remote get-url origin >/dev/null 2>&1 || git remote add origin https://github.com/maplibre/maplibre-native-qt.git
git fetch -q --depth 1 origin "$commit"
git checkout -q --force FETCH_HEAD
[ ! -e vendor/maplibre-native/.git ] || git -C vendor/maplibre-native checkout -q --force
git submodule update --init --recursive --depth 1 --jobs 4 vendor/maplibre-native
git apply "$wake"
git -C vendor/maplibre-native apply "$core"
echo "$have" >.fetched
