QT       += core gui serialport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

# Suppress deprecated warnings for Qt 5.12 compat
DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    mainwindow.h

# Windows: no console window
win32 {
    CONFIG += windows
}

# macOS bundle
macx {
    QMAKE_INFO_PLIST = Info.plist
}

# Default install
target.path = /usr/local/bin
INSTALLS += target
