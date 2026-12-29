// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/transfer.hpp"

#include "hermes/fit_file.hpp"
#include "hermes/gpx_file.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/zip_file.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimeZone>

#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <stdexcept>

namespace hermes {

namespace {

constexpr std::int64_t SAME_MS = 5000;
constexpr std::int64_t SEARCH_MS = 15 * 60'000;
/// What all files of one zip may come to.
constexpr qint64 ZIP_LIMIT = 8'000'000'000;

bool near(std::int64_t a, std::int64_t b, std::int64_t within = SAME_MS) { return std::abs(a - b) <= within; }

QString sportName(Sport sport) {
    switch (sport) {
        case Sport::Run: return QStringLiteral("run");
        case Sport::Ride: return QStringLiteral("ride");
        case Sport::Walk: return QStringLiteral("walk");
        case Sport::Hike: return QStringLiteral("hike");
    }
    return {};
}

Sport guess(const ImportedTrack& track) {
    double meters = 0;
    std::int64_t ms = 0;
    auto pause = track.pauses.begin();
    for (std::size_t i = 1; i < track.fixes.size(); ++i) {
        const Fix& from = track.fixes[i - 1];
        const Fix& to = track.fixes[i];
        if (pause != track.pauses.end() && pause->startMs == from.timeMs) {
            ++pause;
            continue;
        }
        if (to.timeMs - from.timeMs > MOST_FILLED_MS) continue;
        meters += metersBetween(from, to);
        ms += to.timeMs - from.timeMs;
    }
    const double speed = ms > 0 ? meters * 1000 / static_cast<double>(ms) : 0;
    if (speed > 5.5) return Sport::Ride;
    if (speed > 0 && speed < 1.9) return Sport::Walk;
    return Sport::Run;
}

class Import {
public:
    explicit Import(FixStore& store) : store_(store), here_(store.finished()) {}

    void file(const QString& path) {
        const QString name = shown(QFileInfo(path).fileName());
        attempt(name, [&] {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error("It could not be opened.");
            if (file.peek(2) == "PK") return zip(file, name);
            if (file.size() > UNPACKED_LIMIT) throw std::runtime_error("It is larger than 200 MB.");
            const QByteArray data = file.readAll();
            if (file.error() != QFile::NoError) throw std::runtime_error("It could not be read.");
            keep(data);
        });
    }

    ImportReport report;

private:
    static QString shown(QString name) {
        name.removeIf([](QChar c) { return !c.isPrint() && !c.isSurrogate(); });
        return name.size() > 60 ? name.left(30) + u'\u2026' + name.right(29) : name;
    }

    void attempt(const QString& name, auto act) {
        try {
            act();
        } catch (const std::exception& error) {
            report.failed.push_back(QStringLiteral("%1: %2").arg(name, QString::fromUtf8(error.what())));
        }
    }

    void zip(QIODevice& file, const QString& zipName) {
        const ZipReader zip(file);
        unpacked_ = 0;
        bool any = false;
        for (const ZipEntry& entry : zip.entries()) {
            const QString name = entry.name.sliced(std::max(entry.name.lastIndexOf(u'/'), entry.name.lastIndexOf(u'\\')) + 1);
            // Macs add a "._" twin of every file.
            if (name.startsWith(u"._") || entry.name.startsWith(u"__MACOSX/")) continue;
            QString kind = name.toLower();
            if (kind.endsWith(u".gz")) kind.chop(3);
            const bool inner = kind.endsWith(u".zip");
            if (!inner && !kind.endsWith(u".gpx") && !kind.endsWith(u".fit") && !kind.endsWith(u".tcx")) continue;
            any = true;
            if (unpacked_ > ZIP_LIMIT) throw std::runtime_error("It holds too much to read at once. Unpack it and choose the files in it.");
            attempt(shown(name), [&] {
                if (inner) throw std::runtime_error("Hermes does not open a zip inside a zip.");
                keep(zip.read(entry));
            });
        }
        if (!any) report.failed.push_back(QStringLiteral("%1: There are no GPX or FIT files in it.").arg(zipName));
    }

