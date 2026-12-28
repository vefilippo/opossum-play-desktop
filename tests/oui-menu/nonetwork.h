#pragma once

#include <QByteArray>
#include <QList>
#include <QStringList>

// What the test programs answer instead of a PC: the requests of NvHTTP and LiSendExecServerCmd are
// replaced, so nothing leaves this computer.
struct FakeNetwork
{
    // The answer of the PC to the clipboard requests. A status of 0: no answer.
    static int clipboardStatus;
    static QString clipboardText;

    // What the app sent
    static QStringList postedTexts;
    static QList<int> sentCommands;
    static int commandResult; // of LiSendExecServerCmd, 0 when the command went out
    static int requests; // of every kind, clipboard ones included

    static void reset();
};
