// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"

#include <QProcess>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("a killed app loses nothing it had stored") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    QProcess child;
    child.start(KILL_CHILD, {path});
    REQUIRE(child.waitForStarted());
    QByteArray out;
    while (out.count('\n') < 200) {
        REQUIRE(child.waitForReadyRead(10'000));
        out += child.readAll();
    }
    child.kill();
    REQUIRE(child.waitForFinished());
    out += child.readAll();
    const qsizetype lastEnd = out.lastIndexOf('\n');
    const qsizetype before = out.lastIndexOf('\n', lastEnd - 1);
    const auto reported = out.mid(before + 1, lastEnd - before - 1).toLongLong();
    REQUIRE(reported >= 200);

    hermes::FixStore store(path);
    const auto id = store.unfinished();
    REQUIRE(id.has_value());
    const auto fixes = store.fixes(*id);
    REQUIRE(static_cast<long long>(fixes.size()) >= reported);
    for (std::size_t i = 0; i < fixes.size(); ++i) REQUIRE(fixes[i].timeMs == static_cast<std::int64_t>(i) + 1);
}
