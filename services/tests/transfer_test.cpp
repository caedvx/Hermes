// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/transfer.hpp"

#include "hermes/gym_store.hpp"
#include "hermes/zip_file.hpp"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtEndian>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <random>

using namespace hermes;

namespace {

constexpr std::int64_t T0 = 1'700'000'000'000;
constexpr std::int64_t FIT_EPOCH_S = 631'065'600;

template <typename Number>
void put(QByteArray& to, Number number, bool big = false) {
    const Number ordered = big ? qToBigEndian(number) : qToLittleEndian(number);
    to.append(reinterpret_cast<const char*>(&ordered), sizeof ordered);
}

quint32 crc32(const QByteArray& data) {
    quint32 crc = 0xffffffff;
    for (const char c : data) {
        crc ^= static_cast<quint8>(c);
        for (int i = 0; i < 8; ++i) crc = crc >> 1 ^ (crc & 1 ? 0xedb88320 : 0);
    }
    return ~crc;
}

QByteArray gzip(const QByteArray& data) {
    QByteArray out = QByteArray::fromHex("1f8b0800000000000003");
    out += qCompress(data).sliced(6).chopped(4);
    put<quint32>(out, crc32(data));
    put<quint32>(out, static_cast<quint32>(data.size()));
    return out;
}

/// A zip of one entry as it is, with whatever sizes and method the test claims.
QByteArray rawZip(const QByteArray& name, const QByteArray& data, quint32 size, quint32 crc, quint16 method = 0, quint16 flags = 0) {
    QByteArray shared;
    put<quint16>(shared, 20);
    put<quint16>(shared, flags);
    put<quint16>(shared, method);
    put<quint32>(shared, 0);
    put<quint32>(shared, crc);
    put<quint32>(shared, static_cast<quint32>(data.size()));
    put<quint32>(shared, size);
    put<quint16>(shared, static_cast<quint16>(name.size()));
    put<quint16>(shared, 0);
    QByteArray zip = "PK\3\4" + shared + name + data;
    const auto listAt = static_cast<quint32>(zip.size());
    const QByteArray listed = QByteArray("PK\1\2\24\0", 6) + shared + QByteArray(14, '\0') + name;
    zip += listed;
    zip += QByteArray("PK\5\6\0\0\0\0\1\0\1\0", 12);
    put<quint32>(zip, static_cast<quint32>(listed.size()));
    put<quint32>(zip, listAt);
    put<quint16>(zip, 0);
    return zip;
}

QByteArray zipOf(const std::vector<std::pair<QString, QByteArray>>& files) {
    QBuffer buffer;
    buffer.open(QIODevice::ReadWrite);
    ZipWriter zip(buffer);
    for (const auto& [name, data] : files) zip.add(name, data, QDateTime::fromMSecsSinceEpoch(T0));
    zip.finish();
    return buffer.data();
}

QByteArray point(int i, std::int64_t ms, const char* more = "") {
    return QStringLiteral("<trkpt lat=\"0.0%1\" lon=\"0.05\"><ele>12.5</ele><time>%2</time>%3</trkpt>")
        .arg(i, 5, 10, QLatin1Char('0'))
        .arg(QDateTime::fromMSecsSinceEpoch(T0 + ms, QTimeZone::UTC).toString(Qt::ISODateWithMs), QLatin1StringView(more))
        .toUtf8();
}

/// North at about 1.1 m for each step of 1 in `each`, a point a second.
QByteArray points(int from, int count, int each = 3) {
    QByteArray all;
    for (int i = from; i < from + count; ++i) all += point(i * each, i * 1000);
    return all;
}

QByteArray gpx(const QByteArray& inTrack, const QByteArray& before = {}) {
    return "<?xml version=\"1.0\"?><gpx version=\"1.1\" xmlns=\"http://www.topografix.com/GPX/1/1\">" + before + "<trk>" + inTrack + "</trk></gpx>";
}

QByteArray simple(const QByteArray& type = "running") {
    return gpx("<name>Out at sea</name><type>" + type + "</type><trkseg>" + points(0, 60) + "</trkseg>");
}

quint16 fitSum(const QByteArray& data) {
    quint16 crc = 0;
    for (const char c : data) {
        crc ^= static_cast<quint8>(c);
        for (int i = 0; i < 8; ++i) crc = static_cast<quint16>(crc >> 1 ^ (crc & 1 ? 0xa001 : 0));
    }
    return crc;
}

struct Fit {
    bool big = false;
    QByteArray body = {};

    static quint32 seconds(int s) { return static_cast<quint32>(T0 / 1000 - FIT_EPOCH_S + s); }
    static qint32 semicircles(double degrees) { return static_cast<qint32>(degrees / 180 * 2147483648.0); }