    void keep(const QByteArray& data) {
        unpacked_ += data.size();
        if (data.isEmpty()) throw std::runtime_error("It is empty.");
        if (data.startsWith("\x1f\x8b")) {
            const QByteArray unpacked = gunzip(data);
            if (unpacked.startsWith("\x1f\x8b")) throw std::runtime_error("It is packed twice.");
            return keep(unpacked);
        }
        // Trackers have been seen to put spaces before the first tag.
        qsizetype begin = 0;
        while (begin < data.size() && QByteArrayView(" \t\r\n").contains(data[begin])) ++begin;
        const QByteArray text = QByteArray::fromRawData(data.constData() + begin, data.size() - begin);
        std::vector<ImportedTrack> tracks;
        if (looksLikeFit(data)) tracks = readFit(data);
        else if (text.startsWith('<') || text.startsWith("\xef\xbb\xbf") || text.startsWith("\xff\xfe") || text.startsWith("\xfe\xff"))
            tracks = readGpx(text);
        else throw std::runtime_error("It is not a GPX, FIT or zip file.");

        std::erase_if(tracks, [](const ImportedTrack& track) { return track.fixes.size() < 2; });
        if (tracks.empty()) throw std::runtime_error("It has no route with times in it.");
        for (ImportedTrack& track : tracks) add(track);
    }

    void add(ImportedTrack& track) {
        Recording recording{.startMs = track.startMs,
                            .sport = track.sport ? *track.sport : guess(track),
                            .title = track.title,
                            .note = track.note,
                            .imported = true};
        // A recording made here has its silences left open, one that was imported has them filled.
        const std::int64_t open = course(track.fixes, track.pauses, recording.sport).total.movingMs;
        track.fill(recording.sport);
        const std::int64_t filled = course(track.fixes, track.pauses, recording.sport).total.movingMs;
        if (known(recording, track.fixes.front().timeMs, {open, filled})) {
            ++report.known;
            return;
        }
        try {
            recording.id = store_.add(recording, track.fixes, track.pauses);
        } catch (const std::exception&) {
            throw std::runtime_error("It could not be saved. Check that the phone has free space.");
        }
        here_.push_back(recording);
        ++report.added;
    }

    bool known(const Recording& fresh, std::int64_t firstFixMs, std::array<std::int64_t, 2> moving) {
        return std::ranges::any_of(here_, [&](const Recording& old) {
            if (old.sport != fresh.sport || !near(old.startMs, fresh.startMs, SEARCH_MS)) return false;
            const std::vector<Fix> fixes = store_.fixes(old.id);
            // One tracker counts from the button, another from the first position.
            if (!near(old.startMs, fresh.startMs) && (fixes.empty() || !near(fixes.front().timeMs, firstFixMs)))
                return false;
            const std::vector<Pause> pauses = store_.pauses(old.id);
            const auto same = [&](bool autoPause) {
                const std::int64_t here = course(fixes, pauses, old.sport, autoPause).total.movingMs;
                return near(here, moving[0]) || near(here, moving[1]);
            };
            return same(old.autoPause) || (old.autoPause && same(false));
        });
    }

    FixStore& store_;
    std::vector<Recording> here_;
    qint64 unpacked_ = 0;
};

/// A temporary file that takes the place of `path` only when everything went well.
void writeWhole(const QString& path, auto act) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) throw std::runtime_error("The file could not be written.");
    act(file);
    if (!file.commit()) throw std::runtime_error("The file could not be written.");
}

struct Track {
    std::vector<Fix> fixes;
    TrackReport total;
    QByteArray gpx;
};

Track trackOf(const FixStore& store, const Recording& recording) {
    Track track{.fixes = store.fixes(recording.id)};
    std::vector<Pause> pauses = store.pauses(recording.id);
    const Course whole = course(track.fixes, pauses, recording.sport, recording.autoPause);
    pauses.insert(pauses.end(), whole.standing.begin(), whole.standing.end());
    track.total = whole.total;
    track.gpx = writeGpx(recording, track.fixes, pauses);
    return track;
}

QString utc(std::int64_t ms) { return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs); }

QJsonValue orNull(const auto& value) { return value ? QJsonValue(static_cast<qint64>(*value)) : QJsonValue(); }

QJsonValue timeOrNull(std::int64_t ms) { return ms > 0 ? QJsonValue(utc(ms)) : QJsonValue(); }

QJsonObject describe(const GymSet& set) {
    const char* kind = set.kind == SetKind::WarmUp ? "warmup" : set.kind == SetKind::Drop ? "drop" : "normal";
    return {{"grams", orNull(set.grams)}, {"reps", orNull(set.reps)}, {"seconds", orNull(set.seconds)}, {"kind", kind}};
}

