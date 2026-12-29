# One test program per test file: "qmake TEST=tst_state" builds tst_state.cpp. run-tests.bat does this.
# A test file that needs more than the common part has its own block below.
isEmpty(TEST): TEST = tst_state

TEMPLATE = app
TARGET = $$TEST
# qml: the backend classes are declared as QML elements
QT += testlib gui qml network
CONFIG += console c++17 testcase
CONFIG -= app_bundle
msvc: QMAKE_CXXFLAGS += /utf-8

# SDL.h must not take over main()
DEFINES += SDL_MAIN_HANDLED

APP = $$PWD/../../app
INCLUDEPATH += $$PWD $$PWD/../shared $$APP $$APP/backend \
    $$PWD/../../moonlight-common-c/moonlight-common-c/src

win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -lSDL2
}

SOURCES += $${TEST}.cpp
HEADERS += $$PWD/../shared/isolatedsettings.h

equals(TEST, tst_state) {
    # The menu's state and what feeds it, without a PC: see nonetwork.h
    SOURCES += nonetwork.cpp \
        $$APP/streaming/menu/streammenustate.cpp \
        $$APP/backend/servercommandmanager.cpp \
        $$APP/backend/clipboardmanager.cpp \
        $$APP/backend/nvaddress.cpp \
        $$APP/settings/artemissettings.cpp
    HEADERS += nonetwork.h \
        $$APP/streaming/menu/streammenustate.h \
        $$APP/backend/servercommandmanager.h \
        $$APP/backend/clipboardmanager.h \
        $$APP/backend/nvhttp.h \
        $$APP/settings/artemissettings.h
}

equals(TEST, tst_window) {
    # The menu's window, with StandInMenu.qml in it
    QT += quick
    # Else SDL and Qt 6 both define M_PI and the like
    win32: DEFINES += _USE_MATH_DEFINES
    SOURCES += $$APP/streaming/menu/streammenuwindow.cpp
    HEADERS += $$APP/streaming/menu/streammenuwindow.h \
        $$PWD/../shared/quietwindow.h
    macx {
        OBJECTIVE_SOURCES += $$APP/streaming/menu/macfloat.mm
        HEADERS += $$APP/streaming/menu/macfloat.h
        LIBS += -framework AppKit
    }
}

equals(TEST, tst_screen) {
    # The menu's QML with a real StreamMenuState, in English and Italian
    QT += quick
    INCLUDEPATH += $$APP/gui/kit
    SOURCES += $$APP/streaming/menu/streammenustate.cpp \
        $$APP/gui/kit/appfonts.cpp
    HEADERS += menutest.h \
        $$APP/streaming/menu/streammenustate.h \
        $$APP/gui/kit/appfonts.h \
        $$PWD/../shared/longerlanguage.h \
        $$PWD/../shared/nothingcut.h \
        $$PWD/../shared/quietwindow.h
    RESOURCES += $$APP/gui/kit/kit.qrc $$APP/gui/streammenu/streammenu.qrc
    languages.files = $$APP/languages/qml_it.qm
    languages.base = $$APP/languages
    languages.prefix = /languages
    RESOURCES += languages
}

equals(TEST, tst_input) {
    # What the session holds back while the menu is open, without SDL's state
    SOURCES += $$APP/streaming/menu/menuinput.cpp
    HEADERS += $$APP/streaming/menu/menuinput.h
}

equals(TEST, tst_clipboardhttp) {
    # The app's own NvHTTP clipboard requests, to a false PC in the test program
    win32: LIBS += -llibssl -llibcrypto -lws2_32
    SOURCES += $$APP/backend/nvhttp.cpp \
        $$APP/backend/identitymanager.cpp \
        $$APP/backend/credentialfile.cpp \
        $$APP/backend/nvaddress.cpp \
        $$APP/backend/nvapp.cpp \
        $$APP/path.cpp \
        $$APP/settings/streamingpreferences.cpp \
        $$APP/settings/streamchoices.cpp \
        $$APP/wm.cpp
    HEADERS += $$APP/backend/nvhttp.h \
        $$APP/backend/identitymanager.h \
        $$APP/settings/streamingpreferences.h \
        $$APP/settings/streamchoices.h
}

equals(TEST, tst_overlay) {
    # The font and the colours of the texts over the picture
    win32: LIBS += -lSDL2_ttf
    SOURCES += $$APP/streaming/video/overlaymanager.cpp $$APP/path.cpp
    HEADERS += $$APP/streaming/video/overlaymanager.h
    languages.files = $$APP/languages/qml_it.qm
    languages.base = $$APP/languages
    languages.prefix = /languages
    data.files = $$APP/ModeSeven.ttf
    data.base = $$APP
    data.prefix = /data
    RESOURCES += languages data $$APP/gui/kit/kit.qrc
}
