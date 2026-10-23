#include "store.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <cmath>

namespace {
constexpr int SchemaVersion = 1;

QString tr(const char *text) { return QCoreApplication::translate("Store", text); }

QSqlDatabase database(const QString &connection) { return QSqlDatabase::database(connection, false); }

QString iso(const QDate &day) { return day.toString(Qt::ISODate); }

// SQLite has no NaN, so a temperature nobody gave is stored as NULL.
QVariant number(double value) { return std::isnan(value) ? QVariant() : QVariant(value); }
double number(const QVariant &value) { return value.isNull() ? qQNaN() : value.toDouble(); }

QVariantMap rowMap(std::initializer_list<std::pair<QString, QVariant>> pairs) {
    QVariantMap map;
    for (const auto &pair : pairs)
        map.insert(pair.first, pair.second);
    return map;
}
}

bool Entry::isBlank() const {
    return weather < 0 && std::isnan(high) && std::isnan(low) && weatherNote.trimmed().isEmpty() &&
           work.trimmed().isEmpty() && crew.isEmpty() && delays.isEmpty() && visitors.isEmpty() && links.isEmpty();
}

int Entry::workers() const {
    int total = 0;
    for (const auto &row : crew)
        total += row.workers;
    return total;
}

// Worker-hours: each row's head count times the hours they worked.
double Entry::crewHours() const {
    double total = 0;
    for (const auto &row : crew)
        total += row.workers * row.hours;
    return total;
}

double Entry::delayHours() const {
    double total = 0;
    for (const auto &row : delays)
        total += row.hours;
    return total;
}

Store::Store() = default;

Store::~Store() { close(); }

bool Store::fail(const QString &message) const {
    m_error = message;
    return false;
}

bool Store::connect(const QString &path) {
    close();
    const QString connection = "rafter-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
    db.setDatabaseName(path);
    if (!db.open()) {
        const QString message = db.lastError().text();
        db = {};
        QSqlDatabase::removeDatabase(connection);
        return fail(tr("Could not open %1: %2").arg(path, message));
    }
    m_connection = connection;
    m_path = QFileInfo(path).absoluteFilePath();
    QSqlQuery(db).exec("PRAGMA foreign_keys = ON");
    return true;
}

void Store::close() {
    if (m_connection.isEmpty())
        return;
    {
        auto db = database(m_connection);
        db.close();
    }
    QSqlDatabase::removeDatabase(m_connection);
    m_connection.clear();
    m_path.clear();
}

bool Store::create(const QString &path, const QString &name, bool imperial) {
    if (QFileInfo::exists(path))
        return fail(tr("%1 already exists.").arg(path));
    if (!connect(path))
        return false;
    auto db = database(m_connection);
    db.transaction();
    QSqlQuery query(db);
    const QStringList schema = {
        "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT)",
        "CREATE TABLE entries (id INTEGER PRIMARY KEY, day TEXT NOT NULL UNIQUE, weather INTEGER, high REAL,"
        " low REAL, weather_note TEXT, work TEXT, updated TEXT)",
        "CREATE TABLE crew (id INTEGER PRIMARY KEY, entry_id INTEGER NOT NULL REFERENCES entries(id),"
        " position INTEGER, trade TEXT, company TEXT, workers INTEGER, hours REAL)",
        "CREATE TABLE delays (id INTEGER PRIMARY KEY, entry_id INTEGER NOT NULL REFERENCES entries(id),"
        " position INTEGER, cause TEXT, hours REAL, description TEXT)",
        "CREATE TABLE visitors (id INTEGER PRIMARY KEY, entry_id INTEGER NOT NULL REFERENCES entries(id),"
        " position INTEGER, name TEXT, company TEXT, purpose TEXT)",
        "CREATE TABLE links (id INTEGER PRIMARY KEY, entry_id INTEGER NOT NULL REFERENCES entries(id),"
        " position INTEGER, number INTEGER, title TEXT, trade TEXT, status INTEGER)",
        // Photos belong to a day rather than an entry, so a day can hold
        // photos before anything is written about it.
        "CREATE TABLE photos (id INTEGER PRIMARY KEY, day TEXT NOT NULL, name TEXT, taken TEXT, caption TEXT,"
        " data BLOB NOT NULL)",
        "CREATE INDEX photos_day ON photos(day)",
        QString("PRAGMA user_version = %1").arg(SchemaVersion),
    };
    for (const auto &statement : schema)
        if (!query.exec(statement)) {
            const QString message = query.lastError().text();
            db.rollback();
            close();
            QFile::remove(path);
            return fail(tr("Could not create %1: %2").arg(path, message));
        }
    db.commit();
    return setName(name) && setMeta("units", imperial ? "imperial" : "metric");
}

