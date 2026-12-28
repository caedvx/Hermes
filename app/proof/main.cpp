// SPDX-License-Identifier: AGPL-3.0-or-later
#include "map_screen.hpp"
#include "proof_window.hpp"
#include "record_screen.hpp"
#include "sets_screen.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/map/map_style.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"
#if defined(Q_OS_ANDROID)
#include "hermes/android/android_source.hpp"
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
    auto* sets = new hermes::proof::SetsScreen(gym, hermes::gymDay(QDateTime::currentDateTime()));
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, sets, [sets](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) sets->setDay(hermes::gymDay(QDateTime::currentDateTime()));
    });
    window.addTab(QStringLiteral("Sets"), sets);
    QObject::connect(&window, &hermes::proof::ProofWindow::laidOut, sets, [sets](std::optional<double> top) {
        sets->setKeyboardTop(top ? std::optional(sets->mapFromScene(QPointF(0, *top)).y()) : std::nullopt);
    });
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
