QT += core gui qml quick quickcontrols2 dbus sql svg

CONFIG += c++20 release
TARGET = rafter
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/corbel.h \
    src/filepicker.h \
    src/photoimport.h \
    src/portalfilepicker.h \
    src/report.h \
    src/rowmodel.h \
    src/store.h \
    src/theme.h \
    src/translator.h \
    src/weather.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/corbel.cpp \
    src/photoimport.cpp \
    src/portalfilepicker.cpp \
    src/report.cpp \
    src/rowmodel.cpp \
    src/store.cpp \
    src/theme.cpp \
    src/translator.cpp \
    src/weather.cpp

RESOURCES += src/resources.qrc
