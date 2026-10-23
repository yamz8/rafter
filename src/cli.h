#pragma once

#include <QString>
#include <QStringList>

// The commands that work on a diary without a window, for scripts and agents.
bool isCliCommand(const char *argument);
QString cliSummary();
int runCli(const QStringList &arguments);