bool Store::open(const QString &path) {
    if (!QFileInfo(path).isFile())
        return fail(tr("%1 does not exist.").arg(path));
    if (!connect(path))
        return false;
    QSqlQuery query(database(m_connection));
    bool diary = query.exec("PRAGMA user_version") && query.next() && query.value(0).toInt() >= 1;
    const int version = diary ? query.value(0).toInt() : 0;
    // A Corbel project is SQLite with a user_version too; only the tables
    // tell them apart.
    diary = diary && query.exec("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'entries'") && query.next();
    if (!diary) {
        close();
        return fail(tr("%1 is not a Rafter diary.").arg(path));
    }
    if (version > SchemaVersion) {
        close();
        return fail(tr("%1 was made by a newer Rafter.").arg(path));
    }
    return true;
}

QString Store::meta(const QString &key, const QString &fallback) const {
    QSqlQuery query(database(m_connection));
    query.prepare("SELECT value FROM meta WHERE key = :key");
    query.bindValue(":key", key);
    return query.exec() && query.next() ? query.value(0).toString() : fallback;
}

bool Store::setMeta(const QString &key, const QString &value) {
    QSqlQuery query(database(m_connection));
    query.prepare("INSERT OR REPLACE INTO meta (key, value) VALUES (:key, :value)");
    query.bindValue(":key", key);
    query.bindValue(":value", value);
    return query.exec() || fail(query.lastError().text());
}

QString Store::name() const { return meta("name", QFileInfo(m_path).completeBaseName()); }

QList<QDate> Store::days() const {
    QList<QDate> days;
    QSqlQuery query(database(m_connection));
    query.exec("SELECT day FROM entries UNION SELECT day FROM photos ORDER BY 1");
    while (query.next())
        days << QDate::fromString(query.value(0).toString(), Qt::ISODate);
    return days;
}

QList<Entry> Store::entries(const QDate &from, const QDate &to) const {
    QList<QDate> days;
    QSqlQuery query(database(m_connection));
    query.prepare("SELECT day FROM entries WHERE day >= :from AND day <= :to ORDER BY day");
    query.bindValue(":from", iso(from.isValid() ? from : QDate(1, 1, 1)));
    query.bindValue(":to", iso(to.isValid() ? to : QDate(9999, 12, 31)));
    query.exec();
    while (query.next())
        days << QDate::fromString(query.value(0).toString(), Qt::ISODate);
    QList<Entry> list;
    for (const auto &day : days)
        list << entry(day);
    return list;
}

Entry Store::entry(const QDate &day) const {
    Entry entry;
    entry.day = day;
    auto db = database(m_connection);
    QSqlQuery query(db);
    query.prepare("SELECT id, weather, high, low, weather_note, work, updated FROM entries WHERE day = :day");
    query.bindValue(":day", iso(day));
    if (!query.exec() || !query.next())
        return entry;
    entry.id = query.value(0).toInt();
    entry.weather = query.value(1).isNull() ? -1 : query.value(1).toInt();
    entry.high = number(query.value(2));
    entry.low = number(query.value(3));
    entry.weatherNote = query.value(4).toString();
    entry.work = query.value(5).toString();
    entry.updated = QDateTime::fromString(query.value(6).toString(), Qt::ISODate);

    auto rows = [&](const QString &table, const QString &columns, auto read) {
        QSqlQuery rows(db);
        rows.prepare(QString("SELECT id, %1 FROM %2 WHERE entry_id = :id ORDER BY position, id").arg(columns, table));
        rows.bindValue(":id", entry.id);
        rows.exec();
        while (rows.next())
            read(rows);
    };
    rows("crew", "trade, company, workers, hours", [&](const QSqlQuery &q) {
        entry.crew << CrewRow{q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toInt(),
                              q.value(4).toDouble()};
    });
    rows("delays", "cause, hours, description", [&](const QSqlQuery &q) {
        entry.delays << DelayRow{q.value(0).toInt(), q.value(1).toString(), q.value(2).toDouble(), q.value(3).toString()};
    });
    rows("visitors", "name, company, purpose", [&](const QSqlQuery &q) {
        entry.visitors << VisitorRow{q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString()};
    });
    rows("links", "number, title, trade, status", [&](const QSqlQuery &q) {
        entry.links << PunchLink{q.value(0).toInt(), q.value(1).toInt(), q.value(2).toString(), q.value(3).toString(),
                                 q.value(4).toInt()};
    });
    return entry;
}

