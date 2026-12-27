TEMPLATE = app
TARGET = tst_kit
QT += testlib gui quick quickcontrols2 qml
CONFIG += console c++17 testcase
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../app/trial
SOURCES += tst_kit.cpp \
    $$PWD/../../app/trial/trialfonts.cpp
HEADERS += $$PWD/../../app/trial/trialfonts.h
RESOURCES += $$PWD/../../app/trial/kit.qrc
