#include "report.h"

#include "corbel.h"
#include "weather.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextLayout>
#include <cmath>
#include <functional>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Report", text); }
QString tr(const char *text, int n) { return QCoreApplication::translate("Report", text, nullptr, n); }

constexpr int Dpi = 150;
const QColor Ink(0x1d, 0x1d, 0x1f);
const QColor Faint(0x6e, 0x6e, 0x73);
const QColor Rule(0xd2, 0xd2, 0xd7);
const QColor Shade(0xf2, 0xf2, 0xf4);

QFont font(qreal points, bool bold = false) {
    QFont f;
    f.setPointSizeF(points);
    f.setBold(bold);
    return f;
}

// Whole numbers without decimals, others with one: 8, 7.5 (7,5 in Danish).
QString number(double value) {
    const double rounded = std::round(value * 10) / 10;
    return QLocale().toString(rounded, 'f', std::fmod(rounded, 1.0) == 0 ? 0 : 1);
}

QString temperatures(const Entry &entry, bool imperial) {
    const QString unit = temperatureUnit(imperial);
    const bool high = !std::isnan(entry.high), low = !std::isnan(entry.low);
    if (high && low)
        return QString("%1° / %2%3").arg(number(entry.high), number(entry.low), unit);
    if (high || low)
        return number(high ? entry.high : entry.low) + unit;
    return {};
}

// The colors a punch item's status prints in, the same as Corbel's report.
QColor statusPrintColor(int status) {
    switch (status) {
    case 1: return QColor(0xf5, 0xa5, 0x24);
    case 2: return QColor(0x30, 0xa4, 0x6c);
    default: return QColor(0xe5, 0x48, 0x4d);
    }
}

QString statusLabel(int status) {
    switch (status) {
    case 1: return QCoreApplication::translate("Status", "In progress");
    case 2: return QCoreApplication::translate("Status", "Done");
    default: return QCoreApplication::translate("Status", "Open");
    }
}

struct Column {
    QString title;
    qreal share;
    bool numeric = false;
};

// Pages being laid out from top to bottom, each with the diary's name and
// its number at the foot.
class Document {
public:
    Document(QPdfWriter &writer, QPainter &painter, const QString &footer)
        : writer(writer), painter(painter), footer(footer) {
        const QSizeF size = writer.pageLayout().paintRectPixels(Dpi).size();
        area = QRectF(0, 0, size.width(), size.height() - 50);
        rtl = QLocale().textDirection() == Qt::RightToLeft;
        lead = rtl ? Qt::AlignRight : Qt::AlignLeft;
    }

    QPdfWriter &writer;
    QPainter &painter;
    QString footer;
    QRectF area;
    qreal y = 0;
    int page = 0;
    bool rtl = false;
    int lead = Qt::AlignLeft;

    qreal width() const { return area.width(); }
    bool fits(qreal height) const { return y + height <= area.bottom(); }
    void ensure(qreal height) {
        if (!fits(height))
            next();
    }

    void next() {
        if (page)
            writer.newPage();
        ++page;
        y = area.top();
        const QRectF foot(0, area.bottom() + 16, width(), 34);
        painter.setPen(QPen(Rule, 1));
        painter.drawLine(QPointF(0, foot.top()), QPointF(width(), foot.top()));
        text(foot.adjusted(0, 4, 0, 0), footer, font(8), Faint, lead);
        text(foot.adjusted(0, 4, 0, 0), QLocale().toString(page), font(8), Faint, rtl ? Qt::AlignLeft : Qt::AlignRight);
    }

    void text(const QRectF &rect, const QString &value, const QFont &f, const QColor &color, int flags) {
        painter.setFont(f);
        painter.setPen(color);
        painter.drawText(rect, flags | Qt::AlignVCenter | Qt::TextSingleLine,
                         QFontMetricsF(f, &writer).elidedText(value, Qt::ElideRight, rect.width()));
    }

    qreal wrappedHeight(const QString &value, const QFont &f, qreal w) const {
        return QFontMetricsF(f, &writer).boundingRect(QRectF(0, 0, w, 1e6), Qt::TextWordWrap, value).height();
    }

