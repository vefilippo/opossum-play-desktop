TEMPLATE = app
TARGET = tst_menu
QT += testlib core gui quick quickcontrols2 qml
CONFIG += console c++17 testcase
CONFIG -= app_bundle

# The test has its own main(), so SDL must not rename it
DEFINES += SDL_MAIN_HANDLED

INCLUDEPATH += $$PWD/../../app $$PWD/../../app/trial
SOURCES += tst_menu.cpp \
    $$PWD/../../app/trial/trialfonts.cpp \
    $$PWD/../../app/trial/trialmenuwindow.cpp
HEADERS += $$PWD/../../app/trial/trialfonts.h \
    $$PWD/../../app/trial/trialmenuwindow.h
RESOURCES += $$PWD/../../app/trial/kit.qrc \
    $$PWD/../../app/trial/menu.qrc

win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -lSDL2 -luser32
    # Work around a conflict with math.h inclusion between SDL and Qt 6
    DEFINES += _USE_MATH_DEFINES
}
macx {
    INCLUDEPATH += $$PWD/../../libs/mac/include
    LIBS += -L$$PWD/../../libs/mac/lib -lSDL2 -framework AppKit
    QMAKE_RPATHDIR += $$PWD/../../libs/mac/lib
    HEADERS += $$PWD/../../app/trial/macfloat.h
    OBJECTIVE_SOURCES += $$PWD/../../app/trial/macfloat.mm
}
