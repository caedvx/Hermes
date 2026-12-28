// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"
#include "sets_screen.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>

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
    arguments.addOptions({replay, tab, keyboard});
    arguments.process(app);

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(folder);
    hermes::FixStore store(folder + QStringLiteral("/proof.db"));
    hermes::ReplaySource source(hermes::syntheticTrack(3600, 1000), 60);
    hermes::Recorder recorder(store, source);

    hermes::proof::ProofWindow window(recorder);
    auto* sets = new hermes::proof::SetsScreen;
    window.addTab(QStringLiteral("Sets"), sets);
    window.show(arguments.value(tab).toInt());
    window.resize(390, 844);
    window.QWindow::show();

    if (arguments.isSet(replay)) recorder.start();
    if (arguments.isSet(keyboard)) {
        sets->setKeyboardTop(sets->height() + 60 - arguments.value(keyboard).toDouble());
        sets->weightField(9)->focusField();
    }
    return QGuiApplication::exec();
}
