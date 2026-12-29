// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fit_file.hpp"

#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace hermes {

namespace {

// Numbers from the FIT profile.
constexpr int FILE_ID = 0, SESSION = 18, RECORD = 20, EVENT = 21, SPORT = 12;
constexpr int TIMESTAMP = 253;
constexpr std::int64_t EPOCH_S = 631'065'600;
/// Smaller ones count from when the device was switched on.
constexpr std::int64_t FIRST_REAL_TIME = 0x10000000;
constexpr int TRANSITION = 3;

[[noreturn]] void damaged() { throw std::runtime_error("It is damaged or cut off."); }

quint16 checksum(const char* data, qsizetype size) {
    constexpr std::array<quint16, 16> table{0x0000, 0xCC01, 0xD801, 0x1400, 0xF001, 0x3C00, 0x2800, 0xE401,
                                            0xA001, 0x6C00, 0x7800, 0xB401, 0x5000, 0x9C01, 0x8801, 0x4400};
    quint16 crc = 0;
    for (qsizetype i = 0; i < size; ++i) {
        const auto byte = static_cast<quint8>(data[i]);
        for (const int half : {byte & 15, byte >> 4}) crc = static_cast<quint16>((crc >> 4) ^ table[crc & 15] ^ table[half]);
    }
    return crc;
}

struct Field {
    int number;
    int size;
    int type;
    int at;
};

struct Definition {
    int message = -1;
    bool big = false;
    int size = 0;
    std::vector<Field> fields;
};

struct Session {
    std::int64_t startMs = -1;
    int sport = -1;
};

struct Point {
    Fix fix;
    bool afterBreak;
};

/// The first value of a whole-number field; nothing where the device wrote "invalid".
std::optional<std::int64_t> value(const char* message, const Definition& definition, int number) {
    const auto field = std::ranges::find(definition.fields, number, &Field::number);
    if (field == definition.fields.end()) return std::nullopt;
    const char* at = message + field->at;
    const auto read = [&]<typename Number>(Number, Number invalid) -> std::optional<std::int64_t> {
        if (field->size < static_cast<int>(sizeof(Number))) return std::nullopt;
        const Number found = definition.big ? qFromBigEndian<Number>(at) : qFromLittleEndian<Number>(at);
        if (found == invalid) return std::nullopt;
        return static_cast<std::int64_t>(found);
    };
    switch (field->type & 0x1f) {
        case 0: case 2: return read(quint8{}, quint8{0xff});
        case 1: return read(qint8{}, qint8{0x7f});
        case 3: return read(qint16{}, qint16{0x7fff});
        case 4: return read(quint16{}, quint16{0xffff});
        case 5: return read(qint32{}, qint32{0x7fffffff});
        case 6: return read(quint32{}, quint32{0xffffffff});
        case 10: return read(quint8{}, quint8{0});
        case 11: return read(quint16{}, quint16{0});
        case 12: return read(quint32{}, quint32{0});
        default: return std::nullopt;
    }
}

std::optional<Sport> sportOf(int fit) {
    switch (fit) {
        case 1: return Sport::Run;
        case 2: case 21: return Sport::Ride;
        case 11: return Sport::Walk;
        case 17: return Sport::Hike;
        default: return std::nullopt;
    }
}

std::int64_t toMs(std::int64_t fitSeconds) { return fitSeconds < FIRST_REAL_TIME ? -1 : (fitSeconds + EPOCH_S) * 1000; }

class Decoder {
public:
    void read(const char* data, qsizetype size) {
        std::array<Definition, 16> definitions;
        std::int64_t clock = 0;
        qsizetype at = 0;
        const auto take = [&](qsizetype count) {
            if (count > size - at) damaged();
            const char* taken = data + at;
            at += count;
            return taken;
        };
        while (at < size) {
            const auto head = static_cast<quint8>(*take(1));
            const bool compressed = (head & 0x80) != 0;
            if (!compressed && (head & 0x40)) {
                definitions[head & 15] = define(take, (head & 0x20) != 0);
                continue;
            }
            const Definition& definition = definitions[compressed ? head >> 5 & 3 : head & 15];
            if (definition.message < 0) damaged();
            const char* message = take(definition.size);
            if (compressed) clock += ((head & 31) - (clock & 31)) & 31;
            else if (const auto now = value(message, definition, TIMESTAMP)) clock = *now;
            handle(message, definition, toMs(clock));
        }
    }

