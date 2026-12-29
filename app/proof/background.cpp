// SPDX-License-Identifier: AGPL-3.0-or-later
#include "background.hpp"

#include "hermes/gym_store.hpp"

#include <QCoreApplication>
#include <QPointer>
#include <QThread>

#include <stdexcept>

namespace hermes::proof {

namespace {

template <typename Work, typename Done>
void apart(QObject* context, Work work, Done done) {
    QThread* thread = QThread::create([context = QPointer(context), work = std::move(work), done = std::move(done)] {
        auto result = work();
        if (context) QMetaObject::invokeMethod(context, [done, result] { done(result); }, Qt::QueuedConnection);
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    // Half a recording is never stored, but the thread must not outlive the program.
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, thread, [thread] { thread->wait(); });
    thread->start(QThread::LowPriority);
}

}  // namespace

void importInBackground(QObject* context, const QString& runs, const QStringList& paths, std::function<void(const ImportReport&)> done) {
    apart(context, [runs, paths] {
        try {
            FixStore store(runs);
            return importFiles(store, paths);
        } catch (const std::runtime_error& error) {
            ImportReport report;
            report.failed << QString::fromUtf8(error.what());
            return report;
        }
    }, std::move(done));
}

void exportInBackground(QObject* context, const QString& runs, const QString& gym, const QString& path, std::function<void(bool)> done) {
    apart(context, [runs, gym, path] {
        try {
            const FixStore store(runs);
            const GymStore log(gym);
            exportAll(store, log, path);
            return true;
        } catch (const std::runtime_error&) {
            return false;
        }
    }, std::move(done));
}

QString wordsFor(const ImportReport& report) {
    constexpr int SHOWN = 5;
    QStringList lines;
    if (report.added) lines << (report.added == 1 ? QStringLiteral("1 session added") : QStringLiteral("%1 sessions added").arg(report.added));
    if (report.known) lines << (report.known == 1 ? QStringLiteral("1 was here already") : QStringLiteral("%1 were here already").arg(report.known));
    if (!report.failed.empty()) {
        lines << (report.failed.size() == 1 ? QStringLiteral("1 file could not be read:")
                                            : QStringLiteral("%1 files could not be read:").arg(report.failed.size()));
        lines += report.failed.first(std::min<qsizetype>(SHOWN, report.failed.size()));
        if (report.failed.size() > SHOWN) lines << QStringLiteral("and %1 more").arg(report.failed.size() - SHOWN);
    }
    return lines.empty() ? QStringLiteral("No sessions in there") : lines.join(u'\n');
}

}  // namespace hermes::proof
