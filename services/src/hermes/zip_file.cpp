// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/zip_file.hpp"

#include <QtEndian>

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace hermes {

namespace {

constexpr quint32 ENTRY = 0x04034b50;
constexpr quint32 LISTED = 0x02014b50;
constexpr quint32 END = 0x06054b50;
constexpr qint64 ENTRY_SIZE = 30;
constexpr qint64 LISTED_SIZE = 46;
constexpr qint64 END_SIZE = 22;
constexpr int DEFLATED = 8;

[[noreturn]] void damaged() { throw std::runtime_error("It is damaged or cut off."); }
[[noreturn]] void tooLarge() { throw std::runtime_error("It is larger than 200 MB."); }

template <typename Number>
Number number(const QByteArray& from, qsizetype at) {
    Number little = 0;
    if (at < 0 || at + qsizetype(sizeof little) > from.size()) damaged();
    std::memcpy(&little, from.constData() + at, sizeof little);
    return qFromLittleEndian(little);
}

quint16 u16(const QByteArray& from, qsizetype at) { return number<quint16>(from, at); }
quint32 u32(const QByteArray& from, qsizetype at) { return number<quint32>(from, at); }

template <typename Number>
void put(QByteArray& to, Number number) {
    const Number little = qToLittleEndian(number);
    to.append(reinterpret_cast<const char*>(&little), sizeof little);
}

const Bytef* bytes(const QByteArray& of) { return reinterpret_cast<const Bytef*>(of.constData()); }

quint32 checksum(const QByteArray& of) { return static_cast<quint32>(crc32_z(0, bytes(of), static_cast<z_size_t>(of.size()))); }

QByteArray bytesAt(QIODevice& file, qint64 at, qint64 count) {
    if (at < 0 || count < 0 || at + count > file.size() || !file.seek(at)) damaged();
    QByteArray read = file.read(count);
    if (read.size() != count) damaged();
    return read;
}

QByteArray unpack(const QByteArray& packed, int window) {
    z_stream stream{};
    if (inflateInit2(&stream, window) != Z_OK) throw std::runtime_error("There is not enough memory to open it.");
    const std::unique_ptr<z_stream, decltype(&inflateEnd)> open(&stream, inflateEnd);
    stream.next_in = const_cast<Bytef*>(bytes(packed));
    stream.avail_in = static_cast<uInt>(packed.size());
    QByteArray out;
    QByteArray part(256 * 1024, Qt::Uninitialized);
    while (true) {
        stream.next_out = reinterpret_cast<Bytef*>(part.data());
        stream.avail_out = static_cast<uInt>(part.size());
        const int result = inflate(&stream, Z_NO_FLUSH);
        const qsizetype got = part.size() - static_cast<qsizetype>(stream.avail_out);
        if (out.size() + got > UNPACKED_LIMIT) tooLarge();
        out.append(part.constData(), got);
        if (result == Z_STREAM_END) {
            // A gzip file may be several in a row.
            const bool more = window > MAX_WBITS && stream.avail_in > 2 && stream.next_in[0] == 0x1f && stream.next_in[1] == 0x8b;
            if (!more) return out;
            if (inflateReset(&stream) != Z_OK) damaged();
        } else if (result != Z_OK) {
            damaged();
        }
    }
}

}  // namespace

QByteArray gunzip(const QByteArray& packed) {
    if (packed.size() > UNPACKED_LIMIT) tooLarge();
    return unpack(packed, 16 + MAX_WBITS);
}

ZipReader::ZipReader(QIODevice& file) : file_(file) {
    // The end record comes last, before a comment of up to 65535 bytes.
    const qint64 tailSize = std::min<qint64>(file.size(), END_SIZE + 0xffff);
    const qint64 tailAt = file.size() - tailSize;
    const QByteArray tail = bytesAt(file, tailAt, tailSize);
    qint64 end = tailSize - END_SIZE;
    while (end >= 0 && !(u32(tail, end) == END && end + END_SIZE + u16(tail, end + 20) <= tailSize)) --end;
    if (end < 0) damaged();
    const int count = u16(tail, end + 10);
    const qint64 listSize = u32(tail, end + 12);
    const qint64 listAt = u32(tail, end + 16);
    if (count == 0xffff || listSize == 0xffffffff || listAt == 0xffffffff) throw std::runtime_error("It is too large a zip to open.");
    if (listAt + listSize > tailAt + end) damaged();
    const QByteArray list = bytesAt(file, listAt, listSize);

    qint64 at = 0;
    for (int i = 0; i < count; ++i) {
        if (at + LISTED_SIZE > list.size() || u32(list, at) != LISTED) damaged();
        const int nameSize = u16(list, at + 28);
        const qint64 next = at + LISTED_SIZE + nameSize + u16(list, at + 30) + u16(list, at + 32);
        if (next > list.size()) damaged();
        entries_.push_back({.name = QString::fromUtf8(list.constData() + at + LISTED_SIZE, nameSize),
                            .packed = u32(list, at + 20),
                            .size = u32(list, at + 24),
                            .offset = u32(list, at + 42),
                            .crc = u32(list, at + 16),
                            .method = u16(list, at + 10),
                            .locked = (u16(list, at + 8) & 1) != 0});
        at = next;
    }

    // Entries that share bytes are how a small zip unpacks to an endless one.
    std::vector<std::pair<qint64, qint64>> places;
    for (const ZipEntry& entry : entries_) places.emplace_back(entry.offset, entry.offset + ENTRY_SIZE + entry.packed);
    std::ranges::sort(places);
    for (std::size_t i = 0; i < places.size(); ++i)
        if (places[i].second > (i + 1 < places.size() ? places[i + 1].first : listAt)) damaged();
}

QByteArray ZipReader::read(const ZipEntry& entry) const {
    if (entry.locked) throw std::runtime_error("It is locked with a password.");
    if (entry.size > UNPACKED_LIMIT || entry.packed > UNPACKED_LIMIT) tooLarge();
    const QByteArray header = bytesAt(file_, entry.offset, ENTRY_SIZE);
    if (u32(header, 0) != ENTRY) damaged();
    QByteArray data = bytesAt(file_, entry.offset + ENTRY_SIZE + u16(header, 26) + u16(header, 28), entry.packed);
    if (entry.method == DEFLATED)
        data = unpack(data, -MAX_WBITS);
    else if (entry.method != 0)
        throw std::runtime_error("It is packed in a way Hermes cannot open.");
    if (data.size() != entry.size || checksum(data) != entry.crc) damaged();
    return data;
}

void ZipWriter::write(const QByteArray& bytes) {
    if (file_.write(bytes) != bytes.size()) throw std::runtime_error("The file could not be written.");
    at_ += bytes.size();
    if (at_ > 0xfffffffeLL) throw std::runtime_error("The export is too large for one zip file.");
}

void ZipWriter::add(const QString& name, const QByteArray& data, const QDateTime& changed) {
    if (++count_ >= 0xffff) throw std::runtime_error("The export is too large for one zip file.");
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        throw std::runtime_error("There is not enough memory for the export.");
    const std::unique_ptr<z_stream, decltype(&deflateEnd)> open(&stream, deflateEnd);
    QByteArray packed(static_cast<qsizetype>(deflateBound(&stream, static_cast<uLong>(data.size()))), Qt::Uninitialized);
    stream.next_in = const_cast<Bytef*>(bytes(data));
    stream.avail_in = static_cast<uInt>(data.size());
    stream.next_out = reinterpret_cast<Bytef*>(packed.data());
    stream.avail_out = static_cast<uInt>(packed.size());
    if (deflate(&stream, Z_FINISH) != Z_STREAM_END) throw std::runtime_error("The export could not be packed.");
    packed.resize(packed.size() - static_cast<qsizetype>(stream.avail_out));

    const QByteArray utf8 = name.toUtf8();
    const QDate day = changed.date().year() < 1980 ? QDate(1980, 1, 1) : changed.date();
    const QTime time = changed.time();
    QByteArray shared;
    put<quint16>(shared, 20);
    put<quint16>(shared, 0x0800);  // names are UTF-8
    put<quint16>(shared, DEFLATED);
    put<quint16>(shared, static_cast<quint16>(time.hour() << 11 | time.minute() << 5 | time.second() / 2));
    put<quint16>(shared, static_cast<quint16>((day.year() - 1980) << 9 | day.month() << 5 | day.day()));
    put<quint32>(shared, checksum(data));
    put<quint32>(shared, static_cast<quint32>(packed.size()));
    put<quint32>(shared, static_cast<quint32>(data.size()));
    put<quint16>(shared, static_cast<quint16>(utf8.size()));
    put<quint16>(shared, 0);

    put<quint32>(list_, LISTED);
    put<quint16>(list_, 20);
    list_ += shared;
    list_ += QByteArray(10, '\0');
    put<quint32>(list_, static_cast<quint32>(at_));
    list_ += utf8;

    QByteArray header;
    put<quint32>(header, ENTRY);
    write(header + shared + utf8);
    write(packed);
}

void ZipWriter::finish() {
    const qint64 listAt = at_;
    QByteArray end;
    put<quint32>(end, END);
    put<quint32>(end, 0);
    put<quint16>(end, static_cast<quint16>(count_));
    put<quint16>(end, static_cast<quint16>(count_));
    put<quint32>(end, static_cast<quint32>(list_.size()));
    put<quint32>(end, static_cast<quint32>(listAt));
    put<quint16>(end, 0);
    write(list_ + end);
}

}  // namespace hermes
