#include "corbel.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Corbel", text); }
}

CorbelProject readCorbel(const QString &path) {
    CorbelProject project;
    if (!QFileInfo(path).isFile()) {
        project.error = tr("The Corbel project %1 is not there any more.").arg(path);
        return project;
    }
    const QString connection = "corbel-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(path);
        db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=2000");
        if (!db.open()) {
            project.error = tr("Could not open %1: %2").arg(path, db.lastError().text());
        } else {
            QSqlQuery query(db);
            // Corbel's own schema, version 1: plans, and items pinned on them.
            if (!query.exec("SELECT value FROM meta WHERE key = 'name'")) {
                project.error = tr("%1 is not a Corbel project.").arg(QFileInfo(path).fileName());
            } else {
                project.name = query.next() ? query.value(0).toString() : QFileInfo(path).completeBaseName();
                if (query.exec("SELECT items.number, items.title, items.trade, items.assignee, plans.name, items.status"
                               " FROM items LEFT JOIN plans ON plans.id = items.plan_id ORDER BY items.number")) {
                    while (query.next())
                        project.items << PunchItem{query.value(0).toInt(), query.value(1).toString(),
                                                   query.value(2).toString(), query.value(3).toString(),
                                                   query.value(4).toString(), query.value(5).toInt()};
                    project.ok = true;
                } else {
                    project.error = tr("%1 is not a Corbel project.").arg(QFileInfo(path).fileName());
                }
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return project;
}
