#pragma once

#include <QDate>
#include <QFileSystemWatcher>
#include <QObject>
#include <QQuickImageProvider>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include "corbel.h"
#include "rowmodel.h"
#include "store.h"

class FilePicker;

// The open diary as QML sees it: the day being looked at and its entry, the
// calendar's marks, the linked Corbel punch list, and undo. Every change is
// written to the diary as it happens, so there is never anything unsaved.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY projectChanged)
    Q_PROPERTY(QString projectName READ projectName NOTIFY projectChanged)
    Q_PROPERTY(QString projectPath READ projectPath NOTIFY projectChanged)
    Q_PROPERTY(bool imperial READ imperial WRITE setImperial NOTIFY projectChanged)
    Q_PROPERTY(QString unit READ unit NOTIFY projectChanged)
    Q_PROPERTY(int generation READ generation NOTIFY imagesChanged)
    Q_PROPERTY(QDate day READ day WRITE setDay NOTIFY dayChanged)
    Q_PROPERTY(QDate today READ today NOTIFY todayChanged)
    Q_PROPERTY(QVariantMap entry READ entry NOTIFY entryChanged)
    Q_PROPERTY(RowModel *crew READ crew CONSTANT)
    Q_PROPERTY(RowModel *delays READ delays CONSTANT)
    Q_PROPERTY(RowModel *visitors READ visitors CONSTANT)
    Q_PROPERTY(RowModel *links READ links CONSTANT)
    Q_PROPERTY(RowModel *photos READ photos CONSTANT)
    Q_PROPERTY(QDate previousCrewDay READ previousCrewDay NOTIFY entryChanged)
    Q_PROPERTY(QVariantMap marks READ marks NOTIFY marksChanged)
    Q_PROPERTY(int entryCount READ entryCount NOTIFY marksChanged)
    Q_PROPERTY(QVariantMap week READ week NOTIFY weekChanged)
    Q_PROPERTY(QStringList trades READ trades NOTIFY suggestionsChanged)
    Q_PROPERTY(QStringList companies READ companies NOTIFY suggestionsChanged)
    Q_PROPERTY(QStringList causes READ causes NOTIFY suggestionsChanged)
    Q_PROPERTY(QString corbelPath READ corbelPath NOTIFY corbelChanged)
    Q_PROPERTY(QString corbelName READ corbelName NOTIFY corbelChanged)
    Q_PROPERTY(QString corbelError READ corbelError NOTIFY corbelChanged)
    Q_PROPERTY(QVariantList punchItems READ punchItems NOTIFY corbelChanged)
    Q_PROPERTY(bool corbelInstalled READ corbelInstalled CONSTANT)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString lastExport READ lastExport NOTIFY noticeChanged)

