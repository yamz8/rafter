#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

#include "backend.h"
#include "corbel.h"
#include "filepicker.h"
#include "photoimport.h"
#include "report.h"
#include "rowmodel.h"
#include "store.h"
#include "theme.h"
#include "translator.h"
#include "weather.h"

// Answers every dialog with the files it was given, as the portal would.
class FakePicker : public FilePicker {
public:
    QStringList answers;
    QString lastPurpose;
    void open(const QString &purpose, const QString &, const QList<FileFilter> &, bool, const QString &) override {
        lastPurpose = purpose;
        QList<QUrl> urls;
        for (const auto &answer : answers)
            urls << QUrl::fromLocalFile(answer);
        emit selected(purpose, urls);
    }
    void save(const QString &purpose, const QString &, const QString &, const FileFilter &) override {
        lastPurpose = purpose;
        emit selected(purpose, {QUrl::fromLocalFile(answers.value(0))});
    }
};

class RafterTests : public QObject {
    Q_OBJECT

private:
    static QString makeDiary(const QTemporaryDir &dir) {
        Store store;
        const QString path = dir.filePath("site.rafter");
        return store.create(path, "Site") ? path : QString();
    }
    // A JPEG with an EXIF DateTimeOriginal, as a camera writes it.
    static QString writePhoto(const QString &path, const QDateTime &taken, const QSize &size = {400, 300}) {
        QImage image(size, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QByteArray jpeg;
        QBuffer buffer(&jpeg);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "JPEG");
        if (taken.isValid()) {
            const QByteArray stamp = taken.toString("yyyy:MM:dd HH:mm:ss").toLatin1() + '\0';
            QByteArray tiff("II*\0", 4);
            auto u16 = [&](quint16 v) { tiff.append(char(v & 0xff)).append(char(v >> 8)); };
            auto u32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) tiff.append(char((v >> (8 * i)) & 0xff)); };
            const quint32 ifd0 = 8, exif = ifd0 + 18, value = exif + 18;
            u32(ifd0);
            u16(1); u16(0x8769); u16(4); u32(1); u32(exif); u32(0);
            u16(1); u16(0x9003); u16(2); u32(stamp.size()); u32(value); u32(0);
            tiff.append(stamp);
            const QByteArray app1 = QByteArray("Exif\0\0", 6) + tiff;
            QByteArray segment("\xff\xe1", 2);
            segment.append(char((app1.size() + 2) >> 8)).append(char((app1.size() + 2) & 0xff)).append(app1);
            jpeg.insert(2, segment);
        }
        QFile file(path);
        file.open(QIODevice::WriteOnly);
        file.write(jpeg);
        return path;
    }
    // A minimal Corbel project, with Corbel's own schema.
    static QString writeCorbel(const QTemporaryDir &dir) {
        const QString path = dir.filePath("site.corbel");
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "corbel-fixture");
            db.setDatabaseName(path);
            db.open();
            QSqlQuery q(db);
            q.exec("CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT)");
            q.exec("INSERT INTO meta VALUES ('name', 'Harbor St')");
            q.exec("CREATE TABLE plans (id INTEGER PRIMARY KEY, name TEXT NOT NULL, width INTEGER, height INTEGER,"
                   " image BLOB NOT NULL, position INTEGER NOT NULL)");
            q.exec("INSERT INTO plans VALUES (1, 'Level 1', 10, 10, x'00', 1)");
            q.exec("CREATE TABLE items (id INTEGER PRIMARY KEY, plan_id INTEGER NOT NULL, number INTEGER NOT NULL,"
                   " title TEXT, trade TEXT, assignee TEXT, notes TEXT, due TEXT, status INTEGER NOT NULL DEFAULT 0,"
                   " x REAL, y REAL, created TEXT)");
            q.exec("INSERT INTO items (plan_id, number, title, trade, status) VALUES (1, 1, 'Cracked tile', 'Tiling', 0)");
            q.exec("INSERT INTO items (plan_id, number, title, trade, status) VALUES (1, 2, 'Loose outlet', 'Electrical', 1)");
            q.exec("PRAGMA user_version = 1");
            db.close();
        }
        QSqlDatabase::removeDatabase("corbel-fixture");
        return path;
    }
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