    void define(int local, quint16 message, std::initializer_list<std::array<int, 3>> fields, QByteArray developer = {}) {
        body += static_cast<char>(0x40 | (developer.isEmpty() ? 0 : 0x20) | local);
        body += '\0';
        body += static_cast<char>(big);
        put<quint16>(body, message, big);
        body += static_cast<char>(fields.size());
        for (const auto& field : fields)
            for (const int part : field) body += static_cast<char>(part);
        if (!developer.isEmpty()) body += static_cast<char>(developer.size() / 3) + developer;
    }
    void start(int fileType = 4) {
        define(0, 0, {{0, 1, 0}});
        body += '\0';
        body += static_cast<char>(fileType);
        define(1, 20, {{253, 4, 0x86}, {0, 4, 0x85}, {1, 4, 0x85}, {2, 2, 0x84}, {6, 2, 0x84}});
        define(2, 21, {{253, 4, 0x86}, {0, 1, 0}, {1, 1, 0}});
        define(3, 18, {{253, 4, 0x86}, {2, 4, 0x86}, {5, 1, 0}});
    }
    void record(int s, double lat, quint16 altitude = (100 + 500) * 5) {
        body += '\1';
        put<quint32>(body, seconds(s), big);
        put<qint32>(body, semicircles(lat), big);
        put<qint32>(body, semicircles(0.05), big);
        put<quint16>(body, altitude, big);
        put<quint16>(body, 3000, big);
    }
    void records(int from, int count) {
        for (int i = from; i < from + count; ++i) record(i, 0.03 + i * 0.00003);
    }
    void timer(int s, int type) {
        body += '\2';
        put<quint32>(body, seconds(s), big);
        body += '\0';
        body += static_cast<char>(type);
    }
    void session(int s, int start, int sport) {
        body += '\3';
        put<quint32>(body, seconds(s), big);
        put<quint32>(body, seconds(start), big);
        body += static_cast<char>(sport);
    }
    QByteArray file() const {
        QByteArray all;
        all += '\16';
        all += '\20';
        put<quint16>(all, 2132);
        put<quint32>(all, static_cast<quint32>(body.size()));
        all += ".FIT";
        put<quint16>(all, fitSum(all));
        all += body;
        put<quint16>(all, fitSum(all));
        return all;
    }
};

QByteArray simpleFit(int sport = 1, bool big = false) {
    Fit fit{.big = big};
    fit.start();
    fit.timer(0, 0);
    fit.records(0, 60);
    fit.timer(59, 4);
    fit.session(60, 0, sport);
    return fit.file();
}

struct Place {
    QTemporaryDir dir;
    FixStore store{dir.filePath("runs.db")};

    QString put(const QString& name, const QByteArray& data) const {
        QFile file(dir.filePath(name));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(data);
        return file.fileName();
    }
    ImportReport import(const QString& name, const QByteArray& data) { return importFiles(store, {put(name, data)}); }
    Recording only() const {
        const auto all = store.finished();
        REQUIRE(all.size() == 1);
        return all[0];
    }
};

void check(const ImportReport& report, int added, int known, const QStringList& failed = {}) {
    CHECK(report.added == added);
    CHECK(report.known == known);
    CHECK(report.failed == failed);
}

}  // namespace

TEST_CASE("a GPX file becomes a finished recording") {
    Place here;
    check(here.import("a.gpx", gpx("<name>Out &amp; back</name><desc>Calm\nwater</desc><type>running</type><trkseg>" + points(0, 60) + "</trkseg>")), 1, 0);
    const Recording run = here.only();
    CHECK(run.startMs == T0);
    CHECK(run.sport == Sport::Run);
    CHECK(run.title == "Out & back");
    CHECK(run.note == "Calm\nwater");
    CHECK(run.imported);
    CHECK_FALSE(run.autoPause);
    const auto fixes = here.store.fixes(run.id);
    REQUIRE(fixes.size() == 60);
    CHECK(fixes[1].timeMs == T0 + 1000);
    CHECK(fixes[1].lat == Catch::Approx(0.000003).margin(1e-9));
    CHECK(fixes[1].altitude == 12.5);
    CHECK(here.store.pauses(run.id).empty());
    CHECK_FALSE(here.store.unfinished());
}

TEST_CASE("a break between segments is a pause, unless it is only a moment") {
    Place here;
    check(here.import("a.gpx", gpx("<type>running</type><trkseg>" + points(0, 10) + "</trkseg><trkseg>" + points(11, 10) +
                                   "</trkseg><trkseg></trkseg><trkseg>" + points(80, 10) + "</trkseg>")), 1, 0);
    CHECK(here.store.pauses(here.only().id) == std::vector{Pause{.startMs = T0 + 20'000, .endMs = T0 + 80'000}});
}

TEST_CASE("GPX 1.0, unknown prefixes, time zones and points outside a track are understood") {
    Place here;
    const QByteArray file = "\xef\xbb\xbf<gpx version='1.0' xmlns='http://www.topografix.com/GPX/1/0'><name>Old one</name><wpt lat='1' lon='1'/>"
                            "<trk><trkseg>"
                            "<trkpt lat='0.01' lon='0.05'><time>2023-11-14T23:13:20+01:00</time><speed>2.5</speed></trkpt>"
                            "<trkpt lat='0.01003' lon='0.05'><time>2023-11-14T22:13:21.25Z</time><extensions><x:more><x:speed>3.5</x:speed><x:hr>150</x:hr></x:more></extensions></trkpt>"
                            "<trkpt lat='0.01006' lon='0.05'><time>2023-11-14T22:13:22</time></trkpt>"
                            "</trkseg></trk></gpx>";
    check(here.import("a.gpx", file), 1, 0);
    const Recording run = here.only();
    CHECK(run.title == "Old one");
    const auto fixes = here.store.fixes(run.id);
    REQUIRE(fixes.size() == 3);
    CHECK(fixes[0].timeMs == T0);
    CHECK(fixes[0].speed == 2.5);
    CHECK(fixes[1].timeMs == T0 + 1250);
    CHECK(fixes[1].speed == 3.5);
    CHECK(fixes[2].timeMs == T0 + 2000);
}

