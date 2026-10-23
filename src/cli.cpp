#include "cli.h"

#include "backend.h"
#include "corbel.h"
#include "photoimport.h"
#include "report.h"
#include "store.h"
#include "weather.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <cmath>
#include <cstdio>

namespace {
const QStringList Commands = {"new",    "days",   "show",   "log",    "crew",  "delay", "visitor", "photos",
                              "corbel", "link",   "unlink", "search", "export", "skill", "help"};

void print(FILE *stream, const QString &text) { fprintf(stream, "%s\n", qPrintable(text)); }
void print(const QJsonObject &object) { fprintf(stdout, "%s", QJsonDocument(object).toJson().constData()); }
int fail(const QString &message) {
    print(stderr, message);
    return 1;
}

// today, yesterday, or YYYY-MM-DD.
QDate parseDay(const QString &value) {
    const QString text = value.trimmed().toLower();
    if (text.isEmpty() || text == "today")
        return QDate::currentDate();
    if (text == "yesterday")
        return QDate::currentDate().addDays(-1);
    return QDate::fromString(text, Qt::ISODate);
}

QJsonValue optional(double value) { return std::isnan(value) ? QJsonValue() : QJsonValue(value); }

QJsonObject toJson(const Store &store, const Entry &entry) {
    QJsonArray crew, delays, visitors, links, photos;
    for (const auto &row : entry.crew)
        crew << QJsonObject{{"trade", row.trade}, {"company", row.company}, {"workers", row.workers}, {"hours", row.hours}};
    for (const auto &row : entry.delays)
        delays << QJsonObject{{"cause", row.cause}, {"hours", row.hours}, {"description", row.description}};
    for (const auto &row : entry.visitors)
        visitors << QJsonObject{{"name", row.name}, {"company", row.company}, {"purpose", row.purpose}};
    for (const auto &row : entry.links)
        links << QJsonObject{{"number", row.number}, {"title", row.title}, {"trade", row.trade}};
    for (const auto &photo : store.photos(entry.day))
        photos << QJsonObject{{"id", photo.id},
                              {"name", photo.name},
                              {"taken", photo.taken.isValid() ? QJsonValue(photo.taken.toString(Qt::ISODate)) : QJsonValue()},
                              {"caption", photo.caption}};
    return {{"day", entry.day.toString(Qt::ISODate)},
            {"weather", entry.weather >= 0 ? QJsonValue(weatherKey(entry.weather)) : QJsonValue()},
            {"high", optional(entry.high)},
            {"low", optional(entry.low)},
            {"weatherNote", entry.weatherNote},
            {"work", entry.work},
            {"crew", crew},
            {"workers", entry.workers()},
            {"workerHours", entry.crewHours()},
            {"delays", delays},
            {"delayHours", entry.delayHours()},
            {"visitors", visitors},
            {"punchItems", links},
            {"photos", photos}};
}

QString describe(const Store &store, const Entry &entry) {
    QStringList lines{entry.day.toString(Qt::ISODate)};
    QStringList weather{weatherKey(entry.weather)};
    if (!std::isnan(entry.high) || !std::isnan(entry.low))
        weather << QString("%1/%2%3")
                       .arg(std::isnan(entry.high) ? "-" : QString::number(entry.high))
                       .arg(std::isnan(entry.low) ? "-" : QString::number(entry.low))
                       .arg(temperatureUnit(store.imperial()));
    weather << entry.weatherNote;
    weather.removeAll(QString());
    if (!weather.isEmpty())
        lines << "Weather: " + weather.join(", ");
    for (const auto &row : entry.crew)
        lines << QString("Crew: %1, %2 — %3 × %4 h").arg(row.trade, row.company).arg(row.workers).arg(row.hours);
    if (!entry.work.isEmpty())
        lines << "Work: " + entry.work;
    for (const auto &row : entry.delays)
        lines << QString("Delay: %1, %2 h — %3").arg(row.cause).arg(row.hours).arg(row.description);
    for (const auto &row : entry.visitors)
        lines << QString("Visitor: %1, %2 — %3").arg(row.name, row.company, row.purpose);
    for (const auto &row : entry.links)
        lines << QString("Punch item: #%1 %2").arg(row.number).arg(row.title);
    const int photos = store.photos(entry.day).size();
    if (photos)
        lines << QString("Photos: %1").arg(photos);
    return lines.join("\n");
}

struct Command {
    QCommandLineParser parser;
    Command(const QString &name, const QString &description, const QStringList &extra = {}) {
        parser.setApplicationDescription(description);
        parser.addHelpOption();
        parser.addPositionalArgument(name, description, name);
        parser.addPositionalArgument("diary", "Rafter diary file", "<diary.rafter>");
        for (const auto &argument : extra)
            parser.addPositionalArgument(argument, argument, "<" + argument + ">");
        parser.addOption({"json", "Print the result as JSON"});
    }
    void option(const QString &name, const QString &description, const QString &value = {}) {
        parser.addOption(value.isEmpty() ? QCommandLineOption(name, description)
                                         : QCommandLineOption(name, description, value));
    }
    bool json() const { return parser.isSet("json"); }
    QString value(const QString &name) const { return parser.value(name); }
    bool isSet(const QString &name) const { return parser.isSet(name); }
    QString argument(int index) const { return parser.positionalArguments().value(index); }
    bool open(Store &store) const {
        if (argument(1).isEmpty()) {
            print(stderr, "Name a Rafter diary.");
            return false;
        }
        if (!store.open(argument(1))) {
            print(stderr, store.error());
            return false;
        }
        return true;
    }
    bool day(int index, QDate *day) const {
        *day = parseDay(argument(index));
        if (!day->isValid()) {
            print(stderr, QString("%1 is not a day; use YYYY-MM-DD, today, or yesterday.").arg(argument(index)));
            return false;
        }
        return true;
    }
    bool number(const QString &name, double *value, double minimum, double maximum) const {
        bool ok = false;
        *value = parser.value(name).toDouble(&ok);
        if (!ok || *value < minimum || *value > maximum) {
            print(stderr, QString("--%1 is a number from %2 to %3.").arg(name).arg(minimum).arg(maximum));
            return false;
        }
        return true;
    }
};

// Saves the entry and prints it the way every changing command does.
int saved(const Command &command, Store &store, Entry &entry, const QString &message) {
    if (!store.saveEntry(entry))
        return fail(store.error());
    if (command.json())
        print({{"ok", true}, {"entry", toJson(store, store.entry(entry.day))}});
    else
        print(stdout, message);
    return 0;
}

int newDiary(const QStringList &arguments) {
    Command command("new", "Create a diary.");
    command.option("name", "Project name (default: the file name)", "name");
    command.option("units", "metric (°C) or imperial (°F)", "units");
    command.option("corbel", "Corbel project whose punch items entries link to", "file");
    command.parser.process(arguments);
    QString path = command.argument(1);
    if (path.isEmpty())
        return fail("Name the diary file to create.");
    if (!path.endsWith(".rafter"))
        path += ".rafter";
    const QString units = command.value("units").toLower();
    if (!units.isEmpty() && units != "metric" && units != "imperial")
        return fail("--units is metric or imperial.");
    if (command.isSet("corbel")) {
        const CorbelProject corbel = readCorbel(command.value("corbel"));
        if (!corbel.ok)
            return fail(corbel.error);
    }
    const bool imperial = units.isEmpty() ? QLocale::system().measurementSystem() == QLocale::ImperialUSSystem
                                          : units == "imperial";
    Store store;
    const QString name = command.value("name").isEmpty() ? QFileInfo(path).completeBaseName() : command.value("name");
    if (!store.create(path, name, imperial))
        return fail(store.error());
    if (command.isSet("corbel"))
        store.setMeta("corbel", QFileInfo(command.value("corbel")).absoluteFilePath());
    if (command.json())
        print({{"ok", true}, {"diary", store.path()}, {"name", name}, {"units", imperial ? "imperial" : "metric"}});
    else
        print(stdout, QString("Created %1").arg(store.path()));
    return 0;
}

int days(const QStringList &arguments) {
    Command command("days", "List the days that have an entry or photos.");
    command.option("from", "First day, YYYY-MM-DD", "day");
    command.option("to", "Last day, YYYY-MM-DD", "day");
    command.parser.process(arguments);
    Store store;
    if (!command.open(store))
        return 1;
    const QDate from = command.isSet("from") ? parseDay(command.value("from")) : QDate();
    const QDate to = command.isSet("to") ? parseDay(command.value("to")) : QDate();
    if ((command.isSet("from") && !from.isValid()) || (command.isSet("to") && !to.isValid()))
        return fail("--from and --to take a day as YYYY-MM-DD.");
    const auto counts = store.photoCounts();
    QJsonArray list;
    for (const auto &day : store.days()) {
        if ((from.isValid() && day < from) || (to.isValid() && day > to))
            continue;
        const Entry entry = store.entry(day);
        list << QJsonObject{{"day", day.toString(Qt::ISODate)},
                            {"weather", entry.weather >= 0 ? QJsonValue(weatherKey(entry.weather)) : QJsonValue()},
                            {"workers", entry.workers()},
                            {"workerHours", entry.crewHours()},
                            {"delayHours", entry.delayHours()},
                            {"photos", counts.value(day)}};
        if (!command.json())
            print(stdout, QString("%1  %2  %3 workers  %4 delay h  %5 photos")
                              .arg(day.toString(Qt::ISODate), weatherKey(entry.weather).leftJustified(13))
                              .arg(entry.workers())
                              .arg(entry.delayHours())
                              .arg(counts.value(day)));
    }
    if (command.json())
        print({{"ok", true}, {"name", store.name()}, {"days", list}});
    return 0;
}

int show(const QStringList &arguments) {
    Command command("show", "Show one day's entry.", {"day"});
    command.parser.process(arguments);
    Store store;
    QDate day;
    if (!command.open(store) || !command.day(2, &day))
        return 1;
    const Entry entry = store.entry(day);
    if (command.json())
        print({{"ok", true}, {"entry", toJson(store, entry)}});
    else
        print(stdout, describe(store, entry));
    return 0;
}

int log(const QStringList &arguments) {
    Command command("log", "Write a day's weather and work done.", {"day"});
    command.option("weather", "clear, partly-cloudy, overcast, rain, storm, snow, fog, or wind (empty clears it)", "sky");
    command.option("high", "High temperature in the diary's unit (empty clears it)", "degrees");
    command.option("low", "Low temperature in the diary's unit (empty clears it)", "degrees");
    command.option("weather-note", "A note on the weather", "text");
    command.option("work", "The work done, replacing what is there", "text");
    command.option("append", "A line to add to the work done", "text");
    command.parser.process(arguments);
    Store store;
    QDate day;
    if (!command.open(store) || !command.day(2, &day))
        return 1;
    Entry entry = store.entry(day);
    if (command.isSet("weather")) {
        entry.weather = command.value("weather").isEmpty() ? -1 : weatherFromKey(command.value("weather"));
        if (!command.value("weather").isEmpty() && entry.weather < 0)
            return fail("--weather is clear, partly-cloudy, overcast, rain, storm, snow, fog, or wind.");
    }
    for (const char *name : {"high", "low"})
        if (command.isSet(name)) {
            double value = qQNaN();
            if (!command.value(name).isEmpty() && !command.number(name, &value, -80, 160))
                return 1;
            (QString(name) == "high" ? entry.high : entry.low) = value;
        }
    if (command.isSet("weather-note"))
        entry.weatherNote = command.value("weather-note").trimmed();
    if (command.isSet("work"))
        entry.work = command.value("work");
    if (command.isSet("append"))
        entry.work = entry.work.trimmed().isEmpty() ? command.value("append")
                                                    : entry.work.trimmed() + "\n" + command.value("append");
    return saved(command, store, entry, QString("Updated %1").arg(day.toString(Qt::ISODate)));
}

int crew(const QStringList &arguments) {
    Command command("crew", "Add a crew to a day, or with --remove take one off.", {"day"});
    command.option("trade", "Trade, e.g. Electrical", "trade");
    command.option("company", "Company or subcontractor", "name");
    command.option("workers", "How many people (default 1)", "count");
    command.option("hours", "Hours each worked (default 8)", "hours");
    command.option("remove", "Remove the crew with this trade and company instead");
    command.parser.process(arguments);
    Store store;
    QDate day;
    if (!command.open(store) || !command.day(2, &day))
        return 1;
    Entry entry = store.entry(day);
    const QString trade = command.value("trade").trimmed(), company = command.value("company").trimmed();
    if (trade.isEmpty() && company.isEmpty())
        return fail("Give the crew a --trade or a --company.");
    if (command.isSet("remove")) {
        const auto removed = entry.crew.removeIf([&](const CrewRow &row) {
            return (trade.isEmpty() || row.trade == trade) && (company.isEmpty() || row.company == company);
        });
        if (!removed)
            return fail("No crew like that on " + day.toString(Qt::ISODate));
        return saved(command, store, entry, QString("Removed %1 crew").arg(removed));
    }
    double workers = 1, hours = 8;
    if (command.isSet("workers") && !command.number("workers", &workers, 0, 9999))
        return 1;
    if (command.isSet("hours") && !command.number("hours", &hours, 0, 24))
        return 1;
    entry.crew << CrewRow{0, trade, company, int(std::lround(workers)), hours};
    return saved(command, store, entry, QString("Added %1 crew on %2").arg(trade.isEmpty() ? company : trade, day.toString(Qt::ISODate)));
}

int delay(const QStringList &arguments) {
    Command command("delay", "Record a delay on a day.", {"day"});
    command.option("cause", "What held work up, e.g. Weather", "cause");
    command.option("hours", "Hours lost", "hours");
    command.option("note", "What happened", "text");
    command.parser.process(arguments);
    Store store;
    QDate day;
    if (!command.open(store) || !command.day(2, &day))
        return 1;
    Entry entry = store.entry(day);
    double hours = 0;
    if (command.isSet("hours") && !command.number("hours", &hours, 0, 24))
        return 1;
    if (command.value("cause").trimmed().isEmpty())
        return fail("Give the delay a --cause.");
    entry.delays << DelayRow{0, command.value("cause").trimmed(), hours, command.value("note").trimmed()};
    return saved(command, store, entry, QString("Added a delay on %1").arg(day.toString(Qt::ISODate)));
}

int visitor(const QStringList &arguments) {
    Command command("visitor", "Record a visitor on a day.", {"day"});
    command.option("name", "Who visited", "name");
    command.option("company", "Their company or authority", "name");
    command.option("purpose", "Why they came, e.g. Inspection", "text");
    command.parser.process(arguments);
    Store store;
    QDate day;
    if (!command.open(store) || !command.day(2, &day))
        return 1;
    if (command.value("name").trimmed().isEmpty())
        return fail("Give the visitor a --name.");
    Entry entry = store.entry(day);
    entry.visitors << VisitorRow{0, command.value("name").trimmed(), command.value("company").trimmed(),
                                 command.value("purpose").trimmed()};
    return saved(command, store, entry, QString("Added a visitor on %1").arg(day.toString(Qt::ISODate)));
}

int photos(const QStringList &arguments) {
    Command command("photos", "Add photos, each to the day it was taken.", {"files..."});
    command.option("day", "Day for photos that don't say when they were taken (default today)", "day");
    command.option("caption", "Caption for every photo added", "text");
    command.parser.process(arguments);
    Store store;
    if (!command.open(store))
        return 1;
    const QStringList files = command.parser.positionalArguments().mid(2);
    if (files.isEmpty())
        return fail("Name the photos to add.");
    const QDate fallback = parseDay(command.value("day"));
    if (!fallback.isValid())
        return fail("--day takes a day as YYYY-MM-DD.");
    QJsonArray added;
    int failures = 0;
    for (const auto &file : files) {
        QString error;
        const ImportedPhoto photo = loadPhoto(file, &error);
        if (photo.jpeg.isEmpty()) {
            print(stderr, error);
            ++failures;
            continue;
        }
        const QDate day = photo.taken.isValid() ? photo.taken.date() : fallback;
        const int id = store.addPhoto(Photo{0, day, QFileInfo(file).fileName(), photo.taken, command.value("caption")}, photo.jpeg);
        if (!id) {
            print(stderr, store.error());
            ++failures;
            continue;
        }
        added << QJsonObject{{"id", id}, {"name", QFileInfo(file).fileName()}, {"day", day.toString(Qt::ISODate)}};
        if (!command.json())
            print(stdout, QString("%1 → %2").arg(QFileInfo(file).fileName(), day.toString(Qt::ISODate)));
    }
    if (command.json())
        print({{"ok", failures == 0}, {"photos", added}});
    return failures ? 1 : 0;
}

int corbel(const QStringList &arguments) {
    Command command("corbel", "Link the diary to a Corbel project, or list its punch items.");
    command.option("set", "Corbel project to link to", "file");
    command.option("clear", "Unlink the Corbel project");
    command.parser.process(arguments);
    Store store;
    if (!command.open(store))
        return 1;
    if (command.isSet("clear")) {
        store.setMeta("corbel", {});
        print(stdout, "Unlinked the Corbel project");
        return 0;
    }
    if (command.isSet("set")) {
        const CorbelProject project = readCorbel(command.value("set"));
        if (!project.ok)
            return fail(project.error);
        store.setMeta("corbel", QFileInfo(command.value("set")).absoluteFilePath());
    }
    if (store.corbelPath().isEmpty())
        return fail("The diary has no Corbel project; link one with --set file.corbel.");
    const CorbelProject project = readCorbel(store.corbelPath());
    if (!project.ok)
        return fail(project.error);
    QJsonArray items;
    const char *statuses[] = {"open", "progress", "done"};
    for (const auto &item : project.items) {
        items << QJsonObject{{"number", item.number}, {"title", item.title},   {"trade", item.trade},
                             {"assignee", item.assignee}, {"floor", item.floor}, {"status", statuses[qBound(0, item.status, 2)]}};
        if (!command.json())
            print(stdout, QString("#%1  [%2]  %3 — %4").arg(item.number).arg(statuses[qBound(0, item.status, 2)])
                              .arg(item.title, item.trade));
    }
    if (command.json())
        print({{"ok", true}, {"corbel", store.corbelPath()}, {"name", project.name}, {"items", items}});
    return 0;
}

int link(const QStringList &arguments, bool unlink) {
    Command command(unlink ? "unlink" : "link",
                    unlink ? "Take Corbel punch items off a day." : "Link Corbel punch items to a day.",
                    {"day", "numbers..."});
    command.parser.process(arguments);
    Store store;
    QDate day;
    if (!command.open(store) || !command.day(2, &day))
        return 1;
    QList<int> numbers;
    for (const auto &value : command.parser.positionalArguments().mid(3)) {
        bool ok = false;
        const int number = QString(value).remove('#').toInt(&ok);
        if (!ok)
            return fail(value + " is not a punch item number.");
        numbers << number;
    }
    if (numbers.isEmpty())
        return fail("Name the punch item numbers.");
    Entry entry = store.entry(day);
    if (unlink) {
        entry.links.removeIf([&](const PunchLink &link) { return numbers.contains(link.number); });
        return saved(command, store, entry, "Unlinked");
    }
    if (store.corbelPath().isEmpty())
        return fail("The diary has no Corbel project; rafter corbel --set links one.");
    const CorbelProject project = readCorbel(store.corbelPath());
    if (!project.ok)
        return fail(project.error);
    for (const int number : numbers) {
        bool found = false;
        for (const auto &item : project.items)
            if (item.number == number) {
                found = true;
                bool linked = false;
                for (const auto &link : entry.links)
                    linked = linked || link.number == number;
                if (!linked)
                    entry.links << PunchLink{0, item.number, item.title, item.trade, item.status};
            }
        if (!found)
            return fail(QString("%1 has no punch item #%2.").arg(project.name).arg(number));
    }
    return saved(command, store, entry, QString("Linked to %1").arg(day.toString(Qt::ISODate)));
}

int search(const QStringList &arguments) {
    Command command("search", "Find text across every entry, newest first.", {"text"});
    command.parser.process(arguments);
    Store store;
    if (!command.open(store))
        return 1;
    const QString text = command.parser.positionalArguments().mid(2).join(' ');
    if (text.trimmed().isEmpty())
        return fail("Say what to search for.");
    QJsonArray list;
    for (const auto &hit : store.search(text)) {
        const QString snippet = hit.before + hit.match + hit.after;
        list << QJsonObject{{"day", hit.day.toString(Qt::ISODate)}, {"field", hit.field}, {"text", snippet}};
        if (!command.json())
            print(stdout, QString("%1  %2: %3").arg(hit.day.toString(Qt::ISODate), hit.field, snippet));
    }
    if (command.json())
        print({{"ok", true}, {"hits", list}});
    return 0;
}

int exportReport(const QStringList &arguments) {
    Command command("export", "Write the daily or weekly report as a PDF.", {"report.pdf"});
    command.option("day", "The day to report on (default today)", "day");
    command.option("week", "Report on the whole week this day is in", "day");
    command.parser.process(arguments);
    Store store;
    if (!command.open(store))
        return 1;
    QString target = command.argument(2);
    if (target.isEmpty())
        return fail("Name the PDF to write.");
    if (!target.endsWith(".pdf", Qt::CaseInsensitive))
        target += ".pdf";
    const bool weekly = command.isSet("week");
    const QDate day = parseDay(weekly ? command.value("week") : command.value("day"));
    if (!day.isValid())
        return fail("--day and --week take a day as YYYY-MM-DD.");
    QString error;
    const bool ok = weekly ? writeWeeklyReport(store, Backend::weekStart(day), target, &error)
                           : writeDailyReport(store, day, target, &error);
    if (!ok)
        return fail(error);
    const QString absolute = QFileInfo(target).absoluteFilePath();
    if (command.json())
        print({{"ok", true}, {"report", absolute}, {"kind", weekly ? "week" : "day"},
               {"from", (weekly ? Backend::weekStart(day) : day).toString(Qt::ISODate)}});
    else
        print(stdout, QString("Wrote %1").arg(absolute));
    return 0;
}

int skill(const QStringList &arguments) {
    if (arguments.value(2) != "install")
        return fail("Usage: rafter skill install");
    const QString directory = QDir::homePath() + "/.claude/skills/rafter";
    QFile source(":/skill.md");
    if (!QDir().mkpath(directory) || !source.open(QIODevice::ReadOnly))
        return fail("Could not install the skill to " + directory);
    QSaveFile target(directory + "/SKILL.md");
    if (!target.open(QIODevice::WriteOnly) || target.write(source.readAll()) < 0 || !target.commit())
        return fail("Could not write " + target.fileName());
    print(stdout, "Installed " + target.fileName());
    return 0;
}
}

