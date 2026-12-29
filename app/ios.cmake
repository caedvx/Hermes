# SPDX-License-Identifier: AGPL-3.0-or-later
set(HERMES_TEAM_ID "" CACHE STRING "Apple team that signs the app; empty to pick it in Xcode")
set(HERMES_BUNDLE_ID com.caedvx.hermes.proof CACHE STRING "App ID; Apple allows each one for a single team")

set_target_properties(hermes-proof PROPERTIES
  MACOSX_BUNDLE TRUE
  MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/ios/Info.plist
  MACOSX_BUNDLE_GUI_IDENTIFIER ${HERMES_BUNDLE_ID}
  QT_IOS_LAUNCH_SCREEN ${PROJECT_SOURCE_DIR}/ios/LaunchScreen.storyboard
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${HERMES_BUNDLE_ID}
  XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
  XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY 1)
if(HERMES_TEAM_ID)
  set_target_properties(hermes-proof PROPERTIES XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ${HERMES_TEAM_ID})
endif()
target_sources(hermes-proof PRIVATE ${PROJECT_SOURCE_DIR}/ios/PrivacyInfo.xcprivacy)
set_source_files_properties(${PROJECT_SOURCE_DIR}/ios/PrivacyInfo.xcprivacy PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