    void heading(const QString &title, qreal room = 120) {
        ensure(60 + room);
        y += 18;
        text(QRectF(0, y, width(), 40), title, font(12, true), Ink, lead);
        y += 44;
    }

    // Text that wraps and carries on onto the next page, a line at a time.
    void paragraph(const QString &value, const QFont &f, const QColor &color) {
        const QFontMetricsF metrics(f, &writer);
        for (const QString &block : value.split('\n')) {
            QTextLayout layout(block, f, &writer);
            QTextOption option;
            option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            option.setTextDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
            option.setAlignment(Qt::Alignment(lead));
            layout.setTextOption(option);
            layout.beginLayout();
            QList<QTextLine> lines;
            for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
                line.setLineWidth(width());
                lines << line;
            }
            layout.endLayout();
            if (lines.isEmpty()) {
                y += metrics.lineSpacing();
                continue;
            }
            painter.setPen(color);
            for (const auto &line : lines) {
                ensure(metrics.lineSpacing());
                line.draw(&painter, QPointF(0, y - line.y()));
                y += metrics.lineSpacing();
            }
        }
    }

    // A table whose cells wrap, its header repeated on every page it spans.
    // The last row is a bold total when asked.
    void table(const QList<Column> &columns, const QList<QStringList> &rows, bool total = false,
               const std::function<QColor(int)> &dot = {}, int dotColumn = -1) {
        const qreal pad = 10, minimum = 36;
        auto rect = [&](int index, qreal top, qreal height) {
            qreal start = 0;
            for (int i = 0; i < index; ++i)
                start += columns[i].share * width();
            const qreal w = columns[index].share * width();
            // Every cell but the first keeps clear of the one before it, so a
            // right-aligned number never runs into the text beside it.
            const qreal inset = index ? pad : 0;
            return QRectF(rtl ? width() - start - w + pad : start + inset, top, w - pad - inset, height);
        };
        auto header = [&] {
            for (int i = 0; i < columns.size(); ++i)
                text(rect(i, y, minimum), columns[i].title, font(8.5, true), Faint,
                     columns[i].numeric ? (rtl ? Qt::AlignLeft : Qt::AlignRight) : lead);
            y += minimum;
            painter.setPen(QPen(Ink, 2));
            painter.drawLine(QPointF(0, y), QPointF(width(), y));
        };
        ensure(minimum * 2 + 4);
        header();
        for (int r = 0; r < rows.size(); ++r) {
            const bool bold = total && r == rows.size() - 1;
            const QFont f = font(9.5, bold);
            const qreal dotSpace = 22;
            qreal height = minimum;
            for (int i = 0; i < columns.size(); ++i) {
                const qreal w = rect(i, 0, 0).width() - (i == dotColumn ? dotSpace : 0);
                height = qMax(height, wrappedHeight(rows[r].value(i), f, w) + 14);
            }
            if (!fits(height)) {
                next();
                header();
            }
            if (bold) {
                painter.fillRect(QRectF(0, y, width(), height), Shade);
            }
            for (int i = 0; i < columns.size(); ++i) {
                QRectF cell = rect(i, y, height);
                if (i == dotColumn && dot && !bold) {
                    const qreal d = 13;
                    const qreal dotX = rtl ? cell.right() - d : cell.left();
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(dot(r));
                    painter.drawEllipse(QRectF(dotX, cell.center().y() - d / 2, d, d));
                    cell.adjust(rtl ? 0 : dotSpace, 0, rtl ? -dotSpace : 0, 0);
                }
                painter.setFont(f);
                painter.setPen(Ink);
                const int align = columns[i].numeric ? (rtl ? Qt::AlignLeft : Qt::AlignRight) : lead;
                painter.drawText(cell, align | Qt::AlignVCenter | Qt::TextWordWrap, rows[r].value(i));
            }
            y += height;
            painter.setPen(QPen(bold ? Ink : Rule, 1));
            painter.drawLine(QPointF(0, y), QPointF(width(), y));
        }
    }
};

// Everything a report says about one day.
struct Day {
    Entry entry;
    QList<Photo> photos;
};

