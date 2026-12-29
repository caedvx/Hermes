// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDesktopServices>
#include <QUrl>

namespace hermes::gym {

/// A page of the website, in the phone's browser.
inline void openSite(QLatin1StringView page) { QDesktopServices::openUrl(QUrl(QStringLiteral("https://hermes.caedvx.com/") + page)); }

}  // namespace hermes::gym