QDate Store::previousCrewDay(const QDate &day) const {
    QSqlQuery query(database(m_connection));
    query.prepare("SELECT day FROM entries WHERE day < :day AND EXISTS (SELECT 1 FROM crew WHERE entry_id = entries.id)"
                  " ORDER BY day DESC LIMIT 1");
    query.bindValue(":day", iso(day));
    return query.exec() && query.next() ? QDate::fromString(query.value(0).toString(), Qt::ISODate) : QDate();
}

bool Store::saveEntry(Entry &entry) {
    auto db = database(m_connection);
    db.transaction();
    bool ok;
    if (entry.isBlank()) {
        ok = deleteEntryRows(entry.day, false);
        entry.id = 0;
    } else {
        entry.updated = QDateTime::currentDateTime();
        ok = writeEntry(entry);
    }
    if (!ok) {
        db.rollback();
        return false;
    }
    return db.commit() || fail(db.lastError().text());
}

// Without a transaction of its own, so restore() can use it inside one.
// Rows keep the ids they have, and new rows are given theirs.
bool Store::writeEntry(Entry &entry) {
    auto db = database(m_connection);
    QSqlQuery query(db);
    auto failed = [&] { return fail(query.lastError().text()); };

    if (!entry.id) {
        // A day has one entry, so one left from an earlier save is reused.
        query.prepare("SELECT id FROM entries WHERE day = :day");
        query.bindValue(":day", iso(entry.day));
        if (query.exec() && query.next())
            entry.id = query.value(0).toInt();
    }
    const bool exists = [&] {
        if (!entry.id)
            return false;
        QSqlQuery probe(db);
        probe.prepare("SELECT 1 FROM entries WHERE id = :id");
        probe.bindValue(":id", entry.id);
        return probe.exec() && probe.next();
    }();
    if (exists)
        query.prepare("UPDATE entries SET day = :day, weather = :weather, high = :high, low = :low,"
                      " weather_note = :note, work = :work, updated = :updated WHERE id = :id");
    else
        query.prepare(QString("INSERT INTO entries (%1day, weather, high, low, weather_note, work, updated)"
                              " VALUES (%2:day, :weather, :high, :low, :note, :work, :updated)")
                          .arg(entry.id ? "id, " : "", entry.id ? ":id, " : ""));
    if (entry.id)
        query.bindValue(":id", entry.id);
    query.bindValue(":day", iso(entry.day));
    query.bindValue(":weather", entry.weather < 0 ? QVariant() : QVariant(entry.weather));
    query.bindValue(":high", number(entry.high));
    query.bindValue(":low", number(entry.low));
    query.bindValue(":note", entry.weatherNote);
    query.bindValue(":work", entry.work);
    query.bindValue(":updated", entry.updated.toString(Qt::ISODate));
    if (!query.exec())
        return failed();
    if (!entry.id)
        entry.id = query.lastInsertId().toInt();

    for (const char *table : {"crew", "delays", "visitors", "links"}) {
        query.prepare(QString("DELETE FROM %1 WHERE entry_id = :id").arg(table));
        query.bindValue(":id", entry.id);
        if (!query.exec())
            return failed();
    }

    // Inserts a row with its id when it has one, and hands back the id.
    auto insert = [&](const QString &table, const QStringList &columns, int &id, const QVariantList &values,
                      int position) {
        QStringList names = columns, holders;
        names.prepend("position");
        names.prepend("entry_id");
        if (id)
            names.prepend("id");
        for (const auto &name : names)
            holders << ":" + name;
        query.prepare(QString("INSERT INTO %1 (%2) VALUES (%3)").arg(table, names.join(", "), holders.join(", ")));
        if (id)
            query.bindValue(":id", id);
        query.bindValue(":entry_id", entry.id);
        query.bindValue(":position", position);
        for (int i = 0; i < columns.size(); ++i)
            query.bindValue(":" + columns[i], values[i]);
        if (!query.exec())
            return false;
        if (!id)
            id = query.lastInsertId().toInt();
        return true;
    };
    for (int i = 0; i < entry.crew.size(); ++i) {
        auto &row = entry.crew[i];
        if (!insert("crew", {"trade", "company", "workers", "hours"}, row.id, {row.trade, row.company, row.workers, row.hours}, i))
            return failed();
    }
    for (int i = 0; i < entry.delays.size(); ++i) {
        auto &row = entry.delays[i];
        if (!insert("delays", {"cause", "hours", "description"}, row.id, {row.cause, row.hours, row.description}, i))
            return failed();
    }
    for (int i = 0; i < entry.visitors.size(); ++i) {
        auto &row = entry.visitors[i];
        if (!insert("visitors", {"name", "company", "purpose"}, row.id, {row.name, row.company, row.purpose}, i))
            return failed();
    }
    for (int i = 0; i < entry.links.size(); ++i) {
        auto &row = entry.links[i];
        if (!insert("links", {"number", "title", "trade", "status"}, row.id, {row.number, row.title, row.trade, row.status}, i))
            return failed();
    }
    return true;
}

