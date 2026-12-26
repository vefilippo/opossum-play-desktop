TEMPLATE = app
TARGET = filestrial
QT += core gui quick quickcontrols2 qml
CONFIG += console c++17
INCLUDEPATH += $$PWD/../../app/backend
SOURCES += main.cpp $$PWD/../../app/backend/filestrial.cpp
HEADERS += $$PWD/../../app/backend/filestrial.h
RESOURCES += filestrial.qrc
win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -lSDL2 -luser32
}
macx {
    CONFIG -= app_bundle
    INCLUDEPATH += $$PWD/../../libs/mac/include
    LIBS += -L$$PWD/../../libs/mac/lib -lSDL2 -framework AppKit
    QMAKE_RPATHDIR += $$PWD/../../libs/mac/lib
}