public:
    explicit Backend(FilePicker *picker, QObject *parent = nullptr);
    ~Backend() override;

    bool isOpen() const { return m_store.isOpen(); }
    QString projectName() const { return m_name; }
    QString projectPath() const { return m_store.path(); }
    bool imperial() const { return isOpen() && m_store.imperial(); }
    void setImperial(bool imperial);
    QString unit() const;
    int generation() const { return m_generation; }
    QDate day() const { return m_day; }
    void setDay(const QDate &day);
    QDate today() const { return m_today; }
    QVariantMap entry() const;
    RowModel *crew() { return &m_crew; }
    RowModel *delays() { return &m_delays; }
    RowModel *visitors() { return &m_visitors; }
    RowModel *links() { return &m_links; }
    RowModel *photos() { return &m_photos; }
    QDate previousCrewDay() const { return m_previousCrewDay; }
    QVariantMap marks() const { return m_marks; }
    int entryCount() const { return m_marks.size(); }
    QVariantMap week() const;
    QStringList trades() const;
    QStringList companies() const { return m_companies; }
    QStringList causes() const;
    QString corbelPath() const { return isOpen() ? m_store.corbelPath() : QString(); }
    QString corbelName() const { return m_corbel.name; }
    QString corbelError() const { return m_corbel.error; }
    QVariantList punchItems() const;
    bool corbelInstalled() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString error() const { return m_error; }
    QString notice() const { return m_notice; }
    QString lastExport() const { return m_lastExport; }

    const Store &store() const { return m_store; }
    QImage photoImage(int id, const QSize &requested);
    // The first day of the week a day is in, by the language's own week.
    static QDate weekStart(const QDate &day);

    // Pickers: each asks the desktop's file chooser, then acts on the answer.
    Q_INVOKABLE void newProject();
    Q_INVOKABLE void openProject();
    Q_INVOKABLE void addPhotos();
    Q_INVOKABLE void chooseCorbel();
    Q_INVOKABLE void exportDay();
    Q_INVOKABLE void exportWeek();

    Q_INVOKABLE bool createProjectAt(const QString &path);
    Q_INVOKABLE bool openProjectAt(const QString &path);
    Q_INVOKABLE void reopenLastProject();
    Q_INVOKABLE int addPhotosFrom(const QStringList &paths);
    Q_INVOKABLE bool addPhotoUrls(const QList<QUrl> &urls);
    Q_INVOKABLE bool setCorbelAt(const QString &path);
    Q_INVOKABLE void clearCorbel();
    Q_INVOKABLE void openCorbel();
    Q_INVOKABLE bool exportReportTo(const QString &path, bool weekly);

    Q_INVOKABLE void stepDay(int days);
    Q_INVOKABLE void goToday() { setDay(m_today); }
    Q_INVOKABLE void renameProject(const QString &name);
    Q_INVOKABLE void setField(const QString &field, const QVariant &value);
    // Rows are "crew", "delays", or "visitors".
    Q_INVOKABLE int addRow(const QString &kind);
    Q_INVOKABLE void setRow(const QString &kind, int id, const QString &field, const QVariant &value);
    Q_INVOKABLE void removeRow(const QString &kind, int id);
    Q_INVOKABLE void copyCrew();
    Q_INVOKABLE void linkPunch(int number);
    Q_INVOKABLE void unlinkPunch(int number);
    Q_INVOKABLE void removePhoto(int id);
    Q_INVOKABLE void setPhotoCaption(int id, const QString &caption);
    Q_INVOKABLE QVariantList search(const QString &text) const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearNotice() { setNotice({}); }
    Q_INVOKABLE void openExport();

signals:
    void projectChanged();
    void dayChanged();
    void todayChanged();
    void entryChanged();
    void marksChanged();
    void weekChanged();
    void suggestionsChanged();
    void corbelChanged();
    void historyChanged();
    void errorChanged();
    void noticeChanged();
    void imagesChanged();
    // Asks QML to put keyboard focus on a new row's first field.
    void rowAdded(const QString &kind, int id);

private:
    // One undoable step changes one day; a change is the steps one action
    // took (photos are filed under every day they were taken on).
    struct Step {
        QDate day;
        QVariantMap before;
        QVariantMap after;
    };
    using Change = QList<Step>;

    void pickerSelected(const QString &purpose, const QList<QUrl> &urls);
    void setError(const QString &message);
    void setNotice(const QString &message);
    // Saves the day's entry as edited and records the edit for undo.
    bool commit(Entry &entry, const QVariantMap &before);
    void push(const Change &change);
    void apply(const Change &change, bool forward);
    void refresh();
    void refreshMarks(const QList<QDate> &days = {});
    void refreshSuggestions();
    void reloadCorbel();
    void watchCorbel();
    void forgetImages();
    QString folder() const;
    void rememberFolder(const QString &path);
    QString exportName(bool weekly) const;

    FilePicker *m_picker;
    Store m_store;
    QString m_name;
    int m_generation = 0;
    QDate m_day;
    QDate m_today;
    Entry m_entry;
    QDate m_previousCrewDay;
    RowModel m_crew{{"trade", "company", "workers", "hours"}};
    RowModel m_delays{{"cause", "hours", "description"}};
    RowModel m_visitors{{"name", "company", "purpose"}};
    RowModel m_links{{"number", "title", "trade", "floor", "status", "missing"}};
    RowModel m_photos{{"name", "taken", "caption"}};
    QVariantMap m_marks;
    QStringList m_trades, m_companies, m_causes;
    CorbelProject m_corbel;
    QFileSystemWatcher m_corbelWatcher;
    QTimer m_corbelDebounce;
    QTimer m_midnight;
    QList<Change> m_undo;
    QList<Change> m_redo;
    QString m_error;
    QString m_notice;
    QString m_lastExport;
};

// Serves photos to QML as image://photo/<generation>/<id>; the generation
// keeps a reopened diary from showing another diary's cached pictures.
class PhotoImageProvider : public QQuickImageProvider {
public:
    explicit PhotoImageProvider(Backend *backend);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    Backend *m_backend;
};
