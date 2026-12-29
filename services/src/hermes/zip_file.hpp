// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QIODevice>
#include <QString>

#include <vector>

namespace hermes {

/// Nothing unpacked may be larger than this.
inline constexpr qint64 UNPACKED_LIMIT = 200'000'000;

struct ZipEntry {
    QString name;
    qint64 packed = 0;
    qint64 size = 0;
    /// Where its own header starts in the file.
    qint64 offset = 0;
    quint32 crc = 0;
    int method = 0;
    bool locked = false;
};

/// Reads one entry at a time. Everything throws std::runtime_error with words ready to show.
class ZipReader {
public:
    explicit ZipReader(QIODevice& file);
    const std::vector<ZipEntry>& entries() const { return entries_; }
    QByteArray read(const ZipEntry& entry) const;

private:
    QIODevice& file_;
    std::vector<ZipEntry> entries_;
};

class ZipWriter {
public:
    explicit ZipWriter(QIODevice& file) : file_(file) {}
    void add(const QString& name, const QByteArray& data, const QDateTime& changed);
    /// The list of entries; without it the file is no zip.
    void finish();

private:
    void write(const QByteArray& bytes);

    QIODevice& file_;
    QByteArray list_;
    qint64 at_ = 0;
    int count_ = 0;
};

QByteArray gunzip(const QByteArray& packed);

}  // namespace hermes
