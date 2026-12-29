# Hermes

A training log for friends who run, ride and lift. Android and iPhone, C++ and Qt.

In early access: [hermes.caedvx.com](https://hermes.caedvx.com).

This branch is a rebuild from scratch. The first app (Expo) is at the tag `expo-app`. The design is in `docs/superpowers/specs/`.

## Build

```
cmake --preset dev
cmake --build --preset dev -j3
ctest --preset dev
```

Needs Qt 6.12, CMake 3.28, Ninja, ccache and a C++23 compiler.

`server/` holds the server for accounts, friends and the AI coach, and `site/` the website with the privacy policy and terms. What the app stores ask for is in `docs/stores.md`.

Licence: AGPL-3.0-or-later.
