// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"

#include <QCoreApplication>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    hermes::FixStore store(QCoreApplication::arguments().at(1));
    const std::int64_t id = store.begin(0);
    for (std::int64_t i = 1;; ++i) {
        store.append(id, hermes::Fix{.timeMs = i, .accuracy = 1});
        std::printf("%lld\n", static_cast<long long>(i));
        std::fflush(stdout);
    }
}
