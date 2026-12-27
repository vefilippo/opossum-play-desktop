# One test program per test file: "qmake TEST=tst_consoles" builds tst_consoles.cpp. run-tests.bat does
# this. tst_models tests the app's own models, and tst_pairinglog its pairing with the app's own requests;
# every other test gets the false models of homefakes.h and the window of tests/oui-settings (hometest.h).
# tst_home also gets the app's own window (apptest.h). Any other new test file needs no change here.
isEmpty(TEST): TEST = tst_models

TEMPLATE = app
TARGET = $$TEST
QT += testlib gui quick qml network
CONFIG += console c++17 testcase
CONFIG -= app_bundle
msvc: QMAKE_CXXFLAGS += /utf-8

# SDL.h must not take over main()
DEFINES += SDL_MAIN_HANDLED

APP = $$PWD/../../app
INCLUDEPATH += $$PWD $$PWD/../shared $$PWD/../oui-settings $$APP $$APP/gui/kit \
    $$PWD/../../moonlight-common-c/moonlight-common-c/src

win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -lSDL2
}

SOURCES += $${TEST}.cpp \
    $$APP/gui/selectedpc.cpp \
    $$APP/settings/streamingpreferences.cpp \
    $$APP/settings/streamchoices.cpp \
    $$APP/wm.cpp
HEADERS += homefakes.h \
    $$PWD/../shared/isolatedsettings.h \
    $$APP/gui/selectedpc.h \
    $$APP/settings/streamingpreferences.h \
    $$APP/settings/streamchoices.h

equals(TEST, tst_pairinglog) {
    DEFINES += REAL_HTTP
    SOURCES += $$APP/backend/nvhttp.cpp $$APP/backend/nvpairingmanager.cpp
}

equals(TEST, tst_models) | equals(TEST, tst_pairinglog) {
    # The app's models and what is under them, without a network: see nonetwork.h
    win32: LIBS += -llibssl -llibcrypto -lws2_32
    QMDNS = $$PWD/../../qmdnsengine/qmdnsengine/src
    # "streaming/session.h" is the false one in fakes/
    INCLUDEPATH = $$PWD/fakes $$INCLUDEPATH $$APP/backend $$QMDNS/include $$PWD/../../qmdnsengine

    SOURCES += nonetwork.cpp \
        quietnvcomputer.cpp \
        $$APP/gui/computermodel.cpp \
        $$APP/gui/appmodel.cpp \
        $$APP/backend/boxartmanager.cpp \
        $$APP/backend/computermanager.cpp \
        $$APP/backend/credentialfile.cpp \
        $$APP/backend/identitymanager.cpp \
        $$APP/backend/nvaddress.cpp \
        $$APP/backend/nvapp.cpp \
        $$APP/backend/serverpermissions.cpp \
        $$APP/path.cpp \
        $$files($$QMDNS/src/*.cpp)
    HEADERS += nonetwork.h \
        detailstext.h \
        fakes/streaming/session.h \
        $$APP/gui/computermodel.h \
        $$APP/gui/appmodel.h \
        $$APP/backend/boxartmanager.h \
        $$APP/backend/computermanager.h \
        $$APP/backend/nvhttp.h \
        $$APP/backend/serverpermissions.h \
        $$APP/settings/compatfetcher.h \
        $$files($$QMDNS/src/*.h) \
        $$files($$QMDNS/include/qmdnsengine/*.h)
} else {
    SOURCES += $$PWD/../oui-settings/settingstest.cpp \
        $$APP/gui/kit/appfonts.cpp
    HEADERS += hometest.h \
        $$PWD/../oui-settings/settingstest.h \
        $$PWD/../shared/nothingcut.h \
        $$PWD/../shared/longerlanguage.h \
        $$PWD/../shared/quietwindow.h \
        $$APP/gui/kit/appfonts.h
    equals(TEST, tst_texts) {
        SOURCES += $$APP/backend/serverpermissions.cpp
        HEADERS += detailstext.h $$APP/backend/serverpermissions.h
    }
    # Makes the program run without a screen
    equals(TEST, tst_home): HEADERS += apptest.h
    RESOURCES += $$APP/gui/kit/kit.qrc \
        $$APP/gui/settings/settings.qrc \
        $$APP/gui/home/home.qrc \
        $$APP/qml.qrc \
        $$APP/resources.qrc

    # For the tests that change the language
    languages.files = $$APP/languages/qml_it.qm
    languages.base = $$APP/languages
    languages.prefix = /languages
    RESOURCES += languages
}
