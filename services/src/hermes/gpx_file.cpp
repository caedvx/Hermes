// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gpx_file.hpp"

#include <QDateTime>
#include <QTimeZone>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hermes {

namespace {

const QString GPX = QStringLiteral("http://www.topografix.com/GPX/1/1");
const QString OWN = QStringLiteral("https://github.com/caedvx/Hermes/gpx/1");
constexpr qsizetype LONGEST_TITLE = 200;
constexpr qsizetype LONGEST_NOTE = 10'000;

/// Without its prefix, since not every program declares the ones it uses.
QStringView nameOf(const QXmlStreamReader& xml) {
    const QStringView name = xml.qualifiedName();
    return name.sliced(name.lastIndexOf(u':') + 1);
}

QString text(QXmlStreamReader& xml) { return xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed(); }

std::optional<double> number(const QString& text) {
    bool fine = false;
    const double value = text.toDouble(&fine);
    return fine ? std::optional(value) : std::nullopt;
}

/// Nothing below 0 is a time.
std::int64_t timeOf(const QString& text) {
    QDateTime time = QDateTime::fromString(text, Qt::ISODateWithMs);
    if (!time.isValid()) return -1;
    if (time.timeSpec() == Qt::LocalTime) time.setTimeZone(QTimeZone::UTC);
    return time.toMSecsSinceEpoch();
}

std::optional<Sport> sportOf(const QString& type) {
    // Strava writes numbers.
    if (type == u"1") return Sport::Ride;
    if (type == u"4") return Sport::Hike;
    if (type == u"9") return Sport::Run;
    if (type == u"10") return Sport::Walk;
    const auto has = [&](const char* part) { return type.contains(QLatin1StringView(part), Qt::CaseInsensitive); };
    if (has("run") || has("jog")) return Sport::Run;
    if (has("cycl") || has("bik") || has("ride")) return Sport::Ride;
    if (has("hik") || has("trek")) return Sport::Hike;
    if (has("walk")) return Sport::Walk;
    return std::nullopt;
}

QString typeOf(Sport sport) {
    switch (sport) {
        case Sport::Run: return QStringLiteral("running");
        case Sport::Ride: return QStringLiteral("cycling");
        case Sport::Walk: return QStringLiteral("walking");
        case Sport::Hike: return QStringLiteral("hiking");
    }
    return {};
}

Fix readPoint(QXmlStreamReader& xml) {
    const auto where = [&](const char* name) {
        return number(xml.attributes().value(QLatin1StringView(name)).toString()).value_or(std::nan(""));
    };
    Fix fix{.timeMs = -1, .lat = where("lat"), .lon = where("lon")};
    for (int depth = 1; depth > 0 && !xml.atEnd();) {
        xml.readNext();
        if (xml.isEndElement()) --depth;
        if (!xml.isStartElement()) continue;
        const QStringView name = nameOf(xml);
        if (name == u"time") fix.timeMs = timeOf(text(xml));
        else if (name == u"ele") fix.altitude = number(text(xml));
        else if (name == u"speed") fix.speed = number(text(xml));
        else if (name == u"accuracy") fix.accuracy = number(text(xml)).value_or(0);
        else ++depth;
    }
    return fix;
}

ImportedTrack readTrack(QXmlStreamReader& xml) {
    ImportedTrack track;
    bool afterBreak = false;
    while (xml.readNextStartElement()) {
        const QStringView name = nameOf(xml);
        if (name == u"name") track.title = text(xml).left(LONGEST_TITLE);
        else if (name == u"desc") track.note = text(xml).left(LONGEST_NOTE);
        else if (name == u"type") track.sport = sportOf(text(xml));
        else if (name == u"trkseg") {
            afterBreak = true;
            while (xml.readNextStartElement()) {
                if (nameOf(xml) != u"trkpt") xml.skipCurrentElement();
                else if (track.add(readPoint(xml), afterBreak)) afterBreak = false;
            }
        } else xml.skipCurrentElement();
    }
    return track;
}

/// XML has no place for most control characters, not even escaped.
QString writable(const QString& text) {
    QString clean;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c.isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate()) {
            clean += c;
            clean += text[++i];
        } else if (!c.isSurrogate() && c < QChar(0xfffe) && (c >= u' ' || c == u'\n' || c == u'\t')) {
            clean += c;
        }
    }
    return clean;
}

QString written(std::int64_t timeMs) {
    return QDateTime::fromMSecsSinceEpoch(timeMs, QTimeZone::UTC).toString(timeMs % 1000 ? Qt::ISODateWithMs : Qt::ISODate);
}

QString written(double value, int digits) { return QString::number(value, 'f', digits); }

}  // namespace

