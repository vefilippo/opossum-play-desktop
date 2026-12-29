TEMPLATE = app
TARGET = tst_kit
QT += testlib gui quick qml
CONFIG += console c++17 testcase
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../app/gui/kit $$PWD/../shared
SOURCES += tst_kit.cpp \
    $$PWD/../../app/gui/kit/appfonts.cpp
HEADERS += $$PWD/../../app/gui/kit/appfonts.h \
    $$PWD/../shared/longerlanguage.h \
    $$PWD/../shared/nothingcut.h \
    $$PWD/../shared/quietwindow.h
RESOURCES += $$PWD/../../app/gui/kit/kit.qrc