bool Store::deleteEntryRows(const QDate &day, bool withPhotos) {
    QSqlQuery query(database(m_connection));
    for (const char *table : {"crew", "delays", "visitors", "links"}) {
        query.prepare(QString("DELETE FROM %1 WHERE entry_id IN (SELECT id FROM entries WHERE day = :day)").arg(table));
        query.bindValue(":day", iso(day));
        if (!query.exec())
            return fail(query.lastError().text());
    }
    query.prepare("DELETE FROM entries WHERE day = :day");
    query.bindValue(":day", iso(day));
    if (!query.exec())
        return fail(query.lastError().text());
    if (withPhotos) {
        query.prepare("DELETE FROM photos WHERE day = :day");
        query.bindValue(":day", iso(day));
        if (!query.exec())
            return fail(query.lastError().text());
    }
    return true;
}

// Sorted by when they were taken, so a day reads in order whatever order the
// photos were added in.
QList<Photo> Store::photos(const QDate &day) const {
    QList<Photo> photos;
    QSqlQuery query(database(m_connection));
    query.prepare("SELECT id, name, taken, caption FROM photos WHERE day = :day ORDER BY taken, id");
    query.bindValue(":day", iso(day));
    query.exec();
    while (query.next())
        photos << Photo{query.value(0).toInt(), day, query.value(1).toString(),
                        QDateTime::fromString(query.value(2).toString(), Qt::ISODate), query.value(3).toString()};
    return photos;
}

QHash<QDate, int> Store::photoCounts() const {
    QHash<QDate, int> counts;
    QSqlQuery query(database(m_connection));
    query.exec("SELECT day, COUNT(*) FROM photos GROUP BY day");
    while (query.next())
        counts.insert(QDate::fromString(query.value(0).toString(), Qt::ISODate), query.value(1).toInt());
    return counts;
}

Photo Store::photo(int id) const {
    QSqlQuery query(database(m_connection));
    query.prepare("SELECT day, name, taken, caption FROM photos WHERE id = :id");
    query.bindValue(":id", id);
    if (!query.exec() || !query.next())
        return {};
    return Photo{id, QDate::fromString(query.value(0).toString(), Qt::ISODate), query.value(1).toString(),
                 QDateTime::fromString(query.value(2).toString(), Qt::ISODate), query.value(3).toString()};
}

QByteArray Store::photoData(int id) const {
    QSqlQuery query(database(m_connection));
    query.prepare("SELECT data FROM photos WHERE id = :id");
    query.bindValue(":id", id);
    return query.exec() && query.next() ? query.value(0).toByteArray() : QByteArray();
}

