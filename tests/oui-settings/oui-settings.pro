# One test program per test file: "qmake TEST=tst_a" builds tst_a.cpp. run-tests.bat does this.
isEmpty(TEST): TEST = tst_settings

TEMPLATE = app
TARGET = $$TEST
QT += testlib gui quick qml
CONFIG += console c++17 testcase
CONFIG -= app_bundle
msvc: QMAKE_CXXFLAGS += /utf-8

# SDL.h must not take over main()
DEFINES += SDL_MAIN_HANDLED

APP = $$PWD/../../app
INCLUDEPATH += $$PWD/../shared $$APP $$APP/gui/kit \
    $$PWD/../../moonlight-common-c/moonlight-common-c/src

win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -lSDL2
}

SOURCES += $${TEST}.cpp \
    settingstest.cpp \
    $$APP/gui/kit/appfonts.cpp \
    $$APP/gui/selectedpc.cpp \
    $$APP/settings/streamingpreferences.cpp \
    $$APP/settings/streamchoices.cpp \
    $$APP/wm.cpp
HEADERS += settingstest.h \
    $$PWD/../shared/isolatedsettings.h \
    $$PWD/../shared/nothingcut.h \
    $$PWD/../shared/longerlanguage.h \
    $$PWD/../shared/quietwindow.h \
    $$APP/gui/kit/appfonts.h \
    $$APP/gui/selectedpc.h \
    $$APP/settings/streamingpreferences.h \
    $$APP/settings/streamchoices.h
RESOURCES += $$APP/gui/kit/kit.qrc \
    $$APP/gui/settings/settings.qrc

# The app's own window
equals(TEST, tst_app) {
    INCLUDEPATH += $$PWD $$PWD/../oui-home
    HEADERS += $$PWD/../oui-home/apptest.h \
        $$PWD/../oui-home/homefakes.h \
        $$PWD/../oui-home/hometest.h
    RESOURCES += $$APP/gui/home/home.qrc $$APP/qml.qrc $$APP/resources.qrc
}

# For the tests that change the language
languages.files = $$APP/languages/qml_it.qm
languages.base = $$APP/languages
languages.prefix = /languages
RESOURCES += languages
