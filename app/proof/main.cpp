// SPDX-License-Identifier: AGPL-3.0-or-later
#include "history_screen.hpp"
#include "map_screen.hpp"
#include "proof_window.hpp"
#include "record_screen.hpp"
#include "sets_screen.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/map/map_style.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"
#include "hermes/rest_timer.hpp"
#if defined(Q_OS_ANDROID)
#include "hermes/android/android_source.hpp"
#include "hermes/android/gym_phone.hpp"
#elif defined(Q_OS_IOS)
#include "hermes/ios/ios_source.hpp"
#endif
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QTimer>

#include <memory>
#include <stdexcept>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("hermes-proof"));
    hermes::ui::type::loadFonts();

    QCommandLineParser arguments;
    arguments.addHelpOption();
    const QCommandLineOption replay(QStringLiteral("replay"), QStringLiteral("Start a made-up run at once."));
    const QCommandLineOption tab(QStringLiteral("tab"), QStringLiteral("Open this tab first."), QStringLiteral("number"));
    const QCommandLineOption keyboard(QStringLiteral("keyboard"), QStringLiteral("Lay out for a keyboard this high."),
                                      QStringLiteral("px"));
    const QCommandLineOption streets(QStringLiteral("streets"), QStringLiteral("Show the map of Copenhagen."));
    const QCommandLineOption measure(QStringLiteral("measure"), QStringLiteral("Time the map's frames, print them, quit."));
    const QCommandLineOption scheme(QStringLiteral("scheme"), QStringLiteral("Dark or light map, not the system's choice."),
                                    QStringLiteral("name"));
    arguments.addOptions({replay, tab, keyboard, streets, measure, scheme});
    arguments.process(app);

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(folder);
    hermes::FixStore store(folder + QStringLiteral("/proof.db"));
    std::unique_ptr<hermes::LocationSource> source;
#if defined(Q_OS_ANDROID)
    if (!arguments.isSet(replay)) source = std::make_unique<hermes::AndroidSource>();
#elif defined(Q_OS_IOS)
    if (!arguments.isSet(replay)) source = std::make_unique<hermes::IosSource>();
#endif
    if (!source) source = std::make_unique<hermes::ReplaySource>(hermes::syntheticTrack(3600, 1000), 60);
    hermes::Recorder recorder(store, *source);

    hermes::proof::ProofWindow window(recorder);
#if defined(Q_OS_ANDROID)
    QObject::connect(&window, &hermes::proof::ProofWindow::openSettings, [] { hermes::AndroidSource::openSettings(); });
    if (auto* phone = qobject_cast<hermes::AndroidSource*>(source.get()))
        QObject::connect(&recorder, &hermes::Recorder::changed, phone, [&recorder, phone] {
            const hermes::TrackReport report = recorder.report();
            if (report.fixes > 0) phone->showProgress(hermes::proof::progressText(report));
        });
#elif defined(Q_OS_IOS)
    QObject::connect(&window, &hermes::proof::ProofWindow::openSettings, [] { hermes::IosSource::openSettings(); });
#endif
    hermes::GymStore gym(folder + QStringLiteral("/gym.db"));
    hermes::RestTimer rest(gym);
    auto* sets = new hermes::proof::SetsScreen(gym, rest, hermes::gymDay(QDateTime::currentDateTime()));
    auto* history = new hermes::proof::HistoryScreen(gym);
    const auto backUp = [&gym, folder, history] {
        const QString copy = folder + QStringLiteral("/gym-backup.db");
        bool saved = false;
        try {
            gym.copyTo(copy);
#if defined(Q_OS_ANDROID)
            saved = hermes::phone::saveToDownloads(copy, QStringLiteral("hermes-gym.db"));
            history->setNotice(saved ? QStringLiteral("Backed up to Download/Hermes")
                                     : QStringLiteral("The phone refused the backup"));
#else
            saved = true;
            history->setNotice(QStringLiteral("Backed up to %1").arg(copy));
#endif
        } catch (const std::runtime_error&) {
            history->setNotice(QStringLiteral("Backup failed"));
        }
        return saved;
    };
    QObject::connect(history, &hermes::proof::HistoryScreen::backUp, history, backUp);
#if defined(Q_OS_ANDROID)
    QObject::connect(&rest, &hermes::RestTimer::scheduled, [](qint64 end) { hermes::phone::restEndsAt(end); });
    QObject::connect(history, &hermes::proof::HistoryScreen::restore, history, [&gym, folder, history, sets] {
        const QString picked = folder + QStringLiteral("/gym-picked.db");
        hermes::phone::pickFile(picked, [&gym, folder, history, sets, picked](bool copied) {
            try {
                if (!copied) throw std::runtime_error("not copied");
                gym.copyTo(folder + QStringLiteral("/gym-before-restore.db"));
                gym.replaceFrom(picked);
                sets->rebuild();
                history->rebuild();
                history->setNotice(QStringLiteral("Restored"));
            } catch (const std::runtime_error&) {
                history->setNotice(QStringLiteral("That file is no Hermes backup. Nothing changed."));
            }
        });
    });
#endif
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, sets,
                     [&gym, sets, backUp, saved = gym.changes()](Qt::ApplicationState state) mutable {
        if (state == Qt::ApplicationActive) sets->setDay(hermes::gymDay(QDateTime::currentDateTime()));
        else if (const std::int64_t now = gym.changes(); now != saved && backUp()) saved = now;
    });
    window.addTab(QStringLiteral("Sets"), sets);
    QObject::connect(&window, &hermes::proof::ProofWindow::laidOut, sets, [sets](std::optional<double> top) {
        sets->setKeyboardTop(top ? std::optional(sets->mapFromScene(QPointF(0, *top)).y()) : std::nullopt);
    });
    window.addTab(QStringLiteral("History"), history);
    auto* map = new hermes::proof::MapScreen;
    window.addTab(QStringLiteral("Map"), map);
    window.show(arguments.value(tab).toInt());
    window.resize(390, 844);
    window.QWindow::show();

    if (arguments.isSet(replay)) recorder.start();
    if (arguments.isSet(keyboard)) {
        sets->setKeyboardTop(sets->height() + 60 - arguments.value(keyboard).toDouble());
        sets->weightField(9)->focusField();
    }
    if (arguments.isSet(scheme))
        map->setStyle(arguments.value(scheme) == QLatin1StringView("dark") ? hermes::map::MapStyle::Night
                                                                          : hermes::map::MapStyle::Day);
    if (arguments.isSet(streets)) map->showStreets();
    if (arguments.isSet(measure)) {
        QObject::connect(map, &hermes::proof::MapScreen::measured, &app, [](const hermes::proof::FrameStats& stats) {
            qInfo("frames %d median %.1f p95 %.1f worst %.1f ms", stats.frames, stats.medianMs, stats.p95Ms, stats.worstMs);
            QGuiApplication::quit();
        });
        QTimer::singleShot(3000, map, &hermes::proof::MapScreen::measure);
    }
    return QGuiApplication::exec();
}
