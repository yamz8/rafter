#include "backend.h"

#include "filepicker.h"
#include "photoimport.h"
#include "report.h"

#include <QCollator>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <cmath>

namespace {
// Trades every diary starts with, the same as Corbel's so the two agree;
// anything typed in is added beside them.
QStringList defaultTrades() {
    return {QObject::tr("General"),   QObject::tr("Electrical"), QObject::tr("Plumbing"), QObject::tr("HVAC"),
            QObject::tr("Drywall"),   QObject::tr("Painting"),   QObject::tr("Flooring"), QObject::tr("Carpentry"),
            QObject::tr("Doors"),     QObject::tr("Windows"),    QObject::tr("Roofing"),  QObject::tr("Concrete"),
            QObject::tr("Tiling"),    QObject::tr("Fire safety"), QObject::tr("Landscaping"), QObject::tr("Cleaning")};
}

QStringList defaultCauses() {
    return {QObject::tr("Weather"),       QObject::tr("Late materials"), QObject::tr("Equipment"),
            QObject::tr("Short-staffed"), QObject::tr("Inspection"),     QObject::tr("Design change"),
            QObject::tr("Site access"),   QObject::tr("Utilities"),      QObject::tr("Other")};
}

QStringList sorted(QStringList list) {
    for (auto &value : list)
        value = value.trimmed();
    list.removeAll(QString());
    list.removeDuplicates();
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), collator);
    return list;
}

// Numbers come from text fields in the language's own way of writing them
// (Danes write 7,5), and plain digits always work.
double parseNumber(const QVariant &value, bool *ok) {
    if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Int) {
        *ok = true;
        return value.toDouble();
    }
    const QString text = value.toString().trimmed();
    double number = QLocale().toDouble(text, ok);
    if (!*ok)
        number = QLocale::c().toDouble(QString(text).replace(',', '.'), ok);
    return number;
}

FileFilter projectFilter() { return {QObject::tr("Rafter diaries"), {"*.rafter"}, {}}; }
FileFilter pdfFilter() { return {QObject::tr("PDF documents"), {"*.pdf"}, {"application/pdf"}}; }

QVariant optional(double value) { return std::isnan(value) ? QVariant() : QVariant(value); }
}

Backend::Backend(FilePicker *picker, QObject *parent)
    : QObject(parent), m_picker(picker), m_day(QDate::currentDate()), m_today(QDate::currentDate()) {
    if (m_picker) {
        connect(m_picker, &FilePicker::selected, this, &Backend::pickerSelected);
        connect(m_picker, &FilePicker::failed, this, &Backend::setError);
    }

    // Corbel saves as items change, so the punch list here follows along.
    m_corbelDebounce.setSingleShot(true);
    m_corbelDebounce.setInterval(300);
    connect(&m_corbelWatcher, &QFileSystemWatcher::fileChanged, this, [this] { m_corbelDebounce.start(); });
    connect(&m_corbelWatcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_corbelDebounce.start(); });
    connect(&m_corbelDebounce, &QTimer::timeout, this, [this] {
        reloadCorbel();
        watchCorbel();
    });

    // A diary left open overnight moves "today" along with the clock.
    m_midnight.setInterval(60 * 1000);
    connect(&m_midnight, &QTimer::timeout, this, [this] {
        if (QDate::currentDate() != m_today) {
            m_today = QDate::currentDate();
            emit todayChanged();
        }
    });
    m_midnight.start();
}

Backend::~Backend() = default;

QString Backend::unit() const { return imperial() ? "°F" : "°C"; }

void Backend::setImperial(bool imperial) {
    if (!isOpen() || imperial == this->imperial())
        return;
    if (!m_store.setMeta("units", imperial ? "imperial" : "metric"))
        setError(m_store.error());
    emit projectChanged();
}

