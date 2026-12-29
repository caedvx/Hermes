// SPDX-License-Identifier: AGPL-3.0-or-later
#include "map_screen.hpp"
#include "proof_window.hpp"

#include "hermes/coach.hpp"
#include "hermes/fix_store.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/history_page.hpp"
#include "hermes/gym/home_page.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/map/map_style.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/run/format.hpp"
#include "hermes/run/run_page.hpp"
#include "hermes/run/run_screen.hpp"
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
#include <tuple>

namespace {

/// The phone's back key goes one page back before it leaves the app.
template <typename... Screens>
class BackKey : public QObject {
public:
    explicit BackKey(QObject* parent, Screens*... screens) : QObject(parent), screens_(screens...) {}
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key != Qt::Key_Back && key != Qt::Key_Escape) return false;
        const auto back = [&](auto* screen) {
            if (!screen->isVisible() || !screen->canGoBack()) return false;
            if (event->type() == QEvent::KeyRelease) screen->goBack();
            return true;
        };
        if (!std::apply([&](auto*... each) { return (back(each) || ...); }, screens_)) return false;
        event->accept();
        return true;
    }

private:
    std::tuple<Screens*...> screens_;
};

/// The newest run on disk, or a made-up one.
std::vector<hermes::Fix> replayed(const hermes::FixStore& store) {
    const auto runs = store.finished();
    return runs.empty() ? hermes::syntheticTrack(3600, 1000) : store.fixes(runs.front().id);
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("hermes-proof"));
    hermes::ui::type::loadFonts();

    QCommandLineParser arguments;
    arguments.addHelpOption();
    const QCommandLineOption replay(QStringLiteral("replay"), QStringLiteral("Run the last run again, or a made-up one, 60 times as fast."));
    const QCommandLineOption tab(QStringLiteral("tab"), QStringLiteral("Open this tab first."), QStringLiteral("number"));
    const QCommandLineOption open(QStringLiteral("open"), QStringLiteral("Open this part of a workout already used: workout, "
                                                                         "exercise, rest, summary, settings, edit, library, account or help; "
                                                                         "or run, the newest one in the history, or paused, with --replay."), QStringLiteral("part"));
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
    if (!source) source = std::make_unique<hermes::ReplaySource>(replayed(store), 60);
    hermes::Recorder recorder(store, *source);

    hermes::proof::ProofWindow window;
    auto* record = new hermes::run::RunScreen(store, recorder);
#if defined(Q_OS_ANDROID)
    QObject::connect(record, &hermes::run::RunScreen::openSettings, [] { hermes::AndroidSource::openSettings(); });
    if (auto* phone = qobject_cast<hermes::AndroidSource*>(source.get()))
        QObject::connect(&recorder, &hermes::Recorder::changed, phone, [&recorder, phone] {
            const hermes::TrackReport report = recorder.report();
            if (report.fixes > 0) phone->showProgress(hermes::run::progressText(report));
        });
#elif defined(Q_OS_IOS)
    QObject::connect(record, &hermes::run::RunScreen::openSettings, [] { hermes::IosSource::openSettings(); });
#endif
    hermes::GymStore gym(folder + QStringLiteral("/gym.db"));
    hermes::RestTimer rest(gym);
    hermes::Account account(folder + QStringLiteral("/account.json"),
                            arguments.isSet(server) ? QUrl(arguments.value(server)) : hermes::Account::home());
    account.refresh();
    hermes::Coach coach(gym, account);
    auto* training = new hermes::gym::GymScreen(gym, rest, account, coach, hermes::gymDay(QDateTime::currentDateTime()));
    auto* history = new hermes::gym::HistoryScreen(gym, [&store] { return hermes::run::historyEntries(store); });
    const auto copyAll = [&gym, &store](const QString& path) {
        gym.copyTo(path);
        store.copyInto(path);
    };
    const auto backUp = [copyAll, folder, training] {
        const QString copy = folder + QStringLiteral("/gym-backup.db");
        bool saved = false;
        try {
            copyAll(copy);
#if defined(Q_OS_ANDROID)
            saved = hermes::phone::saveToDownloads(copy, QStringLiteral("hermes-gym.db"));
            training->setNotice(saved ? QStringLiteral("Backed up to Download/Hermes")
                                     : QStringLiteral("The phone refused the backup"));
#else
            saved = true;
            training->setNotice(QStringLiteral("Backed up to %1").arg(copy));
#endif
        } catch (const std::runtime_error&) {
            training->setNotice(QStringLiteral("Backup failed"));
        }
        return saved;
    };
    QObject::connect(training, &hermes::gym::GymScreen::backUp, training, backUp);
