// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/theme/theme.hpp"

#include <QGuiApplication>
#include <catch2/catch_session.hpp>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    // As in the app: words are as wide on every computer.
    hermes::ui::type::loadFonts();
    const int failed = Catch::Session().run(argc, argv);
    // What was let go with deleteLater() while no event loop ran.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return failed;
}
