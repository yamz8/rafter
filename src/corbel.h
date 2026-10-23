#pragma once

#include <QList>
#include <QString>

// A punch item as Corbel keeps it.
struct PunchItem {
    int number = 0;
    QString title;
    QString trade;
    QString assignee;
    QString floor;
    int status = 0;
};

// What a Corbel project holds, read without changing it: Corbel may have the
// same file open, and the punch list is Corbel's to edit.
struct CorbelProject {
    bool ok = false;
    QString name;
    QList<PunchItem> items;
    QString error;
};

CorbelProject readCorbel(const QString &path);