void Backend::setDay(const QDate &day) {
    if (!day.isValid() || day == m_day)
        return;
    const bool otherWeek = weekStart(day) != weekStart(m_day);
    m_day = day;
    emit dayChanged();
    if (otherWeek)
        emit weekChanged();
    refresh();
}

void Backend::stepDay(int days) { setDay(m_day.addDays(days)); }

QDate Backend::weekStart(const QDate &day) {
    const int first = int(QLocale().firstDayOfWeek());
    return day.addDays(-((day.dayOfWeek() - first + 7) % 7));
}

QVariantMap Backend::entry() const {
    if (!isOpen())
        return {};
    return {{"exists", m_entry.id != 0},
            {"day", m_entry.day},
            {"weather", m_entry.weather},
            {"high", optional(m_entry.high)},
            {"low", optional(m_entry.low)},
            {"weatherNote", m_entry.weatherNote},
            {"work", m_entry.work},
            {"updated", m_entry.updated},
            {"workers", m_entry.workers()},
            {"crewHours", m_entry.crewHours()},
            {"delayHours", m_entry.delayHours()}};
}

QVariantMap Backend::week() const {
    if (!isOpen())
        return {};
    const QDate start = weekStart(m_day), end = start.addDays(6);
    int days = 0, workers = 0, photos = 0;
    double hours = 0, delays = 0;
    for (const auto &entry : m_store.entries(start, end)) {
        ++days;
        workers += entry.workers();
        hours += entry.crewHours();
        delays += entry.delayHours();
    }
    const auto counts = m_store.photoCounts();
    for (QDate d = start; d <= end; d = d.addDays(1))
        photos += counts.value(d);
    return {{"start", start}, {"end", end},       {"days", days},     {"workers", workers},
            {"hours", hours}, {"delayHours", delays}, {"photos", photos}};
}

QStringList Backend::trades() const { return sorted(defaultTrades() + m_trades); }

QStringList Backend::causes() const { return sorted(defaultCauses() + m_causes); }

QVariantList Backend::punchItems() const {
    QVariantList list;
    for (const auto &item : m_corbel.items) {
        bool linked = false;
        for (const auto &link : m_entry.links)
            linked = linked || link.number == item.number;
        list << QVariantMap{{"number", item.number}, {"title", item.title},   {"trade", item.trade},
                            {"assignee", item.assignee}, {"floor", item.floor}, {"status", item.status},
                            {"linked", linked}};
    }
    return list;
}

bool Backend::corbelInstalled() const { return !QStandardPaths::findExecutable("corbel").isEmpty(); }

void Backend::refresh() {
    m_entry = isOpen() ? m_store.entry(m_day) : Entry{};
    m_previousCrewDay = isOpen() ? m_store.previousCrewDay(m_day) : QDate();

    QVariantMap map = Store::entryToMap(m_entry);
    m_crew.setRows(map.value("crew").toList());
    m_delays.setRows(map.value("delays").toList());
    m_visitors.setRows(map.value("visitors").toList());

    // A linked item shows as Corbel has it now; one Corbel no longer has
    // shows as it was when it was linked.
    QVariantList links;
    for (const auto &link : m_entry.links) {
        QVariantMap row{{"id", link.id},       {"number", link.number}, {"title", link.title}, {"trade", link.trade},
                        {"floor", QString()}, {"status", link.status}, {"missing", m_corbel.ok}};
        for (const auto &item : m_corbel.items)
            if (item.number == link.number)
                row = {{"id", link.id},     {"number", item.number}, {"title", item.title}, {"trade", item.trade},
                       {"floor", item.floor}, {"status", item.status}, {"missing", false}};
        links << row;
    }
    m_links.setRows(links);

    QVariantList photos;
    if (isOpen())
        for (const auto &photo : m_store.photos(m_day))
            photos << QVariantMap{{"id", photo.id}, {"name", photo.name}, {"taken", photo.taken}, {"caption", photo.caption}};
    m_photos.setRows(photos);

    emit entryChanged();
    emit corbelChanged();
}

