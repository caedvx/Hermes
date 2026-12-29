// SPDX-License-Identifier: AGPL-3.0-or-later
#include "look.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/gym/toggle.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/ui/controls/text_area.hpp"

#include <QFont>
#include <QQuickWindow>
#include <catch2/catch_test_macros.hpp>

using namespace hermes::gym;

TEST_CASE("an undo runs once, and a newer offer replaces the older") {
    QQuickWindow window;
    int first = 0, second = 0;
    offerUndo(window.contentItem(), "Run deleted", [&] { ++first; });
    offerUndo(window.contentItem(), "Day deleted", [&] { ++second; });
    CHECK(takeUndo());
    CHECK_FALSE(takeUndo());
    CHECK(first == 0);
    CHECK(second == 1);
}

TEST_CASE("a switch tells only of the user's own change") {
    Toggle toggle("Sound", false, nullptr);
    int told = 0;
    QObject::connect(&toggle, &Toggle::switched, [&](bool) { ++told; });
    toggle.setOn(true);
    CHECK(told == 0);
    emit toggle.clicked();
    CHECK_FALSE(toggle.on());
    CHECK(told == 1);
}

TEST_CASE("a note stops at its longest and grows with its lines") {
    hermes::ui::TextArea area("Note", 20);
    area.setWidth(200);
    area.setText(QString(50, 'a'));
    CHECK(area.text().size() == 20);
    area.setText("a");
    const double one = area.wrap(200);
    area.setText("a\nb\nc\nd\ne");
    CHECK(area.wrap(200) > one);
}

TEST_CASE("a word longer than the line breaks instead of running off the screen") {
    Paragraph words(QString(80, 'm'), QFont(), Qt::white, nullptr);
    words.wrap(200);
    CHECK(words.childItems().size() > 1);
    for (const QQuickItem* line : words.childItems()) CHECK(line->implicitWidth() <= 201);
}

TEST_CASE("small text grows with the phone's, large numbers do not, and a larger one never ends up smaller") {
    namespace type = hermes::ui::type;
    type::setScale(1.6);
    CHECK(type::sized(14) == 14 * 1.6);
    CHECK(type::sized(112) == 112);
    for (int px = 12; px < 160; ++px) CHECK(type::sized(px + 1) > type::sized(px));
    type::setScale(3);
    CHECK(type::scale() == 1.6);
    type::setScale(1);
    CHECK(type::text(17).pixelSize() == 17);
}

TEST_CASE("a row whose words are enlarged gets higher instead of cutting them") {
    Row row("Incline Dumbbell Bench Press", "3 sets, last 27.5 kg × 10, 10, 9", "2.5 kg more", nullptr);
    CHECK(row.tall(350, 66) == 66);
    atEveryScale([&](double scale, const QSizeF& size) {
        Row large("Incline Dumbbell Bench Press", "3 sets, last 27.5 kg × 10, 10, 9", "2.5 kg more", nullptr);
        large.setSize(QSizeF(size.width() - 40, large.tall(size.width() - 40, 66)));
        if (scale > 1) CHECK(clashes(&large).isEmpty());
        if (scale > 1) CHECK(large.height() > 66);
    });
}
