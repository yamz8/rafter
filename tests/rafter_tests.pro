QT += core gui qml quick quickcontrols2 testlib dbus sql svg
CONFIG += c++20 testcase
TARGET = rafter_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/filepicker.h ../src/rowmodel.h ../src/theme.h ../src/translator.h ../src/weather.h
SOURCES += rafter_tests.cpp ../src/backend.cpp ../src/corbel.cpp ../src/photoimport.cpp ../src/report.cpp \
    ../src/rowmodel.cpp ../src/store.cpp ../src/theme.cpp ../src/translator.cpp ../src/weather.cpp
RESOURCES += ../src/resources.qrc
