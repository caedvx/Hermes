# Building Hermes for Android

`scripts/android.sh` builds a debug-signed app for 64-bit phones in `build/android`; `scripts/android.sh install` also puts it on the phone connected over adb.

| Needed | Default place | Change with |
|---|---|---|
| Qt 6.12.0 for Android, with Shader Tools | `~/Qt/6.12.0/android_arm64_v8a` | `HERMES_QT_ANDROID` |
| Qt 6.12 for the PC, with Shader Tools | `/usr` | `QT_HOST_PATH` |
| Android SDK with platform 36, NDK 27.1.12297006 | `~/Android/Sdk` | `ANDROID_SDK_ROOT` |
| OpenSSL 3 (`arm64-v8a/libssl_3.so`, `libcrypto_3.so`) | `~/.local/share/apollo-android/openssl` | CMake option `HERMES_ANDROID_OPENSSL` |

The OpenSSL files are the ones Qt recommends, from [KDAB's android_openssl](https://github.com/KDAB/android_openssl).

The app takes the desktop options over adb:

```sh
adb shell am start -n com.caedvx.hermes.proof/org.qtproject.qt.android.bindings.QtActivity \
  -e applicationArguments "'--tab 2 --streets --measure'"
```
