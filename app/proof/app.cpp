// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app.hpp"

#include "background.hpp"

#include "hermes/friends/friends_screen.hpp"
#include "hermes/gym/day_page.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/home_page.hpp"
#include "hermes/gym/share_row.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/history/history_page.hpp"
#include "hermes/history/records_page.hpp"
#include "hermes/phone.hpp"
#include "hermes/replay_source.hpp"
#include "hermes/run/events.hpp"
#include "hermes/run/format.hpp"
#include "hermes/run/records.hpp"
#include "hermes/run/run_page.hpp"
#include "hermes/run/run_screen.hpp"
#include "hermes/ui/theme/theme.hpp"
#if defined(Q_OS_ANDROID)
#include "hermes/android/android_source.hpp"
#elif defined(Q_OS_IOS)
#include "hermes/ios/ios_source.hpp"
#endif

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimer>

#include <algorithm>
#include <stdexcept>

namespace hermes::proof {

namespace {

constexpr char AUTO_PAUSE[] = "auto_pause";

QString today() { return gymDay(QDateTime::currentDateTime()); }

/// Where phone::saveToDownloads() puts a file, in words.
QString place() {
#if defined(Q_OS_ANDROID)
    return QStringLiteral("Download/Hermes");
#elif defined(Q_OS_IOS)
    return QStringLiteral("the Files app, On My iPhone, Hermes");
#else
    return QStringLiteral("Downloads/Hermes");
#endif
}

/// The newest run on disk, or a made-up one.
std::vector<Fix> replayed(const FixStore& store) {
    const auto runs = store.finished();
    return runs.empty() ? syntheticTrack(3600, 1000) : store.fixes(runs.front().id);
}

std::unique_ptr<LocationSource> makeSource(const FixStore& store, bool replay) {
#if defined(Q_OS_ANDROID)
    if (!replay) return std::make_unique<AndroidSource>();
#elif defined(Q_OS_IOS)
    if (!replay) return std::make_unique<IosSource>();
#endif
    Q_UNUSED(replay)
    return std::make_unique<ReplaySource>(replayed(store), 60);
}

/// Copies made before a restore, each under its own name; the newest three stay.
QString beforeRestore(const QString& folder) {
    const QDir dir(folder);
    const QStringList kept = dir.entryList({QStringLiteral("gym-before-restore-*.db")}, QDir::Files, QDir::Name | QDir::Reversed);
    for (qsizetype i = 2; i < kept.size(); ++i) QFile::remove(dir.filePath(kept[i]));
    return dir.filePath(QStringLiteral("gym-before-restore-%1.db").arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmsszzz"))));
}

}  // namespace

App::App(const QString& folder, const QUrl& server, bool replay)
    : runs(folder + QStringLiteral("/proof.db")),
      gym(folder + QStringLiteral("/gym.db")),
      account(folder + QStringLiteral("/account.json"), server),
      coach(gym, account),
      friends(account, runs, gym, folder + QStringLiteral("/friends.json")),
      rest(gym),
      source(makeSource(runs, replay)),
      recorder(runs, *source),
      folder_(folder),
      cache_(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)),
      backedUp_(changes()),
      scheme_(QGuiApplication::styleHints()->colorScheme()) {
    QDir().mkpath(cache_);
    gym::readUnit(gym);
    account.refresh();
    connect(&rest, &RestTimer::scheduled, this, [](qint64 end) { phone::restEndsAt(end); });
    connect(&recorder, &Recorder::changed, this, &App::shareFinished);
#if defined(Q_OS_ANDROID)
    if (auto* phone = qobject_cast<AndroidSource*>(source.get()))
        connect(&recorder, &Recorder::changed, phone, [this, phone] {
            if (const TrackReport report = recorder.report(); report.fixes > 0) phone->showProgress(run::progressText(report));
        });
#endif
    connect(&run::events(), &run::Events::changed, this, [this] {
        history->refresh();
        settle();
    });
    // Taking a share back loses its claps, so not while a deletion can still be undone.
    settling_.setSingleShot(true);
    settling_.setInterval(gym::UNDO_MS + 1000);
    connect(&settling_, &QTimer::timeout, this, [this] {
        if (settledAt_ != gym.changes()) return settle();
        friends.catchUp();
    });
    connect(&run::events(), &run::Events::sendGpx, this, &App::sendGpx);
    run::RunPage::setShareRowMaker([this](const Recording& run, QQuickItem* parent) {
        auto* row = new gym::ShareRow(friends, run.uid, [this, id = run.id] { friends.shareRun(id); }, parent);
        connect(row, &gym::ShareRow::openFriends, this, [this] { show(Part::Friends); });
        return row;
    });
    gym::DayPage::setShareRow([this](const QString& day, QQuickItem* parent) -> QQuickItem* {
        auto* row = new gym::ShareRow(friends, gym.uid(day), [this, day] { friends.shareDay(day); }, parent);
        connect(row, &gym::ShareRow::openFriends, this, [this] { show(Part::Friends); });
        return row;
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &App::stateChanged);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &App::follow);
    connect(&window, &ProofWindow::laidOut, this, [this](std::optional<double> keyboard) {
        if (training) training->setTyping(keyboard.has_value());
        if (people) people->setTyping(keyboard.has_value());
        if (std::exchange(typing_, keyboard.has_value()) && !typing_) QTimer::singleShot(0, this, &App::recolour);
    });
    window.installEventFilter(this);
    ui::type::setScale(phone::textScale());
    build();
}

App::~App() {
    run::RunPage::setShareRowMaker({});
    gym::DayPage::setShareRow({});
    disconnect(&window, nullptr, this, nullptr);
    // The screens use the services, which go before the window does.
    window.clear();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

void App::recolour() {
    // A phone may show both looks to itself while the app is away.
    const bool away = QGuiApplication::applicationState() != Qt::ApplicationActive;
    if (away || typing_ || training_ || recorder.active()) return;
    const bool light = scheme_ == Qt::ColorScheme::Light;
    const double before = ui::type::scale();
    ui::type::setScale(phone::textScale());
    if (light == ui::colors::light() && before == ui::type::scale()) return;
    ui::colors::useScheme(light);
    const int tab = window.shown();
    build();
    window.show(tab);
}

void App::build() {
    training = nullptr, record = nullptr, history = nullptr, people = nullptr;
    window.clear();
    training = new gym::GymScreen(gym, rest, account, coach, today());
    record = new run::RunScreen(runs, recorder);
    history = new gym::HistoryScreen(gym, [this] { return run::historyEntries(runs); });
    people = new friends::FriendsScreen(friends, account, gym);
    using gym::Sign;
    window.addTab(QStringLiteral("Today"), Sign::Day, training);
    window.addTab(QStringLiteral("Run"), Sign::Route, record);
    window.addTab(QStringLiteral("History"), Sign::Lines, history);
    window.addTab(QStringLiteral("Friends"), Sign::Friends, people);
    connectGym();
    connectRun();
    connectHistory();
    connectFriends();
}

void App::connectGym() {
    connect(training, &gym::GymScreen::backUp, this, [this] {
        const bool saved = backUp();
        training->setNotice(saved ? QStringLiteral("Backed up to %1").arg(place()) : QStringLiteral("The backup did not work"));
    });
    connect(training, &gym::GymScreen::restore, this, &App::restore);
    connect(training, &gym::GymScreen::importRuns, this, &App::importRuns);
    connect(training, &gym::GymScreen::exportAll, this, &App::exportEverything);
    connect(training, &gym::GymScreen::immersed, this, [this](bool on) {
        training_ = on;
        window.setImmersed(training, on);
        // Not from inside the page that is just being put away.
        if (!on) QTimer::singleShot(0, this, &App::recolour);
    });
    connect(training, &gym::GymScreen::sessionEnded, this, [this](const QString& day) {
        friends.dayEnded(day);
        settle();
    });
    training->setSharing({.shareAll = [this] { return friends.shareAll(); },
                          .setShareAll = [this](bool on) { friends.setShareAll(on); },
                          .homeCut = [this] { return friends.homeCut(); },
                          .setHomeCut = [this](int meters) { friends.setHomeCut(meters); }});
    training->setShareRow([this](const QString& day, QQuickItem* parent) -> QQuickItem* {
        auto* row = new gym::ShareRow(friends, gym.uid(day), [this, day] { friends.shareDay(day); }, parent);
        connect(row, &gym::ShareRow::openFriends, this, [this] { show(Part::Friends); });
        return row;
    });
}

void App::connectRun() {
    record->setAutoPause(gym.setting(AUTO_PAUSE, 1));
    connect(record, &QQuickItem::visibleChanged, this, [this] {
        if (record) record->setAutoPause(gym.setting(AUTO_PAUSE, 1));
    });
    connect(record, &run::RunScreen::immersed, this, [this](bool on) { window.setImmersed(record, on); });
#if defined(Q_OS_ANDROID)
    connect(record, &run::RunScreen::openSettings, this, [] { AndroidSource::openSettings(); });
#elif defined(Q_OS_IOS)
    connect(record, &run::RunScreen::openSettings, this, [] { IosSource::openSettings(); });
#endif
}

void App::connectHistory() {
    history->setCardioRecords([this] { return cardioRecords(); });
    // Pictures and bests of older runs come a little later.
    run::whenKnown(runs, history, [this] { QMetaObject::invokeMethod(history, &gym::HistoryScreen::refresh, Qt::QueuedConnection); });
}

void App::connectFriends() {
    connect(people, &friends::FriendsScreen::openAccount, this, [this] {
        show(Part::Gym);
        training->showAccount();
    });
    connect(people, &friends::FriendsScreen::openWorkout, this, [this](qint64 workout) {
        show(Part::Gym);
        training->showWorkout(workout);
    });
    connect(people, &friends::FriendsScreen::shareText, this, [](const QString& text) { phone::shareText(text); });
    connect(people, &friends::FriendsScreen::remind, this,
            [](int number, qint64 at, const QString& title, const QString& text) { phone::remindAt(number, at, title, text); });
    connect(people, &QQuickItem::visibleChanged, this, [this] {
        if (people && people->isVisible()) settle();
    });
}

gym::CardioRecords App::cardioRecords() {
    gym::CardioRecords all;
    for (const Sport sport : {Sport::Run, Sport::Ride, Sport::Walk, Sport::Hike}) {
        const run::Records best = run::records(runs, sport);
        all.complete = all.complete && best.complete;
        const auto add = [&](const QString& label, const std::optional<run::Record>& record, const QString& value) {
            if (!record) return;
            all.list.push_back({sport, label, value, record->day, [this, id = record->recording](const QString& from, QQuickItem* parent) -> gym::Page* {
                const auto run = runs.recording(id);
                return run ? new run::RunPage(runs, *run, from, parent) : nullptr;
            }});
        };
        const auto of = [](const std::optional<run::Record>& record) { return record ? record->value : 0; };
        for (std::size_t i = 0; i < best.fastest.size(); ++i)
            add(QString::fromLatin1(run::efforts()[i].name), best.fastest[i], run::timeText(std::llround(of(best.fastest[i]))));
        add(QStringLiteral("Farthest"), best.farthest, QStringLiteral("%1 km").arg(run::kmText(of(best.farthest))));
        add(QStringLiteral("Longest"), best.longest, run::timeText(std::llround(of(best.longest))));
        add(QStringLiteral("Most climb"), best.mostClimb, run::heightText(of(best.mostClimb)));
    }
    return all;
}

void App::copyAll(const QString& path) const {
    gym.copyTo(path);
    runs.copyInto(path);
}

bool App::backUp() {
    const QString copy = folder_ + QStringLiteral("/gym-backup.db");
    try {
        copyAll(copy);
        return phone::saveToDownloads(copy, QStringLiteral("hermes-gym.db"));
    } catch (const std::runtime_error&) {
        return false;
    }
}

void App::restore() {
    if (runs.unfinished()) return training->setNotice(QStringLiteral("Finish your run first"));
    const QString picked = folder_ + QStringLiteral("/gym-picked.db");
    phone::pickFile(picked, [this, picked](bool copied) {
        if (!copied) return training->setNotice(QStringLiteral("That file could not be opened. Nothing changed."));
        try {
            copyAll(beforeRestore(folder_));
        } catch (const std::runtime_error&) {
            return training->setNotice(QStringLiteral("There is no room to keep a copy of what is here now. Nothing changed."));
        }
        const std::size_t had = runs.finished().size();
        try {
            // Only adds, so when it fails, or the gym log after it, nothing here is lost.
            runs.addFrom(picked);
            gym.replaceFrom(picked);
        } catch (const std::runtime_error&) {
            history->rebuild();
            return training->setNotice(runs.finished().size() == had
                ? QStringLiteral("That file is no Hermes backup, or it is damaged. Nothing changed.")
                : QStringLiteral("That file is damaged. Its runs were added, your gym log is as it was."));
        }
        gym::readUnit(gym);
        rest.reload();
        training->showHome();
        history->rebuild();
        training->setNotice(QStringLiteral("Restored"));
        training->showSettings();
    });
}

void App::importRuns() {
    if (importing_) return training->setNotice(QStringLiteral("Still reading the files from before"));
    const QString folder = cache_ + QStringLiteral("/import");
    QDir(folder).removeRecursively();
    QDir().mkpath(folder);
    phone::pickFiles(folder, [this, folder](const QStringList& paths) {
        if (paths.empty()) return training->setNotice(QStringLiteral("None of those files could be opened"));
        if (importing_) return;
        importing_ = true;
        training->setNotice(QStringLiteral("Reading. You can go on using Hermes."));
        importInBackground(this, folder_ + QStringLiteral("/proof.db"), paths, [this, folder](const ImportReport& report) {
            importing_ = false;
            QDir(folder).removeRecursively();
            training->setNotice(wordsFor(report));
            if (report.added == 0) return;
            backUp();
            history->rebuild();
            run::whenKnown(runs, history, [this] { QMetaObject::invokeMethod(history, &gym::HistoryScreen::refresh, Qt::QueuedConnection); });
        });
    });
}

void App::exportEverything() {
    const QString name = QStringLiteral("hermes-%1.zip").arg(QDate::currentDate().toString(Qt::ISODate));
    const QString path = cache_ + u'/' + name;
    training->setNotice(QStringLiteral("Writing the export"));
    exportInBackground(this, folder_ + QStringLiteral("/proof.db"), folder_ + QStringLiteral("/gym.db"), path, [this, path, name](bool worked) {
        const bool saved = worked && phone::saveToDownloads(path, name);
        QFile::remove(path);
        training->setNotice(saved ? QStringLiteral("%1 is in %2").arg(name, place()) : QStringLiteral("The export did not work"));
    });
}

void App::sendGpx(std::int64_t id) {
    const auto run = runs.recording(id);
    if (!run) return;
    const QString path = cache_ + QStringLiteral("/hermes-%1.gpx").arg(QDateTime::fromMSecsSinceEpoch(run->startMs).toString(QStringLiteral("yyyy-MM-dd-HHmm")));
    try {
        exportGpx(runs, *run, path);
    } catch (const std::runtime_error&) {
        return;
    }
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    phone::shareFile(path, QStringLiteral("application/gpx+xml"));
#else
    phone::saveToDownloads(path, QFileInfo(path).fileName());
#endif
}

void App::shareFinished() {
    if (recorder.active()) {
        if (!recording_) recording_ = runs.unfinished();
        return;
    }
    const auto ended = std::exchange(recording_, std::nullopt);
    // One that never moved is gone.
    if (const auto run = ended ? runs.recording(*ended) : std::nullopt; run) friends.runEnded(run->id);
    // Not from inside the screen that is just being put away.
    if (ended) QTimer::singleShot(0, this, &App::recolour);
}

void App::stateChanged(Qt::ApplicationState state) {
    if (state == Qt::ApplicationActive) {
        recolour();
        return training->setDay(today());
    }
    if (state == Qt::ApplicationInactive) return;
    settle();
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    // A run under way is not in the backup, which would only cost the runner battery.
    if (const std::int64_t now = changes(); !recorder.active() && now != backedUp_ && backUp()) backedUp_ = now;
#endif
}

bool App::eventFilter(QObject*, QEvent* event) {
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
    const int key = static_cast<QKeyEvent*>(event)->key();
    if (key != Qt::Key_Back && key != Qt::Key_Escape) return false;
    const auto back = [&](auto* screen) {
        if (!screen || !screen->isVisible() || !screen->canGoBack()) return false;
        if (event->type() == QEvent::KeyRelease) screen->goBack();
        return true;
    };
    if (!back(training) && !back(record) && !back(history) && !back(people)) return false;
    event->accept();
    return true;
}

void App::open(const QString& part) {
    const auto is = [&part](const char* name) { return part == QLatin1StringView(name); };
    if (is("settings")) training->showSettings();
    if (is("account")) training->showAccount();
    if (is("help")) training->showCoach();
    if (is("rest")) rest.start();
    if (is("run") || is("records") || is("day")) show(Part::History);
    if (is("records")) history->showRecords();
    if (is("day"))
        if (const auto days = gym.history(1); !days.empty()) history->showDay(days.front().day);
    if (is("run"))
        if (const auto entries = run::historyEntries(runs); !entries.empty()) history->showEntry(entries.front());
    if (is("paused")) QTimer::singleShot(3000, &recorder, &Recorder::pause);
    if (gym.workouts().empty()) return;
    const std::int64_t first = gym::nextWorkout(gym, today());
    if (is("workout")) training->showWorkout(first);
    if (is("edit")) training->showEdit(first);
    if (is("library")) training->showLibrary(first, false);
    if (is("summary")) training->showSummary(first);
    const auto exercises = gym.exercises(first);
    if ((!is("exercise") && !is("rest")) || exercises.empty()) return;
    const auto left = std::ranges::find_if(exercises, [this](const GymExercise& each) { return std::ssize(gym.sets(today(), each.id)) < each.sets; });
    training->showExercise(first, left == exercises.end() ? exercises.front().id : left->id);
}

}  // namespace hermes::proof