void describe(const GymStore& gym, QJsonObject& all) {
    std::set<QString> names;
    for (const QString& name : gym.ownExercises()) names.insert(name);

    QJsonArray workouts;
    for (const GymWorkout& workout : gym.workouts()) {
        QJsonArray exercises;
        for (const GymExercise& exercise : gym.exercises(workout.id)) {
            names.insert(exercise.name);
            exercises.push_back(QJsonObject{{"name", exercise.name}, {"sets", exercise.sets}});
        }
        workouts.push_back(QJsonObject{{"name", workout.name}, {"exercises", exercises}});
    }

    QJsonArray days;
    for (const GymDay& day : gym.history(std::numeric_limits<int>::max())) {
        QJsonArray exercises;
        for (const GymDay::Entry& entry : day.entries) {
            names.insert(entry.name);
            QJsonArray sets;
            for (const GymSet& set : entry.sets) sets.push_back(describe(set));
            exercises.push_back(QJsonObject{{"name", entry.name}, {"sets", sets}});
        }
        days.push_back(QJsonObject{{"day", day.day}, {"title", gym.title(day.day)}, {"note", gym.note(day.day)},
                                   {"started", timeOrNull(gym.startedMs(day.day))},
                                   {"ended", timeOrNull(gym.endedMs(day.day))}, {"exercises", exercises}});
    }

    QJsonArray exercises;
    for (const QString& name : names) {
        const std::int64_t id = gym.exercise(name);
        const ExerciseKind kind = gym.kind(id);
        QJsonArray muscles;
        for (const Muscle muscle : gym.muscles(id)) {
            const std::string_view muscleName = nameOf(muscle);
            muscles.push_back(QString::fromUtf8(muscleName.data(), static_cast<qsizetype>(muscleName.size())));
        }
        exercises.push_back(QJsonObject{
            {"name", name},
            {"kind", kind == ExerciseKind::Timed ? "timed" : kind == ExerciseKind::Bodyweight ? "bodyweight" : "weighted"},
            {"own", findExercise(name.toStdString()) == nullptr},
            {"muscles", muscles}});
    }
    all["workouts"] = workouts;
    all["exercises"] = exercises;
    all["days"] = days;
}

}  // namespace

ImportReport importFiles(FixStore& store, const QStringList& paths) {
    Import import(store);
    for (const QString& path : paths) import.file(path);
    return import.report;
}

void exportGpx(const FixStore& store, const Recording& recording, const QString& path) {
    const QByteArray gpx = trackOf(store, recording).gpx;
    writeWhole(path, [&](QIODevice& file) {
        if (file.write(gpx) != gpx.size()) throw std::runtime_error("The file could not be written.");
    });
}

void exportAll(const FixStore& store, const GymStore& gym, const QString& path) {
    writeWhole(path, [&](QIODevice& file) {
        ZipWriter zip(file);
        std::set<QString> names;
        QJsonArray recordings;
        for (const Recording& recording : store.finished()) {
            const Track track = trackOf(store, recording);
            const QDateTime start = QDateTime::fromMSecsSinceEpoch(recording.startMs);
            QJsonValue name;
            if (!track.fixes.empty()) {
                const QString plain = QStringLiteral("runs/%1 %2").arg(start.toString(u"yyyy-MM-dd HHmm"), sportName(recording.sport));
                QString free = plain;
                for (int i = 2; !names.insert(free).second; ++i) free = QStringLiteral("%1 %2").arg(plain).arg(i);
                name = free + QStringLiteral(".gpx");
                zip.add(name.toString(), track.gpx, start);
            }
            recordings.push_back(QJsonObject{
                {"uid", recording.uid},
                {"sport", sportName(recording.sport)},
                {"start", utc(recording.startMs)},
                {"title", recording.title},
                {"note", recording.note},
                {"imported", recording.imported},
                {"file", name},
                {"meters", track.total.meters},
                {"movingMs", static_cast<qint64>(track.total.movingMs)},
                {"durationMs", static_cast<qint64>(track.total.durationMs)},
                {"climbMeters", track.total.climbMeters}});
        }
        QJsonObject all{{"format", "hermes"},
                        {"version", 1},
                        {"exported", utc(QDateTime::currentMSecsSinceEpoch())},
                        {"recordings", recordings}};
        describe(gym, all);
        zip.add(QStringLiteral("hermes.json"), QJsonDocument(all).toJson(), QDateTime::currentDateTime());
        zip.finish();
    });
}

}  // namespace hermes
