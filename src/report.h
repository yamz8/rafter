#pragma once

#include <QDate>
#include <QString>

#include "store.h"

// The day's report: weather, crew, work done, delays, visitors, the linked
// punch items, and the photos.
bool writeDailyReport(const Store &store, const QDate &day, const QString &path, QString *error);

// A week from its first day: a summary of every day, then each day that has
// an entry or photos, as in the daily report.
bool writeWeeklyReport(const Store &store, const QDate &firstDay, const QString &path, QString *error);