int Store::addPhoto(const Photo &photo, const QByteArray &jpeg) {
    QSqlQuery query(database(m_connection));
    query.prepare(QString("INSERT INTO photos (%1day, name, taken, caption, data) VALUES (%2:day, :name, :taken, :caption, :data)")
                      .arg(photo.id ? "id, " : "", photo.id ? ":id, " : ""));
    if (photo.id)
        query.bindValue(":id", photo.id);
    query.bindValue(":day", iso(photo.day));
    query.bindValue(":name", photo.name);
    query.bindValue(":taken", photo.taken.toString(Qt::ISODate));
    query.bindValue(":caption", photo.caption);
    query.bindValue(":data", jpeg);
    if (!query.exec()) {
        fail(query.lastError().text());
        return 0;
    }
    return photo.id ? photo.id : query.lastInsertId().toInt();
}

bool Store::updatePhoto(const Photo &photo) {
    QSqlQuery query(database(m_connection));
    query.prepare("UPDATE photos SET day = :day, name = :name, taken = :taken, caption = :caption WHERE id = :id");
    query.bindValue(":id", photo.id);
    query.bindValue(":day", iso(photo.day));
    query.bindValue(":name", photo.name);
    query.bindValue(":taken", photo.taken.toString(Qt::ISODate));
    query.bindValue(":caption", photo.caption);
    return query.exec() || fail(query.lastError().text());
}

bool Store::removePhoto(int id) {
    QSqlQuery query(database(m_connection));
    query.prepare("DELETE FROM photos WHERE id = :id");
    query.bindValue(":id", id);
    return query.exec() || fail(query.lastError().text());
}

// Every place the text appears, newest day first. A diary of a few years is a
// few thousand short texts, so they are searched in memory, ignoring case.
QList<SearchHit> Store::search(const QString &text, int limit) const {
    const QString needle = text.simplified();
    QList<SearchHit> hits;
    if (needle.isEmpty())
        return hits;

    auto look = [&](const QDate &day, const QString &field, const QString &haystack) {
        if (hits.size() >= limit)
            return;
        const QString flat = QString(haystack).replace('\n', ' ');
        const int at = flat.indexOf(needle, 0, Qt::CaseInsensitive);
        if (at < 0)
            return;
        // Enough on either side to recognize the sentence, cut at a space.
        int start = qMax(0, at - 40);
        if (start > 0) {
            const int space = flat.indexOf(' ', start);
            start = space >= 0 && space < at ? space + 1 : start;
        }
        int end = qMin(flat.size(), at + needle.size() + 80);
        if (end < flat.size()) {
            const int space = flat.lastIndexOf(' ', end);
            end = space > at + needle.size() ? space : end;
        }
        hits << SearchHit{day, field, (start > 0 ? "…" : "") + flat.mid(start, at - start), flat.mid(at, needle.size()),
                          flat.mid(at + needle.size(), end - at - needle.size()) + (end < flat.size() ? "…" : "")};
    };

    QHash<QDate, QStringList> captions;
    {
        QSqlQuery query(database(m_connection));
        query.exec("SELECT day, caption, name FROM photos");
        while (query.next())
            captions[QDate::fromString(query.value(0).toString(), Qt::ISODate)]
                << query.value(1).toString() + " " + query.value(2).toString();
    }
    QList<QDate> days = this->days();
    std::reverse(days.begin(), days.end());
    for (const auto &day : days) {
        const Entry e = entry(day);
        look(day, tr("Work done"), e.work);
        look(day, tr("Weather"), e.weatherNote);
        for (const auto &row : e.crew)
            look(day, tr("Crew"), row.trade + " · " + row.company);
        for (const auto &row : e.delays)
            look(day, tr("Delays"), row.cause + " · " + row.description);
        for (const auto &row : e.visitors)
            look(day, tr("Visitors"), QStringList{row.name, row.company, row.purpose}.join(" · "));
        for (const auto &row : e.links)
            look(day, tr("Punch items"), QString("#%1 %2").arg(row.number).arg(row.title));
        for (const auto &caption : captions.value(day))
            look(day, tr("Photos"), caption.trimmed());
    }
    return hits;
}

QStringList Store::distinct(const QString &table, const QString &column) const {
    QStringList values;
    QSqlQuery query(database(m_connection));
    query.exec(QString("SELECT DISTINCT %1 FROM %2 WHERE TRIM(IFNULL(%1, '')) <> ''").arg(column, table));
    while (query.next())
        values << query.value(0).toString();
    return values;
}

