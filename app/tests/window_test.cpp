// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"

#include "look.hpp"
#include "voice.hpp"

#include <catch2/catch_test_macros.hpp>

using hermes::proof::keyboardEdge;

TEST_CASE("the keyboard's edge is found however the phone makes room for it") {
    // Laid over the window.
    CHECK(keyboardEdge(800, 24, QRectF(0, 500, 390, 300)) == 500);
    // The safe area grew, or the window shrank and the keyboard is below it.
    CHECK(keyboardEdge(800, 300, QRectF(0, 800, 390, 300)) == 500);
    CHECK(keyboardEdge(500, 0, QRectF(0, 500, 390, 300)) == 500);
    CHECK(keyboardEdge(800, 300, {}) == 500);
    // The safe area is already gone while the keyboard stays.
    CHECK(keyboardEdge(800, 16, QRectF(0, 490, 360, 310)) == 490);
}

TEST_CASE("a window filled again keeps the tab that was in front") {
    hermes::proof::ProofWindow window;
    window.resize(390, 844);
    std::vector<QQuickItem*> pages;
    const auto fill = [&] {
        pages.clear();
        for (int i = 0; i < 3; ++i) {
            pages.push_back(new QQuickItem);
            window.addTab(QString::number(i), hermes::gym::Sign::Plus, pages.back());
        }
    };
    fill();
    window.show(2);
    window.clear();
    fill();
    CHECK(window.shown() == 2);
    CHECK_FALSE(pages[0]->isVisible());
    CHECK(pages[2]->isVisible());
    CHECK(pages[2]->width() == 390);
}

TEST_CASE("the tabs grow with their words and say which is in front") {
    using hermes::ui::type::setScale;
    double usual = 0;
    for (const double scale : {1.0, 1.6}) {
        setScale(scale);
        hermes::proof::ProofWindow window;
        window.resize(320, 640);
        std::vector<QQuickItem*> pages;
        for (const char* name : {"Today", "Run", "History", "Friends"}) {
            pages.push_back(new QQuickItem);
            window.addTab(name, hermes::gym::Sign::Day, pages.back());
        }
        window.contentItem()->setSize(window.size());
        CHECK(clashes(window.contentItem()).join("; ").toStdString() == "");
        if (scale > 1) CHECK(pages[0]->height() < usual);
        usual = pages[0]->height();
        const Reader reader(window);
        CHECK(reader.names() == QStringList{"Today", "Run", "History", "Friends"});
        REQUIRE(reader.act("History"));
        CHECK(window.shown() == 2);
        CHECK(reader.find("History")->state().selected);
        CHECK_FALSE(reader.find("Today")->state().selected);
    }
    setScale(1);
}