bool isCliCommand(const char *argument) { return Commands.contains(QString::fromUtf8(argument)); }

QString cliSummary() {
    return "Commands:\n"
           "  open [diary]                       Open the app\n"
           "  new <diary> [--corbel file]        Create a diary\n"
           "  days <diary> [--from --to]         List the days written\n"
           "  show <diary> <day>                 Show a day's entry\n"
           "  log <diary> <day> --work ...       Write weather and work done\n"
           "  crew <diary> <day> --trade ...     Add a crew\n"
           "  delay <diary> <day> --cause ...    Record a delay\n"
           "  visitor <diary> <day> --name ...   Record a visitor\n"
           "  photos <diary> <files...>          Add photos, by the day taken\n"
           "  corbel <diary> [--set file]        Link or list Corbel punch items\n"
           "  link <diary> <day> <numbers...>    Link punch items to a day\n"
           "  unlink <diary> <day> <numbers...>  Unlink them\n"
           "  search <diary> <text>              Search every entry\n"
           "  export <diary> <report.pdf>        Daily (--day) or weekly (--week) report\n"
           "  skill install                      Install the agent skill\n\n"
           "Days are YYYY-MM-DD, today, or yesterday. Every command takes --help,\n"
           "and --json for machine-readable output.";
}

int runCli(const QStringList &arguments) {
    const QString name = arguments.value(1);
    if (name.isEmpty() || name == "help") {
        print(stdout, "Rafter — a daily site diary.\n\n" + cliSummary());
        return 0;
    }
    if (name == "new") return newDiary(arguments);
    if (name == "days") return days(arguments);
    if (name == "show") return show(arguments);
    if (name == "log") return log(arguments);
    if (name == "crew") return crew(arguments);
    if (name == "delay") return delay(arguments);
    if (name == "visitor") return visitor(arguments);
    if (name == "photos") return photos(arguments);
    if (name == "corbel") return corbel(arguments);
    if (name == "link") return link(arguments, false);
    if (name == "unlink") return link(arguments, true);
    if (name == "search") return search(arguments);
    if (name == "export") return exportReport(arguments);
    if (name == "skill") return skill(arguments);
    return fail("Unknown command " + name);
}
