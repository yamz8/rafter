#pragma once

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QVariantMap>

// The sky over the site, in the order the weather buttons show them.
enum class Weather { None = -1, Clear, PartlyCloudy, Overcast, Rain, Storm, Snow, Fog, Wind };
constexpr int WeatherCount = 8;

struct CrewRow {
    int id = 0;
    QString trade;
    QString company;
    int workers = 0;
    double hours = 0;
};

struct DelayRow {
    int id = 0;
    QString cause;
    double hours = 0;
    QString description;
};

struct VisitorRow {
    int id = 0;
    QString name;
    QString company;
    QString purpose;
};

// A Corbel punch item an entry refers to. Its title, trade, and status are
// remembered as they were when it was linked, so a report still says what it
// was when the Corbel project isn't there any more.
struct PunchLink {
    int id = 0;
    int number = 0;
    QString title;
    QString trade;
    int status = 0;
};

struct Photo {
    int id = 0;
    QDate day;
    QString name;
    QDateTime taken;
    QString caption;
};

// One day on site. Temperatures are in the project's unit, and NaN when not
// given.
struct Entry {
    int id = 0;
    QDate day;
    int weather = -1;
    double high = qQNaN();
    double low = qQNaN();
    QString weatherNote;
    QString work;
    QList<CrewRow> crew;
    QList<DelayRow> delays;
    QList<VisitorRow> visitors;
    QList<PunchLink> links;
    QDateTime updated;

    // Nothing written down, so the day needs no entry at all.
    bool isBlank() const;
    int workers() const;
    double crewHours() const;
    double delayHours() const;
};

// A day matching a search, with the text around the match.
struct SearchHit {
    QDate day;
    QString field;
    QString before;
    QString match;
    QString after;
};

// One project is one SQLite file: every day's entry, its rows, and its photos
// live in it, so a diary can be copied or backed up whole, and the photos it
// was made from are never touched.
class Store {
public:
    Store();
    ~Store();
    Store(const Store &) = delete;
    Store &operator=(const Store &) = delete;

    bool create(const QString &path, const QString &name, bool imperial = false);
    bool open(const QString &path);
    void close();
    bool isOpen() const { return !m_connection.isEmpty(); }
    QString path() const { return m_path; }
    QString error() const { return m_error; }

    QString meta(const QString &key, const QString &fallback = {}) const;
    bool setMeta(const QString &key, const QString &value);
    QString name() const;
    bool setName(const QString &name) { return setMeta("name", name); }
    bool imperial() const { return meta("units") == "imperial"; }
    // The Corbel project whose punch items entries link to.
    QString corbelPath() const { return meta("corbel"); }

    QList<QDate> days() const;
    // Every entry from one day to another, both included, oldest first.
    QList<Entry> entries(const QDate &from, const QDate &to) const;
    // The entry for a day; an empty one (id 0) when nothing is written yet.
    Entry entry(const QDate &day) const;
    // The last day before this one with a crew, for "same crew as".
    QDate previousCrewDay(const QDate &day) const;
    // Writes the entry and all its rows, keeping the ids they have. A blank
    // entry without photos is removed rather than kept.
    bool saveEntry(Entry &entry);

    QList<Photo> photos(const QDate &day) const;
    QHash<QDate, int> photoCounts() const;
    Photo photo(int id) const;
    QByteArray photoData(int id) const;
    int addPhoto(const Photo &photo, const QByteArray &jpeg);
    bool updatePhoto(const Photo &photo);
    bool removePhoto(int id);

    QList<SearchHit> search(const QString &text, int limit = 200) const;
    // Every different value one column of a row table has, for suggestions.
    QStringList distinct(const QString &table, const QString &column) const;

    // The whole day, for undo. Photos are carried along only when asked,
    // since most edits leave them alone and they are large.
    QVariantMap snapshot(const QDate &day, bool withPhotos) const;
    // Makes the day match a snapshot. One without an entry clears the entry,
    // and the photos change only when the snapshot carries photos.
    bool restore(const QDate &day, const QVariantMap &snapshot);

    static QVariantMap entryToMap(const Entry &entry);
    static Entry entryFromMap(const QVariantMap &map);

private:
    bool connect(const QString &path);
    bool writeEntry(Entry &entry);
    bool deleteEntryRows(const QDate &day, bool withPhotos);
    bool fail(const QString &message) const;

    QString m_connection;
    QString m_path;
    mutable QString m_error;
};