QVariantMap Store::entryToMap(const Entry &entry) {
    QVariantList crew, delays, visitors, links;
    for (const auto &row : entry.crew)
        crew << rowMap({{"id", row.id}, {"trade", row.trade}, {"company", row.company}, {"workers", row.workers}, {"hours", row.hours}});
    for (const auto &row : entry.delays)
        delays << rowMap({{"id", row.id}, {"cause", row.cause}, {"hours", row.hours}, {"description", row.description}});
    for (const auto &row : entry.visitors)
        visitors << rowMap({{"id", row.id}, {"name", row.name}, {"company", row.company}, {"purpose", row.purpose}});
    for (const auto &row : entry.links)
        links << rowMap({{"id", row.id}, {"number", row.number}, {"title", row.title}, {"trade", row.trade}, {"status", row.status}});
    return rowMap({{"id", entry.id},
                   {"day", entry.day},
                   {"weather", entry.weather},
                   {"high", std::isnan(entry.high) ? QVariant() : QVariant(entry.high)},
                   {"low", std::isnan(entry.low) ? QVariant() : QVariant(entry.low)},
                   {"weatherNote", entry.weatherNote},
                   {"work", entry.work},
                   {"crew", crew},
                   {"delays", delays},
                   {"visitors", visitors},
                   {"links", links},
                   {"updated", entry.updated}});
}

Entry Store::entryFromMap(const QVariantMap &map) {
    Entry entry;
    entry.id = map.value("id").toInt();
    entry.day = map.value("day").toDate();
    entry.weather = map.value("weather", -1).toInt();
    entry.high = number(map.value("high"));
    entry.low = number(map.value("low"));
    entry.weatherNote = map.value("weatherNote").toString();
    entry.work = map.value("work").toString();
    entry.updated = map.value("updated").toDateTime();
    for (const auto &value : map.value("crew").toList()) {
        const auto row = value.toMap();
        entry.crew << CrewRow{row.value("id").toInt(), row.value("trade").toString(), row.value("company").toString(),
                              row.value("workers").toInt(), row.value("hours").toDouble()};
    }
    for (const auto &value : map.value("delays").toList()) {
        const auto row = value.toMap();
        entry.delays << DelayRow{row.value("id").toInt(), row.value("cause").toString(), row.value("hours").toDouble(),
                                 row.value("description").toString()};
    }
    for (const auto &value : map.value("visitors").toList()) {
        const auto row = value.toMap();
        entry.visitors << VisitorRow{row.value("id").toInt(), row.value("name").toString(), row.value("company").toString(),
                                     row.value("purpose").toString()};
    }
    for (const auto &value : map.value("links").toList()) {
        const auto row = value.toMap();
        entry.links << PunchLink{row.value("id").toInt(), row.value("number").toInt(), row.value("title").toString(),
                                 row.value("trade").toString(), row.value("status").toInt()};
    }
    return entry;
}

QVariantMap Store::snapshot(const QDate &day, bool withPhotos) const {
    const Entry found = entry(day);
    QVariantMap map;
    if (found.id)
        map = entryToMap(found);
    if (withPhotos) {
        QVariantList photos;
        for (const auto &photo : this->photos(day))
            photos << rowMap({{"id", photo.id}, {"name", photo.name}, {"taken", photo.taken},
                              {"caption", photo.caption}, {"data", photoData(photo.id)}});
        map.insert("photos", photos);
    }
    if (!map.isEmpty())
        map.insert("day", day);
    return map;
}

bool Store::restore(const QDate &day, const QVariantMap &snapshot) {
    auto db = database(m_connection);
    db.transaction();
    // Photos are replaced only when the snapshot carries them, so undoing an
    // edit never takes away the day's photos.
    bool ok = deleteEntryRows(day, snapshot.contains("photos"));
    if (ok && snapshot.contains("id") && snapshot.value("id").toInt()) {
        Entry entry = entryFromMap(snapshot);
        entry.day = day;
        ok = writeEntry(entry);
    }
    for (const auto &value : snapshot.value("photos").toList()) {
        if (!ok)
            break;
        const auto map = value.toMap();
        ok = addPhoto(Photo{map.value("id").toInt(), day, map.value("name").toString(), map.value("taken").toDateTime(),
                            map.value("caption").toString()},
                      map.value("data").toByteArray()) != 0;
    }
    if (!ok) {
        db.rollback();
        return false;
    }
    return db.commit() || fail(db.lastError().text());
}