    std::vector<ImportedTrack> tracks() {
        points_.insert(points_.end(), whileStopped_.begin(), whileStopped_.end());
        std::ranges::stable_sort(sessions_, {}, &Session::startMs);
        if (sessions_.empty()) sessions_.push_back({.sport = sport_});
        std::vector<ImportedTrack> all(sessions_.size());
        std::size_t now = 0;
        bool afterBreak = false;
        for (const Point& point : points_) {
            while (now + 1 < sessions_.size() && sessions_[now + 1].startMs <= point.fix.timeMs) ++now;
            afterBreak = afterBreak || point.afterBreak;
            if (all[now].add(point.fix, afterBreak)) afterBreak = false;
        }
        for (std::size_t i = 0; i < all.size(); ++i) {
            all[i].startAt(sessions_[i].startMs);
            all[i].sport = sportOf(sessions_[i].sport);
        }
        if (all.size() > 1)
            for (std::size_t i = all.size(); i-- > 0;)
                if (sessions_[i].sport == TRANSITION) all.erase(all.begin() + static_cast<std::ptrdiff_t>(i));
        return all;
    }

private:
    static Definition define(auto& take, bool withDeveloperFields) {
        Definition made;
        const char* fixed = take(5);
        made.big = fixed[1] == 1;
        made.message = made.big ? qFromBigEndian<quint16>(fixed + 2) : qFromLittleEndian<quint16>(fixed + 2);
        for (int left = static_cast<quint8>(fixed[4]); left > 0; --left) {
            const char* field = take(3);
            const int size = static_cast<quint8>(field[1]);
            made.fields.push_back({static_cast<quint8>(field[0]), size, static_cast<quint8>(field[2]), made.size});
            made.size += size;
        }
        if (withDeveloperFields)
            for (int left = static_cast<quint8>(*take(1)); left > 0; --left) made.size += static_cast<quint8>(take(3)[1]);
        return made;
    }

    void handle(const char* message, const Definition& definition, std::int64_t nowMs) {
        const auto get = [&](int number) { return value(message, definition, number); };
        switch (definition.message) {
            case FILE_ID:
                if (get(0).value_or(4) != 4) throw std::runtime_error("It holds no recorded activity.");
                break;
            case SPORT: sport_ = static_cast<int>(get(0).value_or(-1)); break;
            case SESSION: {
                const auto start = get(2);
                sessions_.push_back({.startMs = start ? toMs(*start) : -1, .sport = static_cast<int>(get(5).value_or(-1))});
                break;
            }
            case EVENT:
                if (get(0) == 0) timer(get(1).value_or(-1), nowMs);
                break;
            case RECORD: record(get, nowMs); break;
            default: break;
        }
    }

    void timer(std::int64_t what, std::int64_t nowMs) {
        const bool stop = what == 1 || what == 4 || what == 8 || what == 9;
        if (stop && !stoppedMs_) stoppedMs_ = nowMs;
        if (what == 0 && stoppedMs_) {
            stoppedMs_.reset();
            whileStopped_.clear();
            afterBreak_ = true;
        }
    }

    void record(auto get, std::int64_t nowMs) {
        const auto lat = get(0);
        const auto lon = get(1);
        if (!lat || !lon) return;
        constexpr double DEGREES = 180.0 / 2147483648.0;
        Fix fix{.timeMs = nowMs, .lat = static_cast<double>(*lat) * DEGREES, .lon = static_cast<double>(*lon) * DEGREES};
        if (const auto height = get(78) ? get(78) : get(2)) fix.altitude = static_cast<double>(*height) / 5 - 500;
        if (const auto speed = get(73) ? get(73) : get(6)) fix.speed = static_cast<double>(*speed) / 1000;
        // Some devices go on recording through a pause; without a start after it, it was none.
        const bool stopped = stoppedMs_ && nowMs > *stoppedMs_;
        (stopped ? whileStopped_ : points_).push_back({fix, afterBreak_});
        afterBreak_ = false;
    }

    std::vector<Point> points_;
    std::vector<Point> whileStopped_;
    std::vector<Session> sessions_;
    std::optional<std::int64_t> stoppedMs_;
    int sport_ = -1;
    bool afterBreak_ = false;
};

}  // namespace

bool looksLikeFit(const QByteArray& data) { return data.size() >= 12 && data.sliced(8, 4) == ".FIT"; }

std::vector<ImportedTrack> readFit(const QByteArray& data) {
    std::vector<ImportedTrack> all;
    // Several can follow each other in one file.
    for (QByteArrayView rest = data; looksLikeFit(QByteArray::fromRawData(rest.data(), rest.size()));) {
        const qsizetype header = static_cast<quint8>(rest[0]);
        const qsizetype size = qFromLittleEndian<quint32>(rest.data() + 4);
        if (header < 12 || header + size + 2 > rest.size()) damaged();
        if (checksum(rest.data(), header + size) != qFromLittleEndian<quint16>(rest.data() + header + size)) damaged();
        Decoder decoder;
        decoder.read(rest.data() + header, size);
        for (ImportedTrack& track : decoder.tracks()) all.push_back(std::move(track));
        rest = rest.sliced(header + size + 2);
    }
    return all;
}

}  // namespace hermes