TEST_CASE("sports are recognised by name, by Strava's numbers, or else by speed") {
    const auto sportOf = [](const QByteArray& file) {
        Place here;
        check(here.import("a.gpx", file), 1, 0);
        return here.only().sport;
    };
    CHECK(sportOf(simple("trail_running")) == Sport::Run);
    CHECK(sportOf(simple("Cycling")) == Sport::Ride);
    CHECK(sportOf(simple("mountain_biking")) == Sport::Ride);
    CHECK(sportOf(simple("walking")) == Sport::Walk);
    CHECK(sportOf(simple("hiking")) == Sport::Hike);
    CHECK(sportOf(simple("9")) == Sport::Run);
    CHECK(sportOf(simple("1")) == Sport::Ride);
    CHECK(sportOf(simple("10")) == Sport::Walk);
    CHECK(sportOf(simple("4")) == Sport::Hike);
    CHECK(sportOf(simple("kite")) == Sport::Walk);
    CHECK(sportOf(gpx("<trkseg>" + points(0, 30, 80) + "</trkseg>")) == Sport::Ride);
    CHECK(sportOf(gpx("<trkseg>" + points(0, 30, 12) + "</trkseg>")) == Sport::Walk);
    CHECK(sportOf(gpx("<trkseg>" + points(0, 30, 30) + "</trkseg>")) == Sport::Run);
}

TEST_CASE("fixes without a time, out of range or going back are dropped") {
    Place here;
    const QByteArray bad = "<trkpt lat='0.1' lon='0.1'/><trkpt lat='0.1' lon='0.1'><time>soon</time></trkpt>"
                           "<trkpt lat='91' lon='0.1'><time>2023-11-14T22:13:25Z</time></trkpt>"
                           "<trkpt lat='nan' lon='0.1'><time>2023-11-14T22:13:25Z</time></trkpt>"
                           "<trkpt lat='0.1'><time>2023-11-14T22:13:25Z</time></trkpt>"
                           "<trkpt lat='0.1' lon='0.1'><time>2999-01-01T00:00:00Z</time></trkpt>";
    check(here.import("a.gpx", gpx("<trkseg>" + points(0, 5) + bad + points(2, 1) + points(5, 5) + "</trkseg>")), 1, 0);
    const auto fixes = here.store.fixes(here.only().id);
    REQUIRE(fixes.size() == 10);
    for (std::size_t i = 0; i < 10; ++i) CHECK(fixes[i].timeMs == T0 + static_cast<std::int64_t>(i) * 1000);
}

TEST_CASE("several tracks in one GPX file are several recordings") {
    Place here;
    check(here.import("a.gpx", gpx("<name>One</name><trkseg>" + points(0, 60) + "</trkseg></trk><trk><name>None</name></trk><trk><name>Two</name><trkseg>" +
                                   points(9000, 60) + "</trkseg>")), 2, 0);
    CHECK(here.store.finished()[0].title == "Two");
    CHECK(here.store.finished()[1].title == "One");
}

TEST_CASE("a bad file is named with its reason and does not stop the rest") {
    Place here;
    const QByteArray good = simple();
    const ImportReport report = importFiles(here.store, {
        here.dir.filePath("missing.gpx"),
        here.put("empty.gpx", {}),
        here.put("text.gpx", "Dear diary"),
        here.put("page.gpx", "<html><body/></html>"),
        here.put("cut.gpx", good.first(good.size() / 2)),
        here.put("route.gpx", gpx("<trkseg><trkpt lat='0' lon='0'/><trkpt lat='0' lon='0.1'/></trkseg>")),
        here.put("one.gpx", gpx("<trkseg>" + points(0, 1) + "</trkseg>")),
        here.put("watch.tcx", "  <TrainingCenterDatabase/>"),
        here.put("cut.fit", simpleFit().chopped(40)),
        here.put("good.gpx", good)});
    check(report, 1, 0,
          {"missing.gpx: It could not be opened.", "empty.gpx: It is empty.", "text.gpx: It is not a GPX, FIT or zip file.",
           "page.gpx: It is not a GPX, FIT or zip file.", "cut.gpx: It is damaged or cut off.",
           "route.gpx: It has no route with times in it.", "one.gpx: It has no route with times in it.",
           "watch.tcx: Hermes cannot read TCX files. Export it as GPX or FIT instead.", "cut.fit: It is damaged or cut off."});
    CHECK(here.only().title == "Out at sea");
}

TEST_CASE("what is here already is known, also twice in one batch and from another tracker") {
    Place here;
    const QString file = here.put("a.gpx", simple());
    check(importFiles(here.store, {file, file, here.put("b.fit", simpleFit())}), 1, 2);
    check(importFiles(here.store, {file}), 0, 1);
    check(here.import("ride.gpx", simple("cycling")), 1, 0);
    check(here.import("longer.gpx", gpx("<type>running</type><trkseg>" + points(0, 90) + "</trkseg>")), 1, 0);
    check(here.import("later.gpx", gpx("<type>running</type><trkseg>" + points(30, 60) + "</trkseg>")), 1, 0);
}