#if defined(Q_OS_ANDROID)
    QObject::connect(&rest, &hermes::RestTimer::scheduled, [](qint64 end) { hermes::phone::restEndsAt(end); });
    QObject::connect(training, &hermes::gym::GymScreen::restore, training, [&gym, &store, copyAll, folder, history, training] {
        if (store.unfinished()) return training->setNotice(QStringLiteral("Finish your run first"));
        const QString picked = folder + QStringLiteral("/gym-picked.db");
        hermes::phone::pickFile(picked, [&gym, &store, copyAll, folder, history, training, picked](bool copied) {
            try {
                if (!copied) throw std::runtime_error("not copied");
                copyAll(folder + QStringLiteral("/gym-before-restore.db"));
                gym.replaceFrom(picked);
                store.addFrom(picked);
                training->showHome();
                history->rebuild();
                training->setNotice(QStringLiteral("Restored"));
                training->showSettings();
            } catch (const std::runtime_error&) {
                training->setNotice(QStringLiteral("That file is no Hermes backup. Nothing changed."));
            }
        });
    });
#endif
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, training,
                     [&gym, &store, training, backUp, saved = gym.changes() + store.changes()](Qt::ApplicationState state) mutable {
        if (state == Qt::ApplicationActive) training->setDay(hermes::gymDay(QDateTime::currentDateTime()));
        // A run under way is not in the backup yet and would only cost the runner battery.
        else if (const std::int64_t now = gym.changes() + store.changes(); !store.unfinished() && now != saved && backUp()) saved = now;
    });
    using hermes::gym::Sign;
    window.addTab(QStringLiteral("Today"), Sign::Day, training);
    window.addTab(QStringLiteral("Run"), Sign::Route, record);
    QObject::connect(training, &hermes::gym::GymScreen::immersed, &window, [&window, training](bool on) { window.setImmersed(training, on); });
    QObject::connect(record, &hermes::run::RunScreen::immersed, &window, [&window, record](bool on) { window.setImmersed(record, on); });
    QObject::connect(&window, &hermes::proof::ProofWindow::laidOut, training, [training](std::optional<double> top) {
        training->setTyping(top.has_value());
    });
    window.installEventFilter(new BackKey(&window, training, record, history));
    window.addTab(QStringLiteral("History"), Sign::Lines, history);
    auto* map = new hermes::proof::MapScreen;
    window.addTab(QStringLiteral("Map"), Sign::Streets, map);
    window.show(arguments.isSet(tab) ? arguments.value(tab).toInt() : arguments.isSet(replay) ? 1 : 0);
    window.resize(390, 844);
    window.QWindow::show();

    if (const auto workouts = gym.workouts(); arguments.isSet(open) && !workouts.empty()) {
        const QString today = hermes::gymDay(QDateTime::currentDateTime());
        const std::int64_t first = hermes::gym::nextWorkout(gym, today);
        const QString part = arguments.value(open);
        const auto exercises = gym.exercises(first);
        if (part == QLatin1StringView("workout")) training->showWorkout(first);
        if (part == QLatin1StringView("account")) training->showAccount();
        if (part == QLatin1StringView("help")) training->showCoach();
        if (part == QLatin1StringView("edit")) training->showEdit(first);
        if (part == QLatin1StringView("library")) training->showLibrary(first, false);
        if (part == QLatin1StringView("settings")) training->showSettings();
        if (part == QLatin1StringView("summary")) training->showSummary(first);
        if (part == QLatin1StringView("rest")) rest.start();
        if ((part == QLatin1StringView("exercise") || part == QLatin1StringView("rest")) && !exercises.empty()) {
            std::int64_t next = exercises.front().id;
            for (const auto& each : exercises)
                if (std::ssize(gym.sets(today, each.id)) < each.sets) {
                    next = each.id;
                    break;
                }
            training->showExercise(first, next);
        }
    }
    if (arguments.value(open) == QLatin1StringView("run"))
        if (const auto runs = hermes::run::historyEntries(store); !runs.empty()) {
            window.show(2);
            history->showEntry(runs.front());
        }
    if (arguments.value(open) == QLatin1StringView("paused")) QTimer::singleShot(3000, &recorder, &hermes::Recorder::pause);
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
