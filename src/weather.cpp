#include "weather.h"

#include "store.h"

#include <QCoreApplication>
#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

namespace {
const char *Keys[WeatherCount] = {"clear", "partly-cloudy", "overcast", "rain", "storm", "snow", "fog", "wind"};
}

QString weatherKey(int weather) { return weather >= 0 && weather < WeatherCount ? Keys[weather] : QString(); }

int weatherFromKey(const QString &key) {
    for (int i = 0; i < WeatherCount; ++i)
        if (key.compare(Keys[i], Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

QString weatherName(int weather) {
    switch (Weather(weather)) {
    case Weather::Clear: return QCoreApplication::translate("Weather", "Clear");
    case Weather::PartlyCloudy: return QCoreApplication::translate("Weather", "Partly cloudy");
    case Weather::Overcast: return QCoreApplication::translate("Weather", "Overcast");
    case Weather::Rain: return QCoreApplication::translate("Weather", "Rain");
    case Weather::Storm: return QCoreApplication::translate("Weather", "Storm");
    case Weather::Snow: return QCoreApplication::translate("Weather", "Snow");
    case Weather::Fog: return QCoreApplication::translate("Weather", "Fog");
    case Weather::Wind: return QCoreApplication::translate("Weather", "Wind");
    default: return {};
    }
}

QString temperatureUnit(bool imperial) { return imperial ? "°F" : "°C"; }

QImage weatherIcon(int weather, int size, const QColor &color) {
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QFile file(QString(":/icons/%1.svg").arg(weatherKey(weather)));
    if (!file.open(QIODevice::ReadOnly))
        return image;
    // The icons are drawn in a placeholder color that is swapped for the one
    // asked for.
    QSvgRenderer renderer(file.readAll().replace("#C0FFEE", color.name().toLatin1()));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    return image;
}

QImage WeatherIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const int weather = id.section('/', 0, 0).toInt();
    const QColor color("#" + id.section('/', 1, 1));
    const int side = requestedSize.isValid() && requestedSize.width() > 0 ? requestedSize.width() : 48;
    const QImage image = weatherIcon(weather, side, color.isValid() ? color : QColor(Qt::white));
    if (size)
        *size = image.size();
    return image;
}