private slots:
    // Settings (the last diary, the last folder) go to a test location, not
    // the user's own.
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void storeCreatesAndReopens()
    {
        QTemporaryDir dir;
        const QString path = makeDiary(dir);
        QVERIFY(!path.isEmpty());
        Store store;
        QVERIFY(store.open(path));
        QCOMPARE(store.name(), QString("Site"));
        QVERIFY(!store.imperial());
        QVERIFY(store.days().isEmpty());
    }

    void storeRefusesWhatIsNotADiary()
    {
        QTemporaryDir dir;
        write(dir.filePath("notes.rafter"), "hello");
        Store store;
        QVERIFY(!store.open(dir.filePath("notes.rafter")));
        QVERIFY(!store.create(dir.filePath("notes.rafter"), "x"));
        QCOMPARE(QFileInfo(dir.filePath("notes.rafter")).size(), 5);
        // A Corbel project is SQLite too, but not a diary.
        QVERIFY(!store.open(writeCorbel(dir)));
        QVERIFY(store.error().contains("not a Rafter diary"));
    }

    void entriesKeepTheirRowsAndBlankOnesGo()
    {
        QTemporaryDir dir;
        Store store;
        QVERIFY(store.open(makeDiary(dir)));
        const QDate day(2026, 10, 21);
        Entry entry = store.entry(day);
        QVERIFY(!entry.id);
        entry.weather = int(Weather::Rain);
        entry.high = 12;
        entry.crew << CrewRow{0, "Concrete", "Northside", 6, 7.5};
        entry.delays << DelayRow{0, "Weather", 3, "Rain"};
        QVERIFY(store.saveEntry(entry));
        QVERIFY(entry.id);
        QVERIFY(entry.crew.first().id);

        const Entry back = store.entry(day);
        QCOMPARE(back.weather, int(Weather::Rain));
        QCOMPARE(back.high, 12.0);
        QVERIFY(std::isnan(back.low));
        QCOMPARE(back.workers(), 6);
        QCOMPARE(back.crewHours(), 45.0);
        QCOMPARE(back.delayHours(), 3.0);
        QCOMPARE(store.days(), QList<QDate>{day});

        Entry blank = back;
        blank.weather = -1;
        blank.high = qQNaN();
        blank.crew.clear();
        blank.delays.clear();
        QVERIFY(store.saveEntry(blank));
        QVERIFY(!store.entry(day).id);
        QVERIFY(store.days().isEmpty());
    }

    void restoringAnEntryLeavesPhotosBe()
    {
        QTemporaryDir dir;
        Store store;
        QVERIFY(store.open(makeDiary(dir)));
        const QDate day(2026, 10, 22);
        QVERIFY(store.addPhoto(Photo{0, day, "a.jpg", {}, {}}, "jpeg"));
        const QVariantMap empty = store.snapshot(day, false);
        Entry entry = store.entry(day);
        entry.work = "Poured slab";
        QVERIFY(store.saveEntry(entry));
        QVERIFY(store.restore(day, empty));
        QVERIFY(!store.entry(day).id);
        QCOMPARE(store.photos(day).size(), 1);
        // A snapshot that carries photos does change them.
        QVERIFY(store.restore(day, QVariantMap{{"photos", QVariantList{}}}));
        QVERIFY(store.photos(day).isEmpty());
    }

    void searchFindsEveryField()
    {
        QTemporaryDir dir;
        Store store;
        QVERIFY(store.open(makeDiary(dir)));
        Entry a = store.entry(QDate(2026, 10, 20));
        a.work = "Formwork for the level 3 slab, east bay.";
        QVERIFY(store.saveEntry(a));
        Entry b = store.entry(QDate(2026, 10, 22));
        b.visitors << VisitorRow{0, "R. Lindqvist", "City", "Pre-pour inspection of the SLAB"};
        QVERIFY(store.saveEntry(b));
        const auto hits = store.search("slab");
        QCOMPARE(hits.size(), 2);
        QCOMPARE(hits[0].day, QDate(2026, 10, 22));
        QCOMPARE(hits[0].match, QString("SLAB"));
        QCOMPARE(hits[1].before + hits[1].match + hits[1].after, a.work);
        QVERIFY(store.search("nothing like it").isEmpty());
    }

    void readsWhenAPhotoWasTaken()
    {
        QTemporaryDir dir;
        const QDateTime taken(QDate(2026, 10, 21), QTime(9, 14, 5));
        const QString path = writePhoto(dir.filePath("a.jpg"), taken, QSize(3000, 1500));
        const auto modified = QFileInfo(path).lastModified();
        QString error;
        const ImportedPhoto photo = loadPhoto(path, &error);
        QCOMPARE(photo.taken, taken);
        // Photos are kept no larger than 2000 pixels on their long side.
        QCOMPARE(QImage::fromData(photo.jpeg).size(), QSize(2000, 1000));
        QCOMPARE(QFileInfo(path).lastModified(), modified);
        QVERIFY(!loadPhoto(writePhoto(dir.filePath("b.jpg"), {}), &error).taken.isValid());
        write(dir.filePath("broken.jpg"), "not a photo");
        QVERIFY(loadPhoto(dir.filePath("broken.jpg"), &error).jpeg.isEmpty());
        QVERIFY(error.contains("broken.jpg"));
    }

    void backendEditsAndUndoes()
    {
        QTemporaryDir dir;
        Backend backend(nullptr);
        QVERIFY(backend.openProjectAt(makeDiary(dir)));
        backend.setDay(QDate(2026, 10, 24));
        backend.setField("weather", int(Weather::Clear));
        backend.setField("high", "17,5");
        backend.setField("work", "Second fix electrical");
        QCOMPARE(backend.entry().value("weather").toInt(), int(Weather::Clear));
        QCOMPARE(backend.entry().value("high").toDouble(), 17.5);
        QCOMPARE(backend.marks().value("2026-10-24").toInt(), 1);

        backend.undo();
        QVERIFY(backend.entry().value("work").toString().isEmpty());
        backend.undo();
        backend.undo();
        QVERIFY(!backend.entry().value("exists").toBool());
        QVERIFY(backend.marks().isEmpty());
        backend.redo();
        QCOMPARE(backend.entry().value("weather").toInt(), int(Weather::Clear));

        // An edit that changes nothing leaves no undo step.
        QSignalSpy history(&backend, &Backend::historyChanged);
        backend.setField("weather", int(Weather::Clear));
        QCOMPARE(history.size(), 0);

        backend.setField("high", "warm");
        QVERIFY(!backend.error().isEmpty());
    }

    void undoReturnsToTheDayItChanged()
    {
        QTemporaryDir dir;
        Backend backend(nullptr);
        QVERIFY(backend.openProjectAt(makeDiary(dir)));
        backend.setDay(QDate(2026, 10, 20));
        backend.setField("work", "Formwork");
        backend.setDay(QDate(2026, 10, 24));
        backend.undo();
        QCOMPARE(backend.day(), QDate(2026, 10, 20));
    }

    void rowsAreAddedEditedAndRemoved()
    {
        QTemporaryDir dir;
        Backend backend(nullptr);
        QVERIFY(backend.openProjectAt(makeDiary(dir)));
        backend.setDay(QDate(2026, 10, 23));
        QSignalSpy added(&backend, &Backend::rowAdded);
        const int id = backend.addRow("crew");
        QVERIFY(id);
        QCOMPARE(added.size(), 1);
        backend.setRow("crew", id, "trade", " Electrical ");
        backend.setRow("crew", id, "workers", "4");
        backend.setRow("crew", id, "hours", "7.5");
        QCOMPARE(backend.crew()->get(0).value("trade").toString(), QString("Electrical"));
        QCOMPARE(backend.entry().value("crewHours").toDouble(), 30.0);
        QVERIFY(backend.trades().contains("Electrical"));

        // A new crew row starts with the hours of the one above.
        const int second = backend.addRow("crew");
        QCOMPARE(backend.crew()->get(1).value("hours").toDouble(), 7.5);
        backend.setRow("crew", second, "workers", "many");
        QVERIFY(!backend.error().isEmpty());
        backend.removeRow("crew", second);
        QCOMPARE(backend.crew()->rowCount(), 1);

        const int delay = backend.addRow("delays");
        backend.setRow("delays", delay, "cause", "Weather");
        backend.setRow("delays", delay, "hours", "30");
        // Nobody loses more than a day.
        QCOMPARE(backend.entry().value("delayHours").toDouble(), 24.0);
        QCOMPARE(backend.marks().value("2026-10-23").toInt(), 3);
    }

    void crewCarriesOverFromTheLastDay()
    {
        QTemporaryDir dir;
        Backend backend(nullptr);
        QVERIFY(backend.openProjectAt(makeDiary(dir)));
        backend.setDay(QDate(2026, 10, 20));
        backend.setRow("crew", backend.addRow("crew"), "company", "Volt & Co");
        backend.setRow("crew", backend.addRow("crew"), "company", "Harbor Build");
        backend.setDay(QDate(2026, 10, 23));
        QCOMPARE(backend.previousCrewDay(), QDate(2026, 10, 20));
        backend.setRow("crew", backend.addRow("crew"), "company", "Volt & Co");
        backend.copyCrew();
        QCOMPARE(backend.crew()->rowCount(), 2);
    }

    void photosAreFiledByTheDayTheyWereTaken()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker);
        QVERIFY(backend.openProjectAt(makeDiary(dir)));
        backend.setDay(QDate(2026, 10, 24));
        picker.answers = {writePhoto(dir.filePath("late.jpg"), QDateTime(QDate(2026, 10, 24), QTime(14, 20))),
                          writePhoto(dir.filePath("early.jpg"), QDateTime(QDate(2026, 10, 24), QTime(8, 31))),
                          writePhoto(dir.filePath("before.jpg"), QDateTime(QDate(2026, 10, 21), QTime(9, 0))),
                          writePhoto(dir.filePath("plain.jpg"), {})};
        backend.addPhotos();
        QCOMPARE(picker.lastPurpose, QString("photos"));
        QCOMPARE(backend.photos()->rowCount(), 3);
        // Sorted by when they were taken, and the one that doesn't say is last.
        QCOMPARE(backend.photos()->get(0).value("name").toString(), QString("plain.jpg"));
        QCOMPARE(backend.photos()->get(1).value("name").toString(), QString("early.jpg"));
        QCOMPARE(backend.store().photos(QDate(2026, 10, 21)).size(), 1);
        QVERIFY(!backend.notice().isEmpty());
        QCOMPARE(backend.marks().value("2026-10-21").toInt(), 4);

        const int id = backend.photos()->get(1).value("id").toInt();
        backend.setPhotoCaption(id, "Lobby tiling ");
        QCOMPARE(backend.photos()->get(1).value("caption").toString(), QString("Lobby tiling"));
        backend.removePhoto(id);
        QCOMPARE(backend.photos()->rowCount(), 2);
        backend.undo();
        QCOMPARE(backend.photos()->rowCount(), 3);
        backend.undo();
        backend.undo();
        QCOMPARE(backend.store().photos(QDate(2026, 10, 21)).size(), 0);
        QCOMPARE(backend.store().photos(QDate(2026, 10, 24)).size(), 0);
    }

    void linksCorbelPunchItems()
    {
        QTemporaryDir dir;
        Backend backend(nullptr);
        QVERIFY(backend.openProjectAt(makeDiary(dir)));
        const QString corbel = writeCorbel(dir);
        const CorbelProject project = readCorbel(corbel);
        QVERIFY(project.ok);
        QCOMPARE(project.name, QString("Harbor St"));
        QCOMPARE(project.items.size(), 2);
        QCOMPARE(project.items[1].floor, QString("Level 1"));

        QVERIFY(backend.setCorbelAt(corbel));
        QCOMPARE(backend.corbelName(), QString("Harbor St"));
        backend.linkPunch(2);
        QCOMPARE(backend.links()->rowCount(), 1);
        QCOMPARE(backend.links()->get(0).value("title").toString(), QString("Loose outlet"));
        QVERIFY(backend.punchItems().value(1).toMap().value("linked").toBool());
        QCOMPARE(backend.store().entry(backend.day()).links.first().status, 1);

        // An item Corbel no longer has shows as it was, marked missing.
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "corbel-edit");
            db.setDatabaseName(corbel);
            db.open();
            QSqlQuery(db).exec("DELETE FROM items WHERE number = 2");
            db.close();
        }
        QSqlDatabase::removeDatabase("corbel-edit");
        QVERIFY(backend.setCorbelAt(corbel));
        QVERIFY(backend.links()->get(0).value("missing").toBool());
        QCOMPARE(backend.links()->get(0).value("title").toString(), QString("Loose outlet"));
        backend.unlinkPunch(2);
        QCOMPARE(backend.links()->rowCount(), 0);

        QVERIFY(!backend.setCorbelAt(dir.filePath("site.rafter")));
        QVERIFY(!backend.error().isEmpty());
    }

    void writesDailyAndWeeklyReports()
    {
        QTemporaryDir dir;
        Store store;
        QVERIFY(store.open(makeDiary(dir)));
        Entry entry = store.entry(QDate(2026, 10, 21));
        entry.weather = int(Weather::Rain);
        entry.work = QString("Rebar fixing level 3. ").repeated(200);
        entry.crew << CrewRow{0, "Concrete", "Northside", 6, 5};
        entry.delays << DelayRow{0, "Weather", 3, "Heavy rain"};
        QVERIFY(store.saveEntry(entry));
        QImage image(200, 100, QImage::Format_RGB32);
        image.fill(Qt::gray);
        QByteArray jpeg;
        QBuffer buffer(&jpeg);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "JPEG");
        QVERIFY(store.addPhoto(Photo{0, QDate(2026, 10, 21), "a.jpg", {}, "Deck"}, jpeg));

        QString error;
        QVERIFY(writeDailyReport(store, QDate(2026, 10, 21), dir.filePath("day.pdf"), &error));
        QVERIFY(writeWeeklyReport(store, Backend::weekStart(QDate(2026, 10, 21)), dir.filePath("week.pdf"), &error));
        QVERIFY(writeDailyReport(store, QDate(2026, 10, 25), dir.filePath("empty.pdf"), &error));
        for (const char *name : {"day.pdf", "week.pdf", "empty.pdf"}) {
            QFile pdf(dir.filePath(name));
            QVERIFY(pdf.open(QIODevice::ReadOnly));
            QVERIFY(pdf.read(5) == "%PDF-");
        }
        QVERIFY(!writeDailyReport(store, QDate(2026, 10, 21), dir.filePath("missing/day.pdf"), &error));
        QVERIFY(!error.isEmpty());
    }

    void weeksStartOnTheLanguagesFirstDay()
    {
        QLocale::setDefault(QLocale("en_US"));
        QCOMPARE(Backend::weekStart(QDate(2026, 10, 24)), QDate(2026, 10, 18));
        QLocale::setDefault(QLocale("da_DK"));
        QCOMPARE(Backend::weekStart(QDate(2026, 10, 24)), QDate(2026, 10, 19));
        QCOMPARE(Backend::weekStart(QDate(2026, 10, 19)), QDate(2026, 10, 19));
        QLocale::setDefault(QLocale::c());
    }

    void rowModelChangesOnlyWhatDiffers()
    {
        RowModel model({"name"});
        model.setRows({QVariantMap{{"id", 1}, {"name", "a"}}, QVariantMap{{"id", 2}, {"name", "b"}}});
        QSignalSpy changed(&model, &RowModel::dataChanged);
        QSignalSpy reset(&model, &RowModel::modelReset);
        QSignalSpy inserted(&model, &RowModel::rowsInserted);
        QSignalSpy removed(&model, &RowModel::rowsRemoved);
        model.setRows({QVariantMap{{"id", 1}, {"name", "a"}}, QVariantMap{{"id", 2}, {"name", "c"}}});
        QCOMPARE(changed.size(), 1);
        model.setRows({QVariantMap{{"id", 1}, {"name", "a"}}, QVariantMap{{"id", 2}, {"name", "c"}},
                       QVariantMap{{"id", 3}, {"name", "d"}}});
        QCOMPARE(inserted.size(), 1);
        model.setRows({QVariantMap{{"id", 1}, {"name", "a"}}, QVariantMap{{"id", 3}, {"name", "d"}}});
        QCOMPARE(removed.size(), 1);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(model.indexOf(3), 1);
    }

    void weatherHasAnIconAndAName()
    {
        for (int i = 0; i < WeatherCount; ++i) {
            QCOMPARE(weatherFromKey(weatherKey(i)), i);
            QVERIFY(!weatherName(i).isEmpty());
            const QImage icon = weatherIcon(i, 48, Qt::white);
            bool drawn = false;
            for (int y = 0; y < icon.height() && !drawn; ++y)
                for (int x = 0; x < icon.width() && !drawn; ++x)
                    drawn = qAlpha(icon.pixel(x, y)) > 0;
            QVERIFY2(drawn, qPrintable(weatherKey(i)));
        }
        QCOMPARE(weatherFromKey("hail"), -1);
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    // Every catalog shipped is valid JSON, and the translations keep the
    // placeholders of the English they replace.
    void catalogsKeepTheirPlaceholders()
    {
        const QStringList catalogs = QDir(":/i18n").entryList({"*.json"});
        QVERIFY(catalogs.contains("en.json"));
        for (const auto &name : catalogs) {
            QFile file(":/i18n/" + name);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QJsonParseError error;
            const QJsonObject object = QJsonDocument::fromJson(file.readAll(), &error).object();
            QVERIFY2(error.error == QJsonParseError::NoError, qPrintable(name));
            for (auto it = object.begin(); it != object.end(); ++it) {
                const QStringList forms = it.value().isObject()
                    ? QVariant(it.value().toObject().toVariantMap().values()).toStringList()
                    : QStringList{it.value().toString()};
                for (const auto &form : forms)
                    for (const char *holder : {"%1", "%2", "%3"})
                        if (it.key().contains(holder))
                            QVERIFY2(form.contains(holder), qPrintable(name + ": " + it.key()));
            }
        }
    }
};

QTEST_MAIN(RafterTests)
#include "rafter_tests.moc"
