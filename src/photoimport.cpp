#include "photoimport.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QVariant>

namespace {
constexpr int PhotoLongSide = 2000;

QString tr(const char *text) { return QCoreApplication::translate("Import", text); }

// A TIFF structure inside the EXIF segment, in whichever byte order it says.
struct Tiff {
    QByteArray data;
    bool little = false;

    bool has(qsizetype offset, qsizetype size) const { return offset >= 0 && offset + size <= data.size(); }
    quint16 u16(qsizetype at) const {
        const auto *p = reinterpret_cast<const uchar *>(data.constData() + at);
        return little ? quint16(p[0] | p[1] << 8) : quint16(p[0] << 8 | p[1]);
    }
    quint32 u32(qsizetype at) const {
        const auto *p = reinterpret_cast<const uchar *>(data.constData() + at);
        return little ? quint32(p[0] | p[1] << 8 | p[2] << 16 | quint32(p[3]) << 24)
                      : quint32(quint32(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]);
    }

    // The value of a tag in the directory at offset: a number for a LONG, a
    // string for ASCII. Empty when the tag isn't there.
    QVariant tag(quint32 directory, quint16 wanted) const {
        if (!has(directory, 2))
            return {};
        const int count = u16(directory);
        for (int i = 0; i < count; ++i) {
            const qsizetype at = directory + 2 + i * 12;
            if (!has(at, 12))
                return {};
            if (u16(at) != wanted)
                continue;
            const quint16 type = u16(at + 2);
            const quint32 length = u32(at + 4);
            if (type == 4)
                return u32(at + 8);
            if (type == 2) {
                const qsizetype start = length <= 4 ? at + 8 : qsizetype(u32(at + 8));
                if (!has(start, length))
                    return {};
                return QString::fromLatin1(data.mid(start, length)).remove(QChar('\0')).trimmed();
            }
            return {};
        }
        return {};
    }
};
}

QDateTime exifTakenTime(const QByteArray &jpeg) {
    // Walk the JPEG's segments up to the image data, looking for APP1 "Exif".
    if (jpeg.size() < 4 || uchar(jpeg[0]) != 0xFF || uchar(jpeg[1]) != 0xD8)
        return {};
    qsizetype at = 2;
    while (at + 4 <= jpeg.size() && uchar(jpeg[at]) == 0xFF) {
        const uchar marker = uchar(jpeg[at + 1]);
        if (marker == 0xDA || marker == 0xD9)
            break;
        const int length = uchar(jpeg[at + 2]) << 8 | uchar(jpeg[at + 3]);
        if (length < 2)
            break;
        if (marker == 0xE1 && jpeg.mid(at + 4, 6) == QByteArray("Exif\0\0", 6)) {
            Tiff tiff{jpeg.mid(at + 10, length - 8)};
            if (!tiff.has(0, 8))
                return {};
            tiff.little = tiff.data.startsWith("II");
            const quint32 first = tiff.u32(4);
            QString stamp;
            const QVariant exif = tiff.tag(first, 0x8769);
            if (exif.isValid())
                stamp = tiff.tag(exif.toUInt(), 0x9003).toString();
            if (stamp.isEmpty())
                stamp = tiff.tag(first, 0x0132).toString();
            QDateTime taken = QDateTime::fromString(stamp.left(19), "yyyy:MM:dd HH:mm:ss");
            return taken.isValid() ? taken : QDateTime();
        }
        at += 2 + length;
    }
    return {};
}

ImportedPhoto loadPhoto(const QString &path, QString *error) {
    const QString name = QFileInfo(path).fileName();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("%1 could not be read: %2").arg(name, file.errorString());
        return {};
    }
    const QByteArray original = file.readAll();
    QBuffer source;
    source.setData(original);
    source.open(QIODevice::ReadOnly);
    QImageReader reader(&source);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && qMax(size.width(), size.height()) > PhotoLongSide)
        reader.setScaledSize(size.scaled(PhotoLongSide, PhotoLongSide, Qt::KeepAspectRatio));
    const QImage image = reader.read();
    if (image.isNull()) {
        *error = tr("%1 could not be read: %2").arg(name, reader.errorString());
        return {};
    }

    ImportedPhoto photo;
    photo.taken = exifTakenTime(original);
    QBuffer buffer(&photo.jpeg);
    buffer.open(QIODevice::WriteOnly);
    image.convertToFormat(QImage::Format_RGB32).save(&buffer, "JPEG", 85);
    return photo;
}