std::vector<ImportedTrack> readGpx(const QByteArray& data) {
    QXmlStreamReader xml(data);
    xml.setNamespaceProcessing(false);
    if (!xml.readNextStartElement()) throw std::runtime_error("It is damaged or cut off.");
    if (nameOf(xml) == u"TrainingCenterDatabase")
        throw std::runtime_error("Hermes cannot read TCX files. Export it as GPX or FIT instead.");
    if (nameOf(xml) != u"gpx") throw std::runtime_error("It is not a GPX, FIT or zip file.");

    std::vector<ImportedTrack> tracks;
    QString title;
    QString note;
    std::int64_t start = -1;
    const auto detail = [&](QStringView name) {
        if (name == u"name") title = text(xml).left(LONGEST_TITLE);
        else if (name == u"desc") note = text(xml).left(LONGEST_NOTE);
        else if (name == u"time") start = timeOf(text(xml));
        else return false;
        return true;
    };
    while (xml.readNextStartElement()) {
        const QStringView name = nameOf(xml);
        if (name == u"trk") {
            tracks.push_back(readTrack(xml));
        } else if (name == u"metadata") {
            while (xml.readNextStartElement())
                if (!detail(nameOf(xml))) xml.skipCurrentElement();
        } else if (!detail(name)) {
            xml.skipCurrentElement();
        }
    }
    if (xml.hasError()) throw std::runtime_error("It is damaged or cut off.");
    for (ImportedTrack& track : tracks) track.startAt(start);
    if (tracks.size() == 1) {
        if (tracks[0].title.isEmpty()) tracks[0].title = title;
        if (tracks[0].note.isEmpty()) tracks[0].note = note;
    }
    return tracks;
}

QByteArray writeGpx(const Recording& recording, const std::vector<Fix>& fixes, const std::vector<Pause>& pauses) {
    const auto paused = [&](std::size_t from) {
        return from + 1 < fixes.size() && std::ranges::any_of(pauses, [&](const Pause& p) {
            return p.startMs < fixes[from + 1].timeMs && (!p.endMs || *p.endMs > fixes[from].timeMs);
        });
    };
    const auto silent = [&](std::size_t from) {
        return from + 1 < fixes.size() && fixes[from + 1].timeMs - fixes[from].timeMs > GAP_MS;
    };
    QByteArray data;
    QXmlStreamWriter xml(&data);
    xml.setAutoFormatting(true);
    xml.setAutoFormattingIndent(1);
    xml.writeStartDocument();
    xml.writeDefaultNamespace(GPX);
    xml.writeNamespace(OWN, QStringLiteral("hermes"));
    xml.writeStartElement(GPX, QStringLiteral("gpx"));
    xml.writeAttribute(QStringLiteral("version"), QStringLiteral("1.1"));
    xml.writeAttribute(QStringLiteral("creator"), QStringLiteral("Hermes"));
    xml.writeStartElement(GPX, QStringLiteral("metadata"));
    xml.writeTextElement(GPX, QStringLiteral("time"), written(recording.startMs));
    xml.writeEndElement();
    xml.writeStartElement(GPX, QStringLiteral("trk"));
    if (!recording.title.isEmpty()) xml.writeTextElement(GPX, QStringLiteral("name"), writable(recording.title));
    if (!recording.note.isEmpty()) xml.writeTextElement(GPX, QStringLiteral("desc"), writable(recording.note));
    xml.writeTextElement(GPX, QStringLiteral("type"), typeOf(recording.sport));
    xml.writeStartElement(GPX, QStringLiteral("trkseg"));
    bool before = false;
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        const bool after = paused(i);
        // Standing still inside a break would count as moving when read back.
        if (before && after) continue;
        if (before || (i > 0 && silent(i - 1))) {
            xml.writeEndElement();
            xml.writeStartElement(GPX, QStringLiteral("trkseg"));
        }
        before = after;
        const Fix& fix = fixes[i];
        xml.writeStartElement(GPX, QStringLiteral("trkpt"));
        xml.writeAttribute(QStringLiteral("lat"), written(fix.lat, 7));
        xml.writeAttribute(QStringLiteral("lon"), written(fix.lon, 7));
        if (fix.altitude) xml.writeTextElement(GPX, QStringLiteral("ele"), written(*fix.altitude, 2));
        xml.writeTextElement(GPX, QStringLiteral("time"), written(fix.timeMs));
        if (fix.accuracy > 0 || fix.speed) {
            xml.writeStartElement(GPX, QStringLiteral("extensions"));
            if (fix.accuracy > 0) xml.writeTextElement(OWN, QStringLiteral("accuracy"), written(fix.accuracy, 1));
            if (fix.speed) xml.writeTextElement(OWN, QStringLiteral("speed"), written(*fix.speed, 2));
            xml.writeEndElement();
        }
        xml.writeEndElement();
    }
    xml.writeEndDocument();
    return data;
}

}  // namespace hermes
