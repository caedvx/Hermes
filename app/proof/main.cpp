// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app.hpp"
#include "map_screen.hpp"

#include "hermes/gym/gym_screen.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QStyleHints>
#include <QSurfaceFormat>
#include <QTimer>

int main(int argc, char** argv) {
    // Some phones give 16 bits a pixel unless asked, which shows as bands in the soft greys.
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setRedBufferSize(8);
    format.setGreenBufferSize(8);
    format.setBlueBufferSize(8);
    format.setAlphaBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("hermes-proof"));
    hermes::ui::type::loadFonts();

    QCommandLineParser arguments;
    arguments.addHelpOption();
    const QCommandLineOption replay(QStringLiteral("replay"), QStringLiteral("Run the last run again, or a made-up one, 60 times as fast."));
    const QCommandLineOption tab(QStringLiteral("tab"), QStringLiteral("Open this tab first."), QStringLiteral("number"));
    const QCommandLineOption open(QStringLiteral("open"),
                                  QStringLiteral("Open this part: settings, account, help, run, day, records; with workouts also workout, "
                                                 "exercise, rest, summary, edit, library; or paused, with --replay."),
                                  QStringLiteral("part"));
    const QCommandLineOption server(QStringLiteral("server"), QStringLiteral("Use this Hermes server."), QStringLiteral("url"));
    const QCommandLineOption ask(QStringLiteral("ask"), QStringLiteral("Ask for a shorter leg day at once."));
    const QCommandLineOption streets(QStringLiteral("streets"), QStringLiteral("Show only the map test, over Copenhagen."));
    const QCommandLineOption measure(QStringLiteral("measure"), QStringLiteral("Time the map test's frames, print them, quit."));
    const QCommandLineOption scheme(QStringLiteral("scheme"), QStringLiteral("Dark or light, not the system's choice."), QStringLiteral("name"));
    arguments.addOptions({replay, tab, open, server, ask, streets, measure, scheme});
    arguments.process(app);

    QStyleHints* hints = QGuiApplication::styleHints();
    if (arguments.isSet(scheme))
        hints->setColorScheme(arguments.value(scheme) == QLatin1StringView("light") ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
    // A desktop may keep its own whatever was asked for.
    hermes::ui::colors::useScheme(arguments.isSet(scheme) ? arguments.value(scheme) == QLatin1StringView("light")
                                                          : hints->colorScheme() == Qt::ColorScheme::Light);

    if (arguments.isSet(streets) || arguments.isSet(measure)) {
        hermes::proof::ProofWindow window;
        auto* map = new hermes::proof::MapScreen;
        window.addTab(QStringLiteral("Map"), hermes::gym::Sign::Streets, map);
        window.resize(390, 844);
        window.QWindow::show();
        if (arguments.isSet(streets)) map->showStreets();
        QObject::connect(map, &hermes::proof::MapScreen::measured, &app, [](const hermes::proof::FrameStats& stats) {
            qInfo("frames %d median %.1f p95 %.1f worst %.1f ms", stats.frames, stats.medianMs, stats.p95Ms, stats.worstMs);
            QGuiApplication::quit();
        });
        if (arguments.isSet(measure)) QTimer::singleShot(3000, map, &hermes::proof::MapScreen::measure);
        return QGuiApplication::exec();
    }

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(folder);
    hermes::proof::App hermes(folder, arguments.isSet(server) ? QUrl(arguments.value(server)) : hermes::Account::home(), arguments.isSet(replay));
    if (arguments.isSet(scheme)) {
        // The system says its own once more when the window comes up.
        QObject::disconnect(hints, nullptr, &hermes, nullptr);
        hermes.follow(hermes::ui::colors::light() ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
    }
    hermes.window.show(arguments.isSet(tab) ? arguments.value(tab).toInt() : arguments.isSet(replay) ? 1 : 0);
    hermes.window.resize(390, 844);
    hermes.window.QWindow::show();
    if (arguments.isSet(open)) hermes.open(arguments.value(open));
    if (arguments.isSet(ask)) {
        hermes.training->showCoach();
        hermes.coach.ask(QStringLiteral("Make my leg day shorter"), hermes::gymDay(QDateTime::currentDateTime()));
    }
    if (arguments.isSet(replay)) hermes.recorder.start();
    return QGuiApplication::exec();
}