void Backend::refreshMarks(const QList<QDate> &days) {
    if (!isOpen()) {
        m_marks.clear();
        emit marksChanged();
        return;
    }
    const auto counts = m_store.photoCounts();
    auto mark = [&](const QDate &day) {
        const Entry entry = m_store.entry(day);
        const int flags = (entry.id ? 1 : 0) | (entry.delays.isEmpty() ? 0 : 2) | (counts.value(day) ? 4 : 0);
        const QString key = day.toString(Qt::ISODate);
        if (flags)
            m_marks.insert(key, flags);
        else
            m_marks.remove(key);
    };
    if (days.isEmpty()) {
        m_marks.clear();
        for (const auto &day : m_store.days())
            mark(day);
    } else {
        for (const auto &day : days)
            mark(day);
    }
    emit marksChanged();
    emit weekChanged();
}

void Backend::refreshSuggestions() {
    if (isOpen()) {
        m_trades = m_store.distinct("crew", "trade") + m_store.distinct("links", "trade");
        m_companies = sorted(m_store.distinct("crew", "company") + m_store.distinct("visitors", "company"));
        m_causes = m_store.distinct("delays", "cause");
    } else {
        m_trades.clear();
        m_companies.clear();
        m_causes.clear();
    }
    emit suggestionsChanged();
}

