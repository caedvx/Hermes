# Hermes

A training log for friends who run, ride and lift. Android and iPhone, C++ and Qt.

This branch is a rebuild from scratch and not usable yet. The first app (Expo) is at the tag `expo-app`. The design is in `docs/superpowers/specs/`.

## Build

```
cmake --preset dev
cmake --build --preset dev -j3
ctest --preset dev
```

Needs Qt 6.12, CMake 3.28, Ninja, ccache and a C++23 compiler.

Licence: AGPL-3.0-or-later.
