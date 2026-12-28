# SPDX-License-Identifier: AGPL-3.0-or-later
# Qt Network needs OpenSSL on Android; <folder>/<abi>/libssl_3.so and libcrypto_3.so (docs/android.md).
set(HERMES_ANDROID_OPENSSL "$ENV{HOME}/.local/share/apollo-android/openssl" CACHE PATH "OpenSSL 3 for Android")
file(GLOB hermes_openssl ${HERMES_ANDROID_OPENSSL}/${CMAKE_ANDROID_ARCH_ABI}/*.so)
if(NOT hermes_openssl)
  message(FATAL_ERROR "No OpenSSL in ${HERMES_ANDROID_OPENSSL}; set HERMES_ANDROID_OPENSSL (docs/android.md)")
endif()

set_target_properties(hermes-proof PROPERTIES
  QT_ANDROID_PACKAGE_NAME com.caedvx.hermes.proof
  QT_ANDROID_APP_NAME "Hermes Proof"
  QT_ANDROID_VERSION_CODE 1
  QT_ANDROID_VERSION_NAME 0.1
  QT_ANDROID_MIN_SDK_VERSION 28
  QT_ANDROID_TARGET_SDK_VERSION 36
  QT_ANDROID_COMPILE_SDK_VERSION 36
  QT_ANDROID_PACKAGE_SOURCE_DIR ${PROJECT_SOURCE_DIR}/android
  QT_ANDROID_EXTRA_LIBS "${hermes_openssl}")
