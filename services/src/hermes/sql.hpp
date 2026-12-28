// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <stdexcept>

namespace hermes::sql {

[[noreturn]] inline void fail(const QSqlError& error) { throw std::runtime_error(error.text().toStdString()); }

inline QSqlQuery run(const QString& connection, const char* sql, const QVariantList& values = {}) {
    QSqlQuery query(QSqlDatabase::database(connection));
    if (!query.prepare(QString::fromLatin1(sql))) fail(query.lastError());
    for (const QVariant& value : values) query.addBindValue(value);
    if (!query.exec()) fail(query.lastError());
    return query;
}

template <typename Act>
void transaction(const QString& connection, Act act) {
    run(connection, "BEGIN IMMEDIATE");
    try {
        act();
        run(connection, "COMMIT");
    } catch (...) {
        QSqlQuery(QSqlDatabase::database(connection)).exec("ROLLBACK");
        throw;
    }
}

}  // namespace hermes::sql
