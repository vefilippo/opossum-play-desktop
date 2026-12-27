TEMPLATE = app
TARGET = tst_prefs
QT += testlib gui qml network
CONFIG += console c++17 testcase
CONFIG -= app_bundle

# SDL.h must not take over main()
DEFINES += SDL_MAIN_HANDLED

APP = $$PWD/../../app
INCLUDEPATH += $$PWD/../shared $$APP $$APP/backend \
    $$PWD/../../moonlight-common-c/moonlight-common-c/src

win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -lSDL2
}

SOURCES += tst_prefs.cpp \
    $$APP/settings/streamingpreferences.cpp \
    $$APP/settings/streamchoices.cpp \
    $$APP/settings/artemissettings.cpp \
    $$APP/backend/clipboardmanager.cpp \
    $$APP/cli/commandlineparser.cpp \
    $$APP/wm.cpp
HEADERS += $$PWD/../shared/isolatedsettings.h \
    $$APP/settings/streamingpreferences.h \
    $$APP/settings/streamchoices.h \
    $$APP/settings/artemissettings.h \
    $$APP/backend/clipboardmanager.h \
    $$APP/cli/commandlineparser.h
