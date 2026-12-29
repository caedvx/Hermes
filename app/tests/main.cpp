// SPDX-License-Identifier: AGPL-3.0-or-later
#include <QGuiApplication>
#include <catch2/catch_session.hpp>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const int failed = Catch::Session().run(argc, argv);
    // What was let go with deleteLater() while no event loop ran.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return failed;
}
