// SPDX-License-Identifier: AGPL-3.0-or-later
#include "map_screen.hpp"
#include "proof_window.hpp"
#include "record_screen.hpp"

#include "hermes/coach.hpp"
#include "hermes/fix_store.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/history_page.hpp"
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
#include "hermes/ui/theme/theme.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QKeyEvent>
#include <QTimer>

#include <memory>
#include <stdexcept>

namespace {

/// The phone's back key goes one page back in the gym part before it leaves the app.
class BackKey : public QObject {
public:
    BackKey(hermes::gym::GymScreen* gym, QObject* parent) : QObject(parent), gym_(gym) {}
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
        const int key = static_cast<QKeyEvent*>(event)->key();
        if ((key != Qt::Key_Back && key != Qt::Key_Escape) || !gym_->isVisible() || !gym_->canGoBack()) return false;
        if (event->type() == QEvent::KeyRelease) gym_->goBack();
        event->accept();
        return true;
    }

private:
    hermes::gym::GymScreen* gym_;
};

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("hermes-proof"));
    hermes::ui::type::loadFonts();

    QCommandLineParser arguments;
    arguments.addHelpOption();
    const QCommandLineOption replay(QStringLiteral("replay"), QStringLiteral("Start a made-up run at once."));
    const QCommandLineOption tab(QStringLiteral("tab"), QStringLiteral("Open this tab first."), QStringLiteral("number"));
    const QCommandLineOption open(QStringLiteral("open"), QStringLiteral("Open this part of a workout already used: workout, "
                                                                         "exercise, edit, library, account or help."), QStringLiteral("part"));
    const QCommandLineOption server(QStringLiteral("server"), QStringLiteral("Use this Hermes server."), QStringLiteral("url"));
    const QCommandLineOption ask(QStringLiteral("ask"), QStringLiteral("Ask for a shorter leg day at once."));
    const QCommandLineOption streets(QStringLiteral("streets"), QStringLiteral("Show the map of Copenhagen."));
    const QCommandLineOption measure(QStringLiteral("measure"), QStringLiteral("Time the map's frames, print them, quit."));
    const QCommandLineOption scheme(QStringLiteral("scheme"), QStringLiteral("Dark or light map, not the system's choice."),
                                    QStringLiteral("name"));
    arguments.addOptions({replay, tab, open, server, ask, streets, measure, scheme});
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
    hermes::Account account(folder + QStringLiteral("/account.json"),
                            arguments.isSet(server) ? QUrl(arguments.value(server)) : hermes::Account::home());
    account.refresh();
    hermes::Coach coach(gym, account);
    auto* training = new hermes::gym::GymScreen(gym, rest, account, coach, hermes::gymDay(QDateTime::currentDateTime()));
    auto* history = new hermes::gym::HistoryPage(gym);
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
    QObject::connect(history, &hermes::gym::HistoryPage::backUp, history, backUp);
#if defined(Q_OS_ANDROID)
    QObject::connect(&rest, &hermes::RestTimer::scheduled, [](qint64 end) { hermes::phone::restEndsAt(end); });
    QObject::connect(history, &hermes::gym::HistoryPage::restore, history, [&gym, folder, history, training] {
        const QString picked = folder + QStringLiteral("/gym-picked.db");
        hermes::phone::pickFile(picked, [&gym, folder, history, training, picked](bool copied) {
            try {
                if (!copied) throw std::runtime_error("not copied");
                gym.copyTo(folder + QStringLiteral("/gym-before-restore.db"));
                gym.replaceFrom(picked);
                training->showHome();
                history->rebuild();
                history->setNotice(QStringLiteral("Restored"));
            } catch (const std::runtime_error&) {
                history->setNotice(QStringLiteral("That file is no Hermes backup. Nothing changed."));
            }
        });
    });
#endif
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, training,
                     [&gym, training, backUp, saved = gym.changes()](Qt::ApplicationState state) mutable {
        if (state == Qt::ApplicationActive) training->setDay(hermes::gymDay(QDateTime::currentDateTime()));
        else if (const std::int64_t now = gym.changes(); now != saved && backUp()) saved = now;
    });
    window.addTab(QStringLiteral("Gym"), training);
    QObject::connect(&window, &hermes::proof::ProofWindow::laidOut, training, [training](std::optional<double> top) {
        training->setTyping(top.has_value());
    });
    window.installEventFilter(new BackKey(training, &window));
    window.addTab(QStringLiteral("History"), history);
    auto* map = new hermes::proof::MapScreen;
    window.addTab(QStringLiteral("Map"), map);
    window.show(arguments.isSet(tab) ? arguments.value(tab).toInt() : arguments.isSet(replay) ? 0 : 1);
    window.resize(390, 844);
    window.QWindow::show();

    if (const auto workouts = gym.workouts(); arguments.isSet(open) && !workouts.empty()) {
        std::int64_t first = workouts.front().id;
        for (const auto& each : workouts)
            if (!gym.lastDay(each.id).isEmpty()) first = each.id;
        const QString part = arguments.value(open);
        const auto exercises = gym.exercises(first);
        if (part == QLatin1StringView("workout")) training->showWorkout(first);
        if (part == QLatin1StringView("account")) training->showAccount();
        if (part == QLatin1StringView("help")) training->showCoach();
        if (part == QLatin1StringView("edit")) training->showEdit(first);
        if (part == QLatin1StringView("library")) training->showLibrary(first, false);
        if (part == QLatin1StringView("exercise") && !exercises.empty()) training->showExercise(first, exercises.front().id);
    }
    if (arguments.isSet(ask)) {
        training->showCoach();
        coach.ask(QStringLiteral("Make my leg day shorter"), hermes::gymDay(QDateTime::currentDateTime()));
    }
    if (arguments.isSet(replay)) recorder.start();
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
