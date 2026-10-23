#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>

struct ImportedPhoto {
    QByteArray jpeg;
    // When the camera says it was taken, or invalid when it doesn't say.
    QDateTime taken;
};

// When a JPEG says it was taken, from its EXIF DateTimeOriginal (or the
// camera's DateTime when that is missing). The camera's clock has no zone, so
// it is read as local time, which is what the site's day is in.
QDateTime exifTakenTime(const QByteArray &jpeg);

// Photos are re-encoded as JPEG no larger than this on their long side, so a
// diary holding a few thousand of them stays a manageable file. The file
// itself is only read.
ImportedPhoto loadPhoto(const QString &path, QString *error);