QString summaryLine(const Day &day) {
    QStringList parts;
    if (!day.entry.crew.isEmpty()) {
        parts << tr("%n workers", day.entry.workers());
        parts << tr("%1 worker-hours").arg(number(day.entry.crewHours()));
    }
    if (!day.entry.delays.isEmpty())
        parts << tr("%1 h lost to delays").arg(number(day.entry.delayHours()));
    if (!day.photos.isEmpty())
        parts << tr("%n photos", day.photos.size());
    return parts.join(" · ");
}

void writeDay(Document &doc, const Store &store, const Day &day, const CorbelProject &corbel, bool imperial) {
    const Entry &entry = day.entry;
    doc.next();
    doc.text(QRectF(0, doc.y, doc.width(), 54), QLocale().toString(entry.day, QLocale::LongFormat), font(19, true),
             Ink, doc.lead);
    doc.y += 56;
    doc.text(QRectF(0, doc.y, doc.width(), 30), tr("Site diary · %1").arg(store.name()), font(10), Faint, doc.lead);
    doc.y += 40;

    // Weather, with its icon.
    if (entry.weather >= 0 || !std::isnan(entry.high) || !std::isnan(entry.low) || !entry.weatherNote.isEmpty()) {
        const qreal icon = 56;
        qreal x = doc.rtl ? doc.width() - icon : 0;
        if (entry.weather >= 0)
            doc.painter.drawImage(QRectF(x, doc.y, icon, icon), weatherIcon(entry.weather, int(icon * 2), Ink));
        const qreal textX = entry.weather >= 0 ? icon + 18 : 0;
        const QRectF line(doc.rtl ? 0 : textX, doc.y, doc.width() - textX, icon);
        QStringList parts{weatherName(entry.weather), temperatures(entry, imperial)};
        parts.removeAll(QString());
        doc.text(line.adjusted(0, 0, 0, -icon / 2), parts.join(" · "), font(12, true), Ink, doc.lead);
        doc.text(line.adjusted(0, icon / 2, 0, 0), entry.weatherNote, font(10), Faint, doc.lead);
        doc.y += icon + 12;
    }
    const QString summary = summaryLine(day);
    if (!summary.isEmpty()) {
        doc.text(QRectF(0, doc.y, doc.width(), 30), summary, font(10), Ink, doc.lead);
        doc.y += 34;
    }

    if (entry.isBlank() && day.photos.isEmpty()) {
        doc.y += 20;
        doc.text(QRectF(0, doc.y, doc.width(), 30), tr("Nothing was recorded for this day."), font(10), Faint, doc.lead);
        doc.y += 34;
        return;
    }

    if (!entry.crew.isEmpty()) {
        doc.heading(tr("Crew on site"));
        QList<QStringList> rows;
        for (const auto &row : entry.crew)
            rows << QStringList{row.trade, row.company, QLocale().toString(row.workers), number(row.hours),
                                number(row.workers * row.hours)};
        rows << QStringList{tr("Total"), {}, QLocale().toString(entry.workers()), {}, number(entry.crewHours())};
        doc.table({{tr("Trade"), .26}, {tr("Company"), .34}, {tr("Workers"), .12, true}, {tr("Hours"), .12, true},
                   {tr("Worker-hours"), .16, true}},
                  rows, true);
    }

    if (!entry.work.trimmed().isEmpty()) {
        doc.heading(tr("Work done"), 60);
        doc.paragraph(entry.work.trimmed(), font(10), Ink);
    }

    if (!entry.delays.isEmpty()) {
        doc.heading(tr("Delays"));
        QList<QStringList> rows;
        for (const auto &row : entry.delays)
            rows << QStringList{row.cause, number(row.hours), row.description};
        rows << QStringList{tr("Total"), number(entry.delayHours()), {}};
        doc.table({{tr("Cause"), .24}, {tr("Hours lost"), .14, true}, {tr("What happened"), .62}}, rows, true);
    }

    if (!entry.visitors.isEmpty()) {
        doc.heading(tr("Visitors"));
        QList<QStringList> rows;
        for (const auto &row : entry.visitors)
            rows << QStringList{row.name, row.company, row.purpose};
        doc.table({{tr("Name"), .28}, {tr("Company"), .30}, {tr("Purpose"), .42}}, rows);
    }

    if (!entry.links.isEmpty()) {
        doc.heading(tr("Punch items"));
        QHash<int, PunchItem> live;
        for (const auto &item : corbel.items)
            live.insert(item.number, item);
        QList<QStringList> rows;
        QList<int> statuses;
        for (const auto &link : entry.links) {
            const PunchItem item = live.value(link.number, PunchItem{link.number, link.title, link.trade, {}, {}, link.status});
            rows << QStringList{QLocale().toString(item.number), item.title, item.trade, item.floor, statusLabel(item.status)};
            statuses << item.status;
        }
        doc.table({{"#", .07}, {tr("Item"), .41}, {tr("Trade"), .16}, {tr("Floor"), .17}, {tr("Status"), .19}}, rows,
                  false, [&](int row) { return statusPrintColor(statuses.value(row)); }, 4);
    }

    // Photos two to a row, each with when it was taken and its caption.
    if (!day.photos.isEmpty()) {
        const qreal gap = 24, w = (doc.width() - gap) / 2, h = w * .72, label = 60;
        doc.heading(tr("Photos"), h + label);
        for (int i = 0; i < day.photos.size(); i += 2) {
            doc.ensure(h + label + gap);
            for (int column = 0; column < 2 && i + column < day.photos.size(); ++column) {
                const Photo &photo = day.photos[i + column];
                QImage image = QImage::fromData(store.photoData(photo.id));
                const qreal cellX = column * (w + gap);
                const qreal x = doc.rtl ? doc.width() - cellX - w : cellX;
                if (!image.isNull()) {
                    image = image.scaled(QSize(1200, 1200), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    const QSizeF size = QSizeF(image.size()).scaled(QSizeF(w, h), Qt::KeepAspectRatio);
                    doc.painter.drawImage(QRectF(x + (w - size.width()) / 2, doc.y + (h - size.height()) / 2, size.width(),
                                                 size.height()),
                                          image);
                }
                QString caption = photo.taken.isValid() ? QLocale().toString(photo.taken.time(), QLocale::ShortFormat) : QString();
                if (!photo.caption.isEmpty())
                    caption = caption.isEmpty() ? photo.caption : caption + " · " + photo.caption;
                doc.painter.setFont(font(9));
                doc.painter.setPen(Faint);
                doc.painter.drawText(QRectF(x, doc.y + h + 6, w, label - 8), doc.lead | Qt::AlignTop | Qt::TextWordWrap, caption);
            }
            doc.y += h + label + gap;
        }
    }
}

// Writes pages into the file through a QSaveFile, so the PDF appears only
// once it is complete and a failed export leaves no half-written file.
bool writePdf(const QString &path, const QString &title, const std::function<void(Document &)> &draw, QString *error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = tr("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    {
        QPdfWriter writer(&file);
        writer.setTitle(title);
        writer.setCreator("Rafter");
        writer.setResolution(Dpi);
        // US sites print on Letter, everyone else on A4.
        const bool letter = QLocale().measurementSystem() == QLocale::ImperialUSSystem;
        writer.setPageLayout(QPageLayout(QPageSize(letter ? QPageSize::Letter : QPageSize::A4), QPageLayout::Portrait,
                                         QMarginsF(16, 16, 16, 14), QPageLayout::Millimeter));
        QPainter painter(&writer);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        Document doc(writer, painter, title);
        draw(doc);
        if (!painter.end()) {
            file.cancelWriting();
            *error = tr("Could not write %1.").arg(path);
            return false;
        }
    }
    if (!file.commit()) {
        *error = tr("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

CorbelProject linkedCorbel(const Store &store) {
    return store.corbelPath().isEmpty() ? CorbelProject{} : readCorbel(store.corbelPath());
}
}

bool writeDailyReport(const Store &store, const QDate &day, const QString &path, QString *error) {
    const Day data{store.entry(day), store.photos(day)};
    const CorbelProject corbel = linkedCorbel(store);
    const QString title = tr("%1 · Daily report %2").arg(store.name(), QLocale().toString(day, QLocale::ShortFormat));
    return writePdf(path, title, [&](Document &doc) { writeDay(doc, store, data, corbel, store.imperial()); }, error);
}

bool writeWeeklyReport(const Store &store, const QDate &firstDay, const QString &path, QString *error) {
    const QDate lastDay = firstDay.addDays(6);
    QList<Day> days;
    for (QDate d = firstDay; d <= lastDay; d = d.addDays(1))
        days << Day{store.entry(d), store.photos(d)};
    const CorbelProject corbel = linkedCorbel(store);
    const bool imperial = store.imperial();
    const QString range = QString("%1 – %2").arg(QLocale().toString(firstDay, QLocale::ShortFormat),
                                                 QLocale().toString(lastDay, QLocale::ShortFormat));
    const QString title = tr("%1 · Weekly report %2").arg(store.name(), range);

    return writePdf(path, title, [&](Document &doc) {
        doc.next();
        doc.text(QRectF(0, doc.y, doc.width(), 54), tr("Weekly report"), font(19, true), Ink, doc.lead);
        doc.y += 56;
        doc.text(QRectF(0, doc.y, doc.width(), 30), QString("%1 · %2").arg(store.name(), range), font(10), Faint, doc.lead);
        doc.y += 40;

        int workers = 0, photos = 0, recorded = 0, links = 0;
        double hours = 0, delays = 0;
        QList<QStringList> rows;
        for (const auto &day : days) {
            const Entry &e = day.entry;
            const bool any = e.id || !day.photos.isEmpty();
            recorded += any;
            workers += e.workers();
            hours += e.crewHours();
            delays += e.delayHours();
            photos += day.photos.size();
            links += e.links.size();
            QStringList weather{weatherName(e.weather), temperatures(e, imperial)};
            weather.removeAll(QString());
            rows << QStringList{QLocale().toString(e.day, "ddd d MMM"), any ? weather.join(" · ") : tr("No entry"),
                                any ? QLocale().toString(e.workers()) : QString(), any ? number(e.crewHours()) : QString(),
                                any ? number(e.delayHours()) : QString(), any ? QLocale().toString(day.photos.size()) : QString()};
        }
        rows << QStringList{tr("Week"), tr("%n days recorded", recorded), QLocale().toString(workers), number(hours),
                            number(delays), QLocale().toString(photos)};
        doc.heading(tr("Summary"));
        doc.table({{tr("Day"), .18}, {tr("Weather"), .30}, {tr("Workers"), .12, true}, {tr("Worker-hours"), .15, true},
                   {tr("Delay hours"), .14, true}, {tr("Photos"), .11, true}},
                  rows, true);

        // Every delay of the week in one place, since they are what a weekly
        // report is mostly read for.
        QList<QStringList> delayRows;
        for (const auto &day : days)
            for (const auto &row : day.entry.delays)
                delayRows << QStringList{QLocale().toString(day.entry.day, "ddd d MMM"), row.cause, number(row.hours),
                                         row.description};
        if (!delayRows.isEmpty()) {
            delayRows << QStringList{tr("Total"), {}, number(delays), {}};
            doc.heading(tr("Delays this week"));
            doc.table({{tr("Day"), .16}, {tr("Cause"), .2}, {tr("Hours lost"), .13, true}, {tr("What happened"), .51}},
                      delayRows, true);
        }

        // Trades on site across the week, by worker-hours.
        QMap<QString, QPair<int, double>> trades;
        for (const auto &day : days)
            for (const auto &row : day.entry.crew) {
                auto &t = trades[row.trade.isEmpty() ? tr("Unspecified") : row.trade];
                t.first += row.workers;
                t.second += row.workers * row.hours;
            }
        if (!trades.isEmpty()) {
            QList<QStringList> tradeRows;
            for (auto it = trades.begin(); it != trades.end(); ++it)
                tradeRows << QStringList{it.key(), QLocale().toString(it.value().first), number(it.value().second)};
            doc.heading(tr("Trades on site"));
            doc.table({{tr("Trade"), .5}, {tr("Worker-days"), .25, true}, {tr("Worker-hours"), .25, true}}, tradeRows);
        }
        if (links) {
            doc.ensure(40);
            doc.y += 10;
            doc.text(QRectF(0, doc.y, doc.width(), 30), tr("%n punch item links this week", links), font(10), Faint, doc.lead);
            doc.y += 34;
        }

        for (const auto &day : days)
            if (day.entry.id || !day.photos.isEmpty())
                writeDay(doc, store, day, corbel, imperial);
    }, error);
}
