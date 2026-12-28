// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/map/map_style.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace hermes::map;

TEST_CASE("both map styles are complete") {
    const MapStyle which = GENERATE(MapStyle::Night, MapStyle::Day);
    QJsonParseError error;
    const QJsonObject style = QJsonDocument::fromJson(styleJson(which), &error).object();
    REQUIRE(error.error == QJsonParseError::NoError);
    CHECK(style["version"].toInt() == 8);

    const QJsonObject sources = style["sources"].toObject();
    QSet<QString> kinds;
    for (const QJsonValue layer : style["layers"].toArray()) {
        if (layer["type"] != "background") CHECK(sources.contains(layer["source"].toString()));
        kinds.insert(layer["source-layer"].toString());
    }
    for (const char* kind : {"transportation", "transportation_name", "building", "water", "park"}) {
        INFO(kind);
        CHECK(kinds.contains(QString::fromLatin1(kind)));
    }
    const QByteArray raw = styleJson(which);
    CHECK(raw.contains("\"path\""));
}

TEST_CASE("the two styles differ") { CHECK(styleJson(MapStyle::Night) != styleJson(MapStyle::Day)); }

TEST_CASE("the map follows the phone's light or dark mode") {
    CHECK(styleFor(Qt::ColorScheme::Dark) == MapStyle::Night);
    CHECK(styleFor(Qt::ColorScheme::Light) == MapStyle::Day);
    CHECK(styleFor(Qt::ColorScheme::Unknown) == MapStyle::Day);
}