QImage Backend::photoImage(int id, const QSize &requested) {
    QImage image = QImage::fromData(m_store.photoData(id));
    if (!image.isNull() && requested.isValid() && !requested.isEmpty())
        image = image.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

QString Backend::folder() const {
    const QString remembered = QSettings().value("folder").toString();
    if (QDir(remembered).exists())
        return remembered;
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QDir(documents).exists() ? documents : QDir::homePath();
}

void Backend::rememberFolder(const QString &path) { QSettings().setValue("folder", QFileInfo(path).absolutePath()); }

void Backend::newProject() {
    m_picker->save("new", tr("New Diary"), folder() + "/" + tr("Site diary") + ".rafter", projectFilter());
}

void Backend::openProject() { m_picker->open("open", tr("Open Diary"), {projectFilter()}, false, folder()); }

void Backend::addPhotos() {
    if (!isOpen())
        return;
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString remembered = QSettings().value("photoFolder").toString();
    m_picker->open("photos", tr("Add Photos"),
                   {{tr("Images"), {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.heic"}, {"image/*"}}}, true,
                   QDir(remembered).exists() ? remembered : QDir(pictures).exists() ? pictures : folder());
}

void Backend::chooseCorbel() {
    if (!isOpen())
        return;
    const QString current = corbelPath();
    m_picker->open("corbel", tr("Link a Corbel Project"), {{tr("Corbel projects"), {"*.corbel"}, {}}}, false,
                   current.isEmpty() ? QFileInfo(m_store.path()).absolutePath() : QFileInfo(current).absolutePath());
}

QString Backend::exportName(bool weekly) const {
    QString name = weekly ? tr("%1 week of %2").arg(m_name, weekStart(m_day).toString(Qt::ISODate))
                          : tr("%1 diary %2").arg(m_name, m_day.toString(Qt::ISODate));
    return name.replace('/', '-') + ".pdf";
}

void Backend::exportDay() {
    if (isOpen())
        m_picker->save("day", tr("Export Daily Report"), QFileInfo(m_store.path()).absolutePath() + "/" + exportName(false),
                       pdfFilter());
}

void Backend::exportWeek() {
    if (isOpen())
        m_picker->save("week", tr("Export Weekly Report"), QFileInfo(m_store.path()).absolutePath() + "/" + exportName(true),
                       pdfFilter());
}

void Backend::pickerSelected(const QString &purpose, const QList<QUrl> &urls) {
    QStringList paths;
    for (const auto &url : urls)
        paths << (url.isLocalFile() ? url.toLocalFile() : url.toString());
    if (paths.isEmpty())
        return;
    if (purpose == "new")
        createProjectAt(paths.first());
    else if (purpose == "open")
        openProjectAt(paths.first());
    else if (purpose == "photos")
        addPhotosFrom(paths);
    else if (purpose == "corbel")
        setCorbelAt(paths.first());
    else if (purpose == "day" || purpose == "week")
        exportReportTo(paths.first(), purpose == "week");
}

bool Backend::createProjectAt(const QString &path) {
    QString target = path;
    if (!target.endsWith(".rafter"))
        target += ".rafter";
    Store store;
    const bool imperial = QLocale::system().measurementSystem() == QLocale::ImperialUSSystem;
    if (!store.create(target, QFileInfo(target).completeBaseName(), imperial)) {
        setError(store.error());
        return false;
    }
    store.close();
    return openProjectAt(target);
}

bool Backend::openProjectAt(const QString &path) {
    // Opened on the side first, so a file that isn't a diary leaves the
    // current one open.
    Store probe;
    if (!probe.open(path)) {
        setError(probe.error());
        return false;
    }
    probe.close();
    m_store.open(path);
    m_name = m_store.name();
    forgetImages();
    m_undo.clear();
    m_redo.clear();
    m_day = m_today = QDate::currentDate();
    rememberFolder(m_store.path());
    QSettings().setValue("lastProject", m_store.path());
    clearError();
    setNotice({});
    reloadCorbel();
    watchCorbel();
    emit projectChanged();
    emit dayChanged();
    emit todayChanged();
    emit historyChanged();
    refreshMarks();
    refreshSuggestions();
    refresh();
    return true;
}

void Backend::reopenLastProject() {
    const QString last = QSettings().value("lastProject").toString();
    if (!last.isEmpty() && QFileInfo::exists(last))
        openProjectAt(last);
}

void Backend::renameProject(const QString &name) {
    const QString trimmed = name.trimmed();
    if (!isOpen() || trimmed.isEmpty() || trimmed == m_name)
        return;
    if (!m_store.setName(trimmed)) {
        setError(m_store.error());
        return;
    }
    m_name = trimmed;
    emit projectChanged();
}

bool Backend::commit(Entry &entry, const QVariantMap &before) {
    if (!m_store.saveEntry(entry)) {
        setError(m_store.error());
        refresh();
        return false;
    }
    push({{entry.day, before, m_store.snapshot(entry.day, false)}});
    refresh();
    refreshMarks({entry.day});
    refreshSuggestions();
    return true;
}

void Backend::setField(const QString &field, const QVariant &value) {
    if (!isOpen())
        return;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    const QVariantMap was = Store::entryToMap(entry);
    if (field == "weather") {
        const int weather = value.toInt();
        entry.weather = weather >= 0 && weather < WeatherCount ? weather : -1;
    } else if (field == "high" || field == "low") {
        bool ok = false;
        double number = value.isNull() || value.toString().trimmed().isEmpty() ? qQNaN() : parseNumber(value, &ok);
        if (!std::isnan(number) && !ok) {
            setError(tr("%1 is not a temperature.").arg(value.toString()));
            return;
        }
        (field == "high" ? entry.high : entry.low) = number;
    } else if (field == "weatherNote") {
        entry.weatherNote = value.toString().trimmed();
    } else if (field == "work") {
        entry.work = value.toString();
    } else {
        return;
    }
    if (Store::entryToMap(entry) == was)
        return;
    clearError();
    commit(entry, before);
}

int Backend::addRow(const QString &kind) {
    if (!isOpen())
        return 0;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    if (kind == "crew")
        // A new crew row starts with the hours of the one above it, since a
        // site mostly keeps one working day.
        entry.crew << CrewRow{0, {}, {}, 1, entry.crew.isEmpty() ? 8.0 : entry.crew.last().hours};
    else if (kind == "delays")
        entry.delays << DelayRow{};
    else if (kind == "visitors")
        entry.visitors << VisitorRow{};
    else
        return 0;
    if (!commit(entry, before))
        return 0;
    const int id = kind == "crew"     ? entry.crew.last().id
                   : kind == "delays" ? entry.delays.last().id
                                      : entry.visitors.last().id;
    emit rowAdded(kind, id);
    return id;
}

void Backend::setRow(const QString &kind, int id, const QString &field, const QVariant &value) {
    if (!isOpen())
        return;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    const QVariantMap was = Store::entryToMap(entry);
    const QString text = value.toString().trimmed();
    bool ok = true;
    auto number = [&](double minimum, double maximum) {
        const double n = text.isEmpty() ? 0 : parseNumber(value, &ok);
        if (!ok)
            setError(tr("%1 is not a number.").arg(text));
        return qBound(minimum, n, maximum);
    };
    if (kind == "crew") {
        for (auto &row : entry.crew)
            if (row.id == id) {
                if (field == "trade") row.trade = text;
                else if (field == "company") row.company = text;
                else if (field == "workers") row.workers = int(std::lround(number(0, 9999)));
                else if (field == "hours") row.hours = number(0, 24);
            }
    } else if (kind == "delays") {
        for (auto &row : entry.delays)
            if (row.id == id) {
                if (field == "cause") row.cause = text;
                else if (field == "hours") row.hours = number(0, 24);
                else if (field == "description") row.description = text;
            }
    } else if (kind == "visitors") {
        for (auto &row : entry.visitors)
            if (row.id == id) {
                if (field == "name") row.name = text;
                else if (field == "company") row.company = text;
                else if (field == "purpose") row.purpose = text;
            }
    }
    if (!ok) {
        refresh();
        return;
    }
    if (Store::entryToMap(entry) == was) {
        // The field may show what was typed rather than what is kept (a
        // number written as "08"), so it is put back as stored.
        refresh();
        return;
    }
    clearError();
    commit(entry, before);
}

void Backend::removeRow(const QString &kind, int id) {
    if (!isOpen())
        return;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    const auto gone = [id](const auto &row) { return row.id == id; };
    qsizetype removed = 0;
    if (kind == "crew") removed = entry.crew.removeIf(gone);
    else if (kind == "delays") removed = entry.delays.removeIf(gone);
    else if (kind == "visitors") removed = entry.visitors.removeIf(gone);
    if (removed)
        commit(entry, before);
}

// Brings over the crew of the last day that had one, leaving out anyone the
// day already lists.
void Backend::copyCrew() {
    if (!isOpen() || !m_previousCrewDay.isValid())
        return;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    int added = 0;
    for (auto row : m_store.entry(m_previousCrewDay).crew) {
        bool listed = false;
        for (const auto &existing : entry.crew)
            listed = listed || (existing.trade == row.trade && existing.company == row.company);
        if (listed)
            continue;
        row.id = 0;
        entry.crew << row;
        ++added;
    }
    if (added)
        commit(entry, before);
}

void Backend::linkPunch(int number) {
    if (!isOpen())
        return;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    for (const auto &link : entry.links)
        if (link.number == number)
            return;
    for (const auto &item : m_corbel.items)
        if (item.number == number) {
            entry.links << PunchLink{0, item.number, item.title, item.trade, item.status};
            commit(entry, before);
            return;
        }
}

void Backend::unlinkPunch(int number) {
    if (!isOpen())
        return;
    const QVariantMap before = m_store.snapshot(m_day, false);
    Entry entry = m_store.entry(m_day);
    if (entry.links.removeIf([number](const PunchLink &link) { return link.number == number; }))
        commit(entry, before);
}

bool Backend::setCorbelAt(const QString &path) {
    if (!isOpen())
        return false;
    const QString absolute = QFileInfo(path).absoluteFilePath();
    const CorbelProject project = readCorbel(absolute);
    if (!project.ok) {
        setError(project.error);
        return false;
    }
    if (!m_store.setMeta("corbel", absolute)) {
        setError(m_store.error());
        return false;
    }
    clearError();
    reloadCorbel();
    watchCorbel();
    refresh();
    return true;
}

void Backend::clearCorbel() {
    if (!isOpen() || corbelPath().isEmpty())
        return;
    m_store.setMeta("corbel", {});
    reloadCorbel();
    watchCorbel();
    refresh();
}

void Backend::openCorbel() {
    if (corbelPath().isEmpty())
        return;
    const QString corbel = QStandardPaths::findExecutable("corbel");
    if (corbel.isEmpty()) {
        setError(tr("Corbel is not installed, so the punch list can't be opened from here."));
        return;
    }
    if (!QProcess::startDetached(corbel, {"open", corbelPath()}))
        setError(tr("Corbel could not be started."));
}

void Backend::reloadCorbel() {
    const QString path = corbelPath();
    m_corbel = path.isEmpty() ? CorbelProject{} : readCorbel(path);
    // A link that is still there shows its newest title and status.
    if (isOpen())
        refresh();
    else
        emit corbelChanged();
}

void Backend::watchCorbel() {
    const auto paths = m_corbelWatcher.files() + m_corbelWatcher.directories();
    if (!paths.isEmpty())
        m_corbelWatcher.removePaths(paths);
    const QString path = corbelPath();
    if (path.isEmpty())
        return;
    // Saving can replace the file, so its folder is watched too.
    m_corbelWatcher.addPath(QFileInfo(path).absolutePath());
    if (QFileInfo::exists(path))
        m_corbelWatcher.addPath(path);
}

bool Backend::addPhotoUrls(const QList<QUrl> &urls) {
    QStringList paths;
    for (const auto &url : urls)
        if (url.isLocalFile())
            paths << url.toLocalFile();
    return addPhotosFrom(paths) == paths.size() && !paths.isEmpty();
}

// Each photo is filed under the day it was taken, which the camera wrote
// into it; one that doesn't say goes to the day being looked at.
int Backend::addPhotosFrom(const QStringList &paths) {
    if (!isOpen() || paths.isEmpty())
        return 0;
    struct Loaded {
        QString name;
        ImportedPhoto photo;
        QDate day;
    };
    QList<Loaded> loaded;
    QStringList failures;
    for (const auto &path : paths) {
        QString error;
        ImportedPhoto photo = loadPhoto(path, &error);
        if (photo.jpeg.isEmpty()) {
            failures << error;
            continue;
        }
        const QDate day = photo.taken.isValid() ? photo.taken.date() : m_day;
        loaded << Loaded{QFileInfo(path).fileName(), photo, day};
    }

    QMap<QDate, int> perDay;
    for (const auto &item : loaded)
        perDay[item.day]++;
    Change change;
    for (auto it = perDay.begin(); it != perDay.end(); ++it)
        change << Step{it.key(), m_store.snapshot(it.key(), true), {}};
    int added = 0;
    for (const auto &item : loaded) {
        if (m_store.addPhoto(Photo{0, item.day, item.name, item.photo.taken, {}}, item.photo.jpeg))
            ++added;
        else
            failures << m_store.error();
    }
    for (auto &step : change)
        step.after = m_store.snapshot(step.day, true);
    if (added)
        push(change);
    QSettings().setValue("photoFolder", QFileInfo(paths.first()).absolutePath());

    // Say where photos from other days went, since they aren't on screen.
    QStringList elsewhere;
    for (auto it = perDay.begin(); it != perDay.end(); ++it)
        if (it.key() != m_day)
            elsewhere << tr("%1 (%2)").arg(QLocale().toString(it.key(), QLocale::ShortFormat)).arg(it.value());
    if (!elsewhere.isEmpty())
        setNotice(tr("Filed by the day they were taken: %1").arg(elsewhere.join(", ")));
    if (failures.isEmpty())
        clearError();
    else
        setError(failures.join("\n"));
    refreshMarks(perDay.keys());
    refresh();
    return added;
}

void Backend::removePhoto(int id) {
    const Photo photo = m_store.photo(id);
    if (!photo.id)
        return;
    const QVariantMap before = m_store.snapshot(photo.day, true);
    if (!m_store.removePhoto(id)) {
        setError(m_store.error());
        return;
    }
    push({{photo.day, before, m_store.snapshot(photo.day, true)}});
    forgetImages();
    refreshMarks({photo.day});
    refresh();
}

void Backend::setPhotoCaption(int id, const QString &caption) {
    Photo photo = m_store.photo(id);
    if (!photo.id || photo.caption == caption.trimmed())
        return;
    const QVariantMap before = m_store.snapshot(photo.day, true);
    photo.caption = caption.trimmed();
    if (!m_store.updatePhoto(photo)) {
        setError(m_store.error());
        return;
    }
    push({{photo.day, before, m_store.snapshot(photo.day, true)}});
    refresh();
}

QVariantList Backend::search(const QString &text) const {
    QVariantList list;
    if (!isOpen())
        return list;
    for (const auto &hit : m_store.search(text))
        list << QVariantMap{{"day", hit.day},       {"field", hit.field}, {"before", hit.before},
                            {"match", hit.match},   {"after", hit.after}};
    return list;
}

bool Backend::exportReportTo(const QString &path, bool weekly) {
    if (!isOpen())
        return false;
    QString target = path;
    if (!target.endsWith(".pdf", Qt::CaseInsensitive))
        target += ".pdf";
    QString error;
    const bool ok = weekly ? writeWeeklyReport(m_store, weekStart(m_day), target, &error)
                           : writeDailyReport(m_store, m_day, target, &error);
    if (!ok) {
        setError(error);
        return false;
    }
    clearError();
    m_lastExport = target;
    setNotice(tr("Report saved to %1").arg(QFileInfo(target).fileName()));
    return true;
}

void Backend::openExport() {
    if (!m_lastExport.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_lastExport));
}

void Backend::push(const Change &change) {
    m_undo.append(change);
    m_redo.clear();
    emit historyChanged();
}

void Backend::forgetImages() {
    // SQLite reuses the ids of deleted rows, so cached pictures are dropped
    // whenever a photo goes away rather than shown for a newcomer.
    ++m_generation;
    emit imagesChanged();
}

void Backend::apply(const Change &change, bool forward) {
    // Steps are undone in the reverse of the order they were done.
    QList<QDate> days;
    for (int i = 0; i < change.size(); ++i) {
        const Step &step = change[forward ? i : change.size() - 1 - i];
        if (!m_store.restore(step.day, forward ? step.after : step.before)) {
            setError(m_store.error());
            break;
        }
        days << step.day;
    }
    forgetImages();
    // Land on the day that changed, so the undo is visible.
    if (!days.isEmpty() && !days.contains(m_day)) {
        m_day = days.last();
        emit dayChanged();
        emit weekChanged();
    }
    refreshMarks(days);
    refreshSuggestions();
    refresh();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    const Change change = m_undo.takeLast();
    m_redo.append(change);
    apply(change, false);
    emit historyChanged();
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    const Change change = m_redo.takeLast();
    m_undo.append(change);
    apply(change, true);
    emit historyChanged();
}

void Backend::setError(const QString &message) {
    if (message == m_error)
        return;
    m_error = message;
    emit errorChanged();
}

void Backend::clearError() { setError({}); }

void Backend::setNotice(const QString &message) {
    m_notice = message;
    emit noticeChanged();
}

PhotoImageProvider::PhotoImageProvider(Backend *backend)
    : QQuickImageProvider(QQuickImageProvider::Image), m_backend(backend) {}

QImage PhotoImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const QImage image = m_backend->photoImage(id.section('/', 1, 1).toInt(), requestedSize);
    if (size)
        *size = image.size();
    return image;
}