TEST_CASE("a run recorded here is known by its first position, long after the button") {
    Place here;
    std::vector<Fix> fixes = syntheticTrack(60, 1000);
    for (Fix& fix : fixes) fix.timeMs += T0;
    here.store.add({.startMs = T0 - 90'000, .sport = Sport::Run}, fixes);
    check(here.import("a.gpx", simple()), 0, 1);
}

TEST_CASE("a FIT activity is read in both byte orders") {
    for (const bool big : {false, true}) {
        Place here;
        check(here.import("a.fit", simpleFit(2, big)), 1, 0);
        const Recording ride = here.only();
        CHECK(ride.sport == Sport::Ride);
        CHECK(ride.startMs == T0);
        CHECK(ride.imported);
        const auto fixes = here.store.fixes(ride.id);
        REQUIRE(fixes.size() == 60);
        CHECK(fixes[10].timeMs == T0 + 10'000);
        CHECK(fixes[10].lat == Catch::Approx(0.0303).margin(1e-6));
        CHECK(fixes[10].lon == Catch::Approx(0.05).margin(1e-6));
        CHECK(fixes[10].altitude == Catch::Approx(100));
        CHECK(fixes[10].speed == Catch::Approx(3));
    }
}

TEST_CASE("stopping the watch is a pause, with nothing it recorded meanwhile") {
    Place here;
    Fit fit;
    fit.start();
    fit.timer(0, 0);
    fit.records(0, 20);
    fit.timer(19, 4);
    fit.records(25, 10);
    fit.timer(60, 0);
    fit.records(60, 20);
    fit.timer(79, 4);
    fit.timer(79, 9);
    fit.session(80, 0, 17);
    check(here.import("a.fit", fit.file()), 1, 0);
    const Recording hike = here.only();
    CHECK(hike.sport == Sport::Hike);
    CHECK(here.store.fixes(hike.id).size() == 40);
    CHECK(here.store.pauses(hike.id) == std::vector{Pause{.startMs = T0 + 19'000, .endMs = T0 + 60'000}});
}

TEST_CASE("fixes after a stop without a new start are kept") {
    Place here;
    Fit fit;
    fit.start();
    fit.records(0, 20);
    fit.timer(19, 1);
    fit.records(20, 20);
    check(here.import("a.fit", fit.file()), 1, 0);
    CHECK(here.store.fixes(here.only().id).size() == 40);
}

TEST_CASE("compressed times, developer fields, precise height and missing values in FIT") {
    Place here;
    Fit fit;
    fit.start();
    fit.record(0, 0.03, 0xffff);
    fit.define(1, 20, {{0, 4, 0x85}, {1, 4, 0x85}, {78, 4, 0x86}}, QByteArray("\0\3\0", 3));
    const quint32 begin = Fit::seconds(0);
    for (quint32 i = 1; i <= 70; ++i) {
        fit.body += static_cast<char>(0x80 | 1 << 5 | ((begin + i) & 31));
        put<qint32>(fit.body, i == 5 ? 0x7fffffff : Fit::semicircles(0.03 + i * 0.00003));
        put<qint32>(fit.body, Fit::semicircles(0.05));
        put<quint32>(fit.body, (250 + 500) * 5);
        fit.body += "dev";
    }
    check(here.import("a.fit", fit.file()), 1, 0);
    const auto fixes = here.store.fixes(here.only().id);
    REQUIRE(fixes.size() == 70);
    CHECK_FALSE(fixes[0].altitude);
    CHECK(fixes[1].altitude == Catch::Approx(250));
    CHECK(fixes[5].timeMs == T0 + 6000);
    CHECK(fixes.back().timeMs == T0 + 70'000);
}

TEST_CASE("each part of a race in one FIT file is its own recording") {
    Place here;
    Fit fit;
    fit.start();
    fit.records(0, 200);
    fit.session(200, 0, 2);
    fit.session(200, 100, 3);
    fit.session(200, 120, 1);
    check(here.import("race.fit", fit.file()), 2, 0);
    const auto all = here.store.finished();
    CHECK(all[0].sport == Sport::Run);
    CHECK(all[0].startMs == T0 + 120'000);
    CHECK(all[1].sport == Sport::Ride);
    CHECK(here.store.fixes(all[1].id).size() == 100);
}

TEST_CASE("a FIT course and one with a wrong checksum are refused") {
    Place here;
    Fit course;
    course.start(6);
    course.records(0, 20);
    check(here.import("course.fit", course.file()), 0, 0, {"course.fit: It holds no recorded activity."});
    QByteArray wrong = simpleFit();
    wrong[200] = static_cast<char>(wrong[200] ^ 1);
    check(here.import("wrong.fit", wrong), 0, 0, {"wrong.fit: It is damaged or cut off."});
}

TEST_CASE("gzipped files and zips of everything are read") {
    Place here;
    check(here.import("a.gpx.gz", gzip(simple())), 1, 0);
    check(here.import("b.fit.gz", gzip(simpleFit())), 0, 1);
    const QByteArray other = gpx("<type>walking</type><trkseg>" + points(5000, 60) + "</trkseg>");
    check(here.import("export.zip", zipOf({{"activities/1.gpx.gz", gzip(simple("cycling"))},
                                           {"activities/2.FIT.GZ", gzip(simpleFit(17))},
                                           {"../../etc/3.gpx", other},
                                           {"activities/4.gpx", "<gpx>"},
                                           {"activities/", {}},
                                           {"__MACOSX/activities/._3.gpx", "x"},
                                           {"activities.csv", "a,b"},
                                           {"more.zip", "PK"}})),
          3, 0, {"4.gpx: It is damaged or cut off.", "more.zip: Hermes does not open a zip inside a zip."});
    CHECK_FALSE(QFile::exists(here.dir.filePath("3.gpx")));
    check(here.import("photos.zip", zipOf({{"a.jpg", "x"}})), 0, 0, {"photos.zip: There are no GPX or FIT files in it."});
    check(here.import("none.zip", zipOf({})), 0, 0, {"none.zip: There are no GPX or FIT files in it."});
}

TEST_CASE("a stored entry is read, and one that does not match its description is not") {
    Place here;
    const QByteArray file = simple();
    const auto size = static_cast<quint32>(file.size());
    check(here.import("a.zip", rawZip("a.gpx", file, size, crc32(file))), 1, 0);
    check(here.import("b.zip", rawZip("b.gpx", file, size, crc32(file) + 1)), 0, 0, {"b.gpx: It is damaged or cut off."});
    check(here.import("c.zip", rawZip("c.gpx", file, 4'000'000'000, crc32(file))), 0, 0, {"c.gpx: It is larger than 200 MB."});
    check(here.import("d.zip", rawZip("d.gpx", file, size, crc32(file), 12)), 0, 0, {"d.gpx: It is packed in a way Hermes cannot open."});
    check(here.import("e.zip", rawZip("e.gpx", file, size, crc32(file), 0, 1)), 0, 0, {"e.gpx: It is locked with a password."});
}

TEST_CASE("a small file that unpacks to an enormous one is refused") {
    Place here;
    const QByteArray packed = qCompress(QByteArray(201'000'000, ' '), 1).sliced(6).chopped(4);
    check(here.import("bomb.zip", rawZip("bomb.gpx", packed, 1000, 0, 8)), 0, 0, {"bomb.gpx: It is larger than 200 MB."});
    check(here.import("bomb.gpx.gz", QByteArray::fromHex("1f8b0800000000000003") + packed), 0, 0, {"bomb.gpx.gz: It is larger than 200 MB."});

    QByteArray shared = zipOf({{"a.gpx", simple()}, {"b.gpx", simple("walking")}});
    const qsizetype second = shared.lastIndexOf("PK\1\2");
    qToLittleEndian<quint32>(0, shared.data() + second + 42);
    check(here.import("shared.zip", shared), 0, 0, {"shared.zip: It is damaged or cut off."});
}

TEST_CASE("damaged files of every kind fail quietly and leave nothing behind") {
    Place here;
    std::mt19937 random(7);
    const auto below = [&](qsizetype n) { return static_cast<qsizetype>(random() % static_cast<unsigned>(n)); };
    const QByteArray fit = simpleFit();
    const std::vector<QByteArray> whole{simple(), fit, gzip(simple()), zipOf({{"a.gpx", simple()}, {"b.fit", fit}}),
                                        rawZip("a.gpx", simple(), static_cast<quint32>(simple().size()), crc32(simple()))};
    const auto tryIt = [&](const QByteArray& data) {
        const std::size_t before = here.store.finished().size();
        const ImportReport report = here.import("x.bin", data);
        CHECK(report.added + report.known + report.failed.size() > 0);
        CHECK(here.store.finished().size() == before + static_cast<std::size_t>(report.added));
        CHECK_FALSE(here.store.unfinished());
        for (const QString& line : report.failed) CHECK(line.size() < 200);
    };
    for (int round = 0; round < 60; ++round) {
        for (const QByteArray& file : whole) {
            tryIt(file.first(below(file.size())));
            QByteArray flipped = file;
            for (int i = 0; i < 1 + round % 4; ++i) {
                const qsizetype at = below(file.size());
                flipped[at] = static_cast<char>(flipped[at] ^ 1 << below(8));
            }
            tryIt(flipped);
        }
        // With a right checksum, so that the decoder itself gets to see it.
        Fit odd;
        odd.body = fit.sliced(14, fit.size() - 16);
        for (int i = 0; i < 1 + round % 5; ++i) odd.body[below(odd.body.size())] = static_cast<char>(random());
        tryIt(odd.file());
        odd.body.clear();
        for (qsizetype i = below(400); i >= 0; --i) odd.body += static_cast<char>(random());
        tryIt(odd.file());
        tryIt("PK\3\4" + odd.body);
        tryIt("\x1f\x8b\x08" + odd.body);
        tryIt("<gpx>" + odd.body);
        tryIt(odd.body);
    }
}

TEST_CASE("an exported recording comes back the same") {
    Place here;
    std::vector<Fix> fixes = syntheticTrack(300, 1000);
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        fixes[i].timeMs += T0 + (i >= 100 ? 60'000 : 0) + (i == 7 ? 250 : 0);
        fixes[i].altitude = 10 + 0.25 * static_cast<double>(i % 40);
    }
    fixes[9].altitude.reset();
    fixes[50].accuracy = 80;
    const std::vector<Pause> pauses{{.startMs = fixes[99].timeMs, .endMs = fixes[100].timeMs}};
    const std::int64_t id = here.store.add({.startMs = T0 - 20'000, .sport = Sport::Run,
                                            .title = QStringLiteral("Sea <loop> & \U0001F30A"),
                                            .note = QStringLiteral("First line\nsecond\x01 \"line\"")}, fixes, pauses);
    const QString path = here.dir.filePath("run.gpx");
    exportGpx(here.store, *here.store.recording(id), path);

    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QByteArray text = file.readAll();
    CHECK(text.count("<trkseg>") == 2);
    CHECK(text.count("T22:13:27.250Z</time>") == 1);
    CHECK(text.contains("T22:13:28Z</time>"));

    check(importFiles(here.store, {path}), 0, 1);
    FixStore fresh(here.dir.filePath("fresh.db"));
    check(importFiles(fresh, {path}), 1, 0);
    const Recording back = fresh.finished().at(0);
    CHECK(back.startMs == T0 - 20'000);
    CHECK(back.sport == Sport::Run);
    CHECK(back.title == QStringLiteral("Sea <loop> & \U0001F30A"));
    CHECK(back.note == "First line\nsecond \"line\"");
    CHECK(fresh.pauses(back.id) == pauses);
    const auto again = fresh.fixes(back.id);
    REQUIRE(again.size() == fixes.size());
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        CHECK(again[i].timeMs == fixes[i].timeMs);
        CHECK(metersBetween(again[i], fixes[i]) < 0.02);
        CHECK(again[i].altitude == fixes[i].altitude);
        CHECK(again[i].accuracy == fixes[i].accuracy);
        CHECK(again[i].speed == fixes[i].speed);
    }
    CHECK(fresh.summary(back.id).meters == Catch::Approx(here.store.summary(id).meters).margin(1));
    CHECK(fresh.summary(back.id).movingMs == here.store.summary(id).movingMs);
}

TEST_CASE("standing still during a pause does not count when an export is read back") {
    Place here;
    std::vector<Fix> fixes = syntheticTrack(120, 1000);
    for (Fix& fix : fixes) fix.timeMs += T0;
    const std::vector<Pause> pauses{{.startMs = T0 + 30'000, .endMs = T0 + 70'000}};
    const std::int64_t id = here.store.add({.startMs = T0, .sport = Sport::Walk}, fixes, pauses);
    const QString path = here.dir.filePath("walk.gpx");
    exportGpx(here.store, *here.store.recording(id), path);
    FixStore fresh(here.dir.filePath("fresh.db"));
    check(importFiles(fresh, {path}), 1, 0);
    CHECK(fresh.pauses(fresh.finished()[0].id) == pauses);
    CHECK(fresh.summary(fresh.finished()[0].id).movingMs == here.store.summary(id).movingMs);
    check(importFiles(here.store, {path}), 0, 1);
}

TEST_CASE("a run that paused by itself is known again after export") {
    Place here;
    std::vector<Fix> fixes = syntheticTrack(200, 1000);
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        fixes[i].timeMs += T0;
        if (i > 60 && i < 130) {
            fixes[i].lat = fixes[60].lat;
            fixes[i].lon = fixes[60].lon;
            fixes[i].speed = 0;
        }
    }
    for (std::size_t i = 130; i < fixes.size(); ++i) {
        fixes[i].lat = fixes[60].lat + static_cast<double>(i - 129) * 0.00003;
        fixes[i].lon = fixes[60].lon;
    }
    const std::int64_t id = here.store.add({.startMs = T0, .sport = Sport::Run, .autoPause = true}, fixes);
    const QString path = here.dir.filePath("run.gpx");
    exportGpx(here.store, *here.store.recording(id), path);
    check(importFiles(here.store, {path}), 0, 1);
    FixStore fresh(here.dir.filePath("fresh.db"));
    check(importFiles(fresh, {path}), 1, 0);
    CHECK(std::abs(fresh.summary(fresh.finished()[0].id).movingMs - here.store.summary(id).movingMs) <= 3000);
}

TEST_CASE("everything goes into one zip that can be read back") {
    Place here;
    GymStore gym(here.dir.filePath("gym.db"));
    std::vector<Fix> fixes = syntheticTrack(60, 1000);
    for (Fix& fix : fixes) fix.timeMs += T0;
    here.store.add({.startMs = T0, .sport = Sport::Run, .title = "First"}, fixes);
    here.store.add({.startMs = T0 + 20'000, .sport = Sport::Run, .title = "Same minute"}, std::vector(fixes.begin() + 20, fixes.end()));
    here.store.add({.startMs = T0 + 1, .sport = Sport::Ride}, {});
    const std::int64_t workout = gym.addWorkout("Sea day");
    const std::int64_t bench = gym.addExercise(workout, "Barbell Bench Press");
    const std::int64_t own = gym.addExercise(workout, "Boat pull");
    gym.setMuscles(own, {Muscle::Lats});
    gym.save("2026-01-05", bench, 1, {.grams = 60'500, .reps = 8}, T0);
    gym.save("2026-01-05", own, 1, {.reps = 12}, T0 + 60'000);
    gym.save("2026-01-07", bench, 1, {.grams = 62'500, .reps = 5}, T0 + 172'800'000);
    gym.setDetails("2026-01-05", "Good day", "Slept well");

    const QString path = here.dir.filePath("all.zip");
    exportAll(here.store, gym, path);
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const ZipReader zip(file);
    REQUIRE(zip.entries().size() == 3);
    const QString day = QDateTime::fromMSecsSinceEpoch(T0).toString(u"yyyy-MM-dd HHmm");
    CHECK(zip.entries()[0].name == "runs/" + day + " run.gpx");
    CHECK(zip.entries()[1].name == "runs/" + day + " run 2.gpx");
    REQUIRE(zip.entries()[2].name == "hermes.json");

    const QJsonObject all = QJsonDocument::fromJson(zip.read(zip.entries()[2])).object();
    CHECK(all["format"] == "hermes");
    CHECK(all["version"] == 1);
    const QJsonArray recordings = all["recordings"].toArray();
    REQUIRE(recordings.size() == 3);
    const QJsonObject first = recordings[2].toObject();
    CHECK(first["title"] == "First");
    CHECK(first["sport"] == "run");
    CHECK(first["start"] == "2023-11-14T22:13:20.000Z");
    CHECK(first["file"] == zip.entries()[1].name);
    CHECK(first["movingMs"] == 59'000);
    CHECK(first["meters"].toDouble() > 100);
    CHECK(recordings[1].toObject()["file"].isNull());

    const auto named = [&](const char* list, const char* name) {
        for (const QJsonValue& each : all[QLatin1StringView(list)].toArray())
            if (each["name"] == name) return each.toObject();
        return QJsonObject();
    };
    const QJsonObject push = named("workouts", "Sea day");
    CHECK(push["exercises"].toArray().at(1).toObject()["name"] == "Boat pull");
    CHECK(push["exercises"].toArray().at(1).toObject()["sets"] == 4);
    CHECK(named("exercises", "Barbell Bench Press")["own"] == false);
    CHECK(named("exercises", "Barbell Bench Press")["kind"] == "weighted");
    CHECK(named("exercises", "Boat pull")["own"] == true);
    CHECK(named("exercises", "Boat pull")["muscles"].toArray() == QJsonArray{"Lats"});
    const QJsonArray days = all["days"].toArray();
    REQUIRE(days.size() == 2);
    const QJsonObject older = days[1].toObject();
    CHECK(older["day"] == "2026-01-05");
    CHECK(older["title"] == "Good day");
    CHECK(older["note"] == "Slept well");
    CHECK(older["started"] == "2023-11-14T22:13:20.000Z");
    CHECK(older["exercises"].toArray().at(0).toObject()["sets"].toArray().at(0).toObject() ==
          QJsonObject{{"grams", 60'500}, {"reps", 8}, {"seconds", QJsonValue()}, {"kind", "normal"}});

    check(importFiles(here.store, {path}), 0, 2);
    FixStore fresh(here.dir.filePath("fresh.db"));
    check(importFiles(fresh, {path}), 2, 0);
}

TEST_CASE("nothing recorded still makes a zip") {
    Place here;
    GymStore gym(here.dir.filePath("gym.db"));
    exportAll(here.store, gym, here.dir.filePath("all.zip"));
    check(importFiles(here.store, {here.dir.filePath("all.zip")}), 0, 0, {"all.zip: There are no GPX or FIT files in it."});
}

TEST_CASE("an export that cannot be written says so and leaves the old file alone") {
    Place here;
    GymStore gym(here.dir.filePath("gym.db"));
    std::vector<Fix> fixes = syntheticTrack(60, 1000);
    const std::int64_t id = here.store.add({.startMs = 0}, fixes);
    CHECK_THROWS_AS(exportGpx(here.store, *here.store.recording(id), "/nonexistent/a.gpx"), std::runtime_error);
    CHECK_THROWS_AS(exportAll(here.store, gym, "/nonexistent/a.zip"), std::runtime_error);
    const QString old = here.put("old.zip", "old");
    QFile::setPermissions(old, QFile::ReadOwner);
    CHECK_THROWS_AS(exportAll(here.store, gym, old), std::runtime_error);
    QFile file(old);
    REQUIRE(file.open(QIODevice::ReadOnly));
    CHECK(file.readAll() == "old");
}

TEST_CASE("a file with a point every 30 seconds keeps its distance, time and climb") {
    Place here;
    std::vector<Fix> dense = syntheticTrack(3601, 1000);
    QByteArray sparse;
    double meters = 0;
    for (std::size_t i = 0; i < dense.size(); ++i) {
        if (i > 0) meters += metersBetween(dense[i - 1], dense[i]);
        if (i % 30) continue;
        sparse += QStringLiteral("<trkpt lat=\"%1\" lon=\"%2\"><ele>%3</ele><time>%4</time></trkpt>")
                      .arg(dense[i].lat, 0, 'f', 7).arg(dense[i].lon, 0, 'f', 7).arg(static_cast<double>(i) / 36)
                      .arg(QDateTime::fromMSecsSinceEpoch(T0 + dense[i].timeMs, QTimeZone::UTC).toString(Qt::ISODate)).toUtf8();
    }
    const QString path = here.put("a.gpx", gpx("<type>running</type><trkseg>" + sparse + "</trkseg>"));
    check(importFiles(here.store, {path}), 1, 0);
    const Recording run = here.only();
    const TrackReport total = here.store.summary(run.id);
    CHECK(total.meters == Catch::Approx(meters).epsilon(0.01));
    CHECK(total.movingMs == 3'600'000);
    CHECK(total.climbMeters == Catch::Approx(100).margin(2));
    CHECK(total.gapsOver10s == 0);
    const auto fixes = here.store.fixes(run.id);
    for (std::size_t i = 1; i < fixes.size(); ++i) CHECK(fixes[i].timeMs - fixes[i - 1].timeMs == 5000);

    check(importFiles(here.store, {path}), 0, 1);
    const QString out = here.dir.filePath("out.gpx");
    exportGpx(here.store, run, out);
    check(importFiles(here.store, {out}), 0, 1);
    FixStore fresh(here.dir.filePath("fresh.db"));
    check(importFiles(fresh, {out}), 1, 0);
    CHECK(fresh.fixes(fresh.finished()[0].id).size() == fixes.size());
}

TEST_CASE("long silences, breaks and impossible jumps stay open in a sparse file") {
    // 60 m every 30 s.
    const auto leg = [](int from, int count, std::int64_t lateMs = 0) {
        QByteArray all;
        for (int i = from; i < from + count; ++i) all += point(i * 540, i * 30'000 + lateMs);
        return all;
    };
    const auto moving = [](const QByteArray& track) {
        Place here;
        check(here.import("a.gpx", gpx("<type>running</type><trkseg>" + track + "</trkseg>")), 1, 0);
        return here.store.summary(here.only().id).movingMs;
    };
    CHECK(moving(leg(0, 21)) == 600'000);
    CHECK(moving(leg(0, 11) + leg(11, 10, 150'000)) == 750'000);
    CHECK(moving(leg(0, 11) + leg(11, 10, 151'000)) == 570'000);
    CHECK(moving(leg(0, 11) + "</trkseg><trkseg>" + leg(11, 10)) == 570'000);
    CHECK(moving(leg(0, 11) + leg(40, 10, -870'000)) <= 570'000);
}

TEST_CASE("a hole in a dense file is filled when it was crossed on the move, not when it was a stop") {
    const auto file = [](int metersOver) {
        QByteArray track;
        for (int i = 0; i <= 300; ++i) track += point(i * 27, i * 1000);
        for (int i = 0; i <= 300; ++i) track += point(300 * 27 + metersOver * 9 + i * 27, 360'000 + i * 1000);
        return gpx("<type>running</type><trkseg>" + track + "</trkseg>");
    };
    Place tunnel;
    check(tunnel.import("a.gpx", file(170)), 1, 0);
    CHECK(tunnel.store.summary(tunnel.only().id).movingMs == 660'000);
    Place stop;
    check(stop.import("a.gpx", file(20)), 1, 0);
    CHECK(stop.store.summary(stop.only().id).movingMs == 600'000);
}

TEST_CASE("a hole across the date line is filled the short way") {
    Place here;
    QByteArray track;
    for (int i = 0; i < 20; ++i) {
        const double lon = 179.995 + i * 0.0005;
        track += QStringLiteral("<trkpt lat='0' lon='%1'><time>%2</time></trkpt>").arg(lon > 180 ? lon - 360 : lon, 0, 'f', 7)
                     .arg(QDateTime::fromMSecsSinceEpoch(T0 + i * 20'000, QTimeZone::UTC).toString(Qt::ISODate)).toUtf8();
    }
    check(here.import("a.gpx", gpx("<type>running</type><trkseg>" + track + "</trkseg>")), 1, 0);
    CHECK(here.store.summary(here.only().id).meters == Catch::Approx(19 * 55.6).epsilon(0.01));
}

TEST_CASE("a run recorded here with a lost signal is known after export and measures the same") {
    Place here;
    std::vector<Fix> fixes = syntheticTrack(300, 1000);
    for (std::size_t i = 0; i < fixes.size(); ++i) fixes[i].timeMs += T0;
    fixes.erase(fixes.begin() + 100, fixes.begin() + 160);
    const std::int64_t id = here.store.add({.startMs = T0, .sport = Sport::Run}, fixes);
    const QString path = here.dir.filePath("run.gpx");
    exportGpx(here.store, *here.store.recording(id), path);
    check(importFiles(here.store, {path}), 0, 1);
    FixStore fresh(here.dir.filePath("fresh.db"));
    check(importFiles(fresh, {path}), 1, 0);
    const TrackReport before = here.store.summary(id), after = fresh.summary(fresh.finished()[0].id);
    CHECK(after.movingMs == before.movingMs);
    CHECK(after.meters == Catch::Approx(before.meters).margin(1));
}

TEST_CASE("a zip of 300 runs of an hour", "[.slow]") {
    Place here;
    const QString path = here.dir.filePath("all.zip");
    {
        std::vector<std::pair<QString, QByteArray>> files;
        for (int run = 0; run < 300; ++run) {
            QByteArray track;
            for (int i = 0; i < 3600; ++i) track += point(i * 27, run * 86'400'000LL + i * 1000);
            files.emplace_back(QStringLiteral("%1.gpx").arg(run), gpx("<type>running</type><trkseg>" + track + "</trkseg>"));
        }
        here.put("all.zip", zipOf(files));
    }
    QElapsedTimer clock;
    clock.start();
    check(importFiles(here.store, {path}), 300, 0);
    WARN("import: " << clock.restart() << " ms");
    check(importFiles(here.store, {path}), 0, 300);
    WARN("import again: " << clock.restart() << " ms");
    GymStore gym(here.dir.filePath("gym.db"));
    exportAll(here.store, gym, here.dir.filePath("out.zip"));
    WARN("export: " << clock.restart() << " ms");
}

TEST_CASE("an export for looking at with other programs", "[.keep]") {
    const QString folder = qEnvironmentVariable("HERMES_KEEP");
    REQUIRE_FALSE(folder.isEmpty());
    Place here;
    GymStore gym(here.dir.filePath("gym.db"));
    std::vector<Fix> fixes = syntheticTrack(3600, 1000);
    for (Fix& fix : fixes) fix.timeMs += T0;
    here.store.add({.startMs = T0, .title = QStringLiteral("Größe")}, fixes);
    exportAll(here.store, gym, folder + "/all.zip");
}
