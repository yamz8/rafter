#pragma once

#include <QColor>
#include <QImage>
#include <QQuickImageProvider>
#include <QString>

// The file and command-line name of a sky ("clear", "partly-cloudy"), and -1
// for a name that is none of them.
QString weatherKey(int weather);
int weatherFromKey(const QString &key);
QString weatherName(int weather);
QString temperatureUnit(bool imperial);

// The weather drawn in one color, crisp at any size, for the window and the
// report alike.
QImage weatherIcon(int weather, int size, const QColor &color);

// Serves image://weather/<weather>/<color>, e.g. image://weather/3/9a9aa3.
class WeatherIconProvider : public QQuickImageProvider {
public:
    WeatherIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
