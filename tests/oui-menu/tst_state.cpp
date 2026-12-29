// What the stream menu shows and what it asks of the PC: the state, the PC's commands and the two
// clipboard actions, against a false PC (nonetwork.h). The clipboard is the one of the offscreen
// platform, which lives in this process only.
#include <QtTest>

#include <QClipboard>
#include <QGuiApplication>

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "isolatedsettings.h"
#include "nonetwork.h"
#include "backend/clipboardmanager.h"
#include "backend/nvcomputer.h"
#include "backend/nvhttp.h"
#include "backend/servercommandmanager.h"
#include "backend/serverpermissions.h"
#include "streaming/menu/streammenustate.h"

static QStringList s_Warnings;
static QtMessageHandler s_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type != QtDebugMsg && type != QtInfoMsg) {
        s_Warnings += message;
    }
    s_TestLibHandler(type, context, message);
}

class TestState : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        s_TestLibHandler = qInstallMessageHandler(collectWarnings);
    }

    void init()
    {
        FakeNetwork::reset();
        QGuiApplication::clipboard()->setText("mine");
    }

    void cleanup()
    {
        const QStringList warnings = s_Warnings;
        s_Warnings.clear();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void changedOnlyWhenDifferent()
    {
        StreamMenuState state;
        QSignalSpy changed(&state, &StreamMenuState::changed);
        for (int i = 0; i < 2; i++) {
            state.setNames("Desktop", "Studio");
        }
        QCOMPARE(changed.count(), 1);
        QCOMPARE(state.gameName(), "Desktop");
        QCOMPARE(state.pcName(), "Studio");

        for (int i = 0; i < 2; i++) {
            state.setTiles(StreamMenuState::MicMuted, true, true, true);
        }
        QCOMPARE(changed.count(), 2);
        QCOMPARE(state.microphone(), StreamMenuState::MicMuted);
        QVERIFY(state.mouseForDesktop() && state.fullScreen() && state.stats());

        for (int i = 0; i < 2; i++) {
            state.setClipboard(StreamMenuState::ClipAllowed, StreamMenuState::ClipNotAllowed);
        }
        QCOMPARE(changed.count(), 3);
        QCOMPARE(state.copyFromPc(), StreamMenuState::ClipAllowed);
        QCOMPARE(state.sendToPc(), StreamMenuState::ClipNotAllowed);

        for (int i = 0; i < 2; i++) {
            state.setCommands({"Night mode"});
        }
        QCOMPARE(changed.count(), 4);
        QCOMPARE(state.commands(), QStringList{"Night mode"});

        // One value of a setter is enough
        state.setTiles(StreamMenuState::MicMuted, true, true, false);
        state.setNames("Desktop", "Office");
        state.setClipboard(StreamMenuState::ClipAllowed, StreamMenuState::ClipAllowed);
        QCOMPARE(changed.count(), 7);
    }

    void commandsNeedPermission()
    {
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ServerCommandManager manager;
        QCOMPARE(manager.commandNames(), QStringList());
        manager.setConnection(&computer, &http);
        computer.serverCommands = QStringList{"Night mode"};
        computer.serverPermissions = ServerPermissions::CLIPBOARD_READ;
        QCOMPARE(manager.commandNames(), QStringList());
        QCOMPARE(manager.sendCommand(0, "Night mode"), ServerCommandManager::Gone);
        QCOMPARE(FakeNetwork::sentCommands, QList<int>());

        computer.serverPermissions = ServerPermissions::SERVER_COMMAND;
        QCOMPARE(manager.commandNames(), QStringList{"Night mode"});

        manager.disconnect();
        QCOMPARE(manager.commandNames(), QStringList());
        QCOMPARE(manager.sendCommand(0, "Night mode"), ServerCommandManager::Gone);
        QCOMPARE(FakeNetwork::sentCommands, QList<int>());
    }

    void noMadeUpCommands()
    {
        NvComputer computer;
        computer.serverPermissions = ServerPermissions::SERVER_COMMAND;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ServerCommandManager manager;
        manager.setConnection(&computer, &http);
        QCOMPARE(manager.commandNames(), QStringList());
        QCOMPARE(FakeNetwork::requests, 0);
    }

    void sendsByCurrentPosition()
    {
        NvComputer computer;
        computer.serverPermissions = ServerPermissions::SERVER_COMMAND;
        computer.serverCommands = QStringList{"Night mode"};
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ServerCommandManager manager;
        manager.setConnection(&computer, &http);

        computer.serverCommands = QStringList{"A", "Night mode"};
        QCOMPARE(manager.sendCommand(0, "Night mode"), ServerCommandManager::Gone);
        QCOMPARE(manager.sendCommand(2, "Night mode"), ServerCommandManager::Gone);
        QCOMPARE(manager.sendCommand(-1, "Night mode"), ServerCommandManager::Gone);
        QCOMPARE(FakeNetwork::sentCommands, QList<int>());
        QCOMPARE(manager.sendCommand(1, "Night mode"), ServerCommandManager::Sent);
        QCOMPARE(FakeNetwork::sentCommands, QList<int>{1});

        // There, but the request didn't go out: the PC is out of reach, not without the command
        FakeNetwork::commandResult = -1;
        QCOMPARE(manager.sendCommand(1, "Night mode"), ServerCommandManager::Failed);
    }

    void clipboardResults_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<QString>("pcText");
        QTest::addColumn<ClipboardManager::Result>("copied");
        QTest::addColumn<ClipboardManager::Result>("sent");

        QTest::newRow("text") << 200 << "theirs" << ClipboardManager::Done << ClipboardManager::Done;
        QTest::newRow("empty") << 200 << "" << ClipboardManager::Empty << ClipboardManager::Done;
        QTest::newRow("not allowed") << 401 << "" << ClipboardManager::NotAllowed << ClipboardManager::NotAllowed;
        QTest::newRow("not streaming") << 403 << "" << ClipboardManager::NotStreaming << ClipboardManager::NotStreaming;
        QTest::newRow("no answer") << 0 << "" << ClipboardManager::Failed << ClipboardManager::Failed;
        QTest::newRow("other error") << 500 << "" << ClipboardManager::Failed << ClipboardManager::Failed;
    }

    void clipboardResults()
    {
        QFETCH(int, status);
        QFETCH(QString, pcText);
        QFETCH(ClipboardManager::Result, copied);
        QFETCH(ClipboardManager::Result, sent);
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        manager.setConnection(&computer, &http);
        FakeNetwork::clipboardStatus = status;
        FakeNetwork::clipboardText = pcText;

        QCOMPARE(manager.sendClipboardNow(), sent);
        QCOMPARE(FakeNetwork::postedTexts, QStringList{"mine"});
        QCOMPARE(manager.getClipboardNow(), copied);
        QCOMPARE(QGuiApplication::clipboard()->text(), copied == ClipboardManager::Done ? pcText : QString("mine"));
    }

    // The menu shows its own translated message for each result: the manager adds none of its own
    void menuClipboardSaysNothingItself_data() { clipboardResults_data(); }

    void menuClipboardSaysNothingItself()
    {
        QFETCH(int, status);
        QFETCH(QString, pcText);
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        manager.setConnection(&computer, &http);
        manager.setShowToast(true);
        QSignalSpy copied(&manager, &ClipboardManager::copiedFromPc);
        QSignalSpy sent(&manager, &ClipboardManager::sentToPc);
        QSignalSpy failures(&manager, &ClipboardManager::clipboardSyncFailed);
        FakeNetwork::clipboardStatus = status;
        FakeNetwork::clipboardText = pcText;

        manager.sendClipboardNow();
        manager.getClipboardNow();
        QCOMPARE(copied.count(), 0);
        QCOMPARE(sent.count(), 0);
        QCOMPARE(failures.count(), 0);
    }

    // "Tell me when something is copied" is about the automatic sync
    void automaticCopiesAreTold()
    {
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        manager.setConnection(&computer, &http);
        QSignalSpy copied(&manager, &ClipboardManager::copiedFromPc);
        QSignalSpy sent(&manager, &ClipboardManager::sentToPc);
        FakeNetwork::clipboardStatus = 200;
        FakeNetwork::clipboardText = "two\r\nlines";
        manager.setShowToast(true);
        QVERIFY(manager.sendClipboard(true));
        QCOMPARE(sent.count(), 1);
        QVERIFY(manager.getClipboard());
        QCOMPARE(copied.count(), 1);
        // Each time the stream loses the focus: only news is told
        QVERIFY(manager.getClipboard());
        QCOMPARE(copied.count(), 1);

        manager.setShowToast(false);
        FakeNetwork::clipboardText = "other";
        QVERIFY(manager.getClipboard());
        QVERIFY(manager.sendClipboard(true));
        QCOMPARE(copied.count(), 1);
        QCOMPARE(sent.count(), 1);

        // After the stream nothing goes out, nor comes in
        manager.setShowToast(true);
        manager.disconnect();
        const int requests = FakeNetwork::requests;
        QVERIFY(!manager.sendClipboard(true));
        QVERIFY(!manager.getClipboard());
        QCOMPARE(FakeNetwork::requests, requests);
    }

    void clipboardWithoutStreamOrText()
    {
        ClipboardManager manager;
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::NotStreaming);
        QCOMPARE(manager.getClipboardNow(), ClipboardManager::NotStreaming);

        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        manager.setConnection(&computer, &http);
        QGuiApplication::clipboard()->clear();
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::Empty);
        QCOMPARE(FakeNetwork::requests, 0);
    }

    // Too large to send is not the PC out of reach: the menu says so, and nothing goes out
    void clipboardTooLargeToSend()
    {
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        manager.setConnection(&computer, &http);
        manager.setMaxClipboardSize(3);
        FakeNetwork::clipboardStatus = 200;
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::TooLarge);
        QCOMPARE(FakeNetwork::requests, 0);

        manager.setMaxClipboardSize(4);
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::Done);
        QCOMPARE(FakeNetwork::postedTexts, QStringList{"mine"});
    }

    void sameTextSentTwice()
    {
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        manager.setConnection(&computer, &http);
        FakeNetwork::clipboardStatus = 200;
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::Done);
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::Done);
        QCOMPARE(FakeNetwork::postedTexts, (QStringList{"mine", "mine"}));
    }

    // The automatic sync does not send back what came from the PC, but asking for it does
    void onlyAskingSendsThePcsTextBack()
    {
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        manager.setConnection(&computer, &http);
        FakeNetwork::clipboardStatus = 200;
        FakeNetwork::clipboardText = "theirs";
        QVERIFY(manager.getClipboard());
        QVERIFY(!manager.sendClipboard());
        QCOMPARE(FakeNetwork::postedTexts, QStringList());
        QCOMPARE(manager.sendClipboardNow(), ClipboardManager::Done);
        QCOMPARE(FakeNetwork::postedTexts, QStringList{"theirs"});
    }

    void clipboardAllowedFromPermissions()
    {
        NvComputer computer;
        NvHTTP http(NvAddress(), 0, QSslCertificate());
        ClipboardManager manager;
        QVERIFY(!manager.canCopyFromPc() && !manager.canSendToPc());
        manager.setConnection(&computer, &http);
        QVERIFY(!manager.canCopyFromPc() && !manager.canSendToPc());

        computer.serverPermissions = ServerPermissions::CLIPBOARD_READ;
        QVERIFY(manager.canCopyFromPc());
        QVERIFY(!manager.canSendToPc());

        computer.serverPermissions = ServerPermissions::CLIPBOARD_SET;
        QVERIFY(!manager.canCopyFromPc());
        QVERIFY(manager.canSendToPc());
    }
};

int main(int argc, char* argv[])
{
    const IsolatedSettings isolated(argv[0], "tst_state");
    if (!isolated.isValid()) {
        return 1;
    }
    // Never the clipboard of this computer
    qputenv("QT_QPA_PLATFORM", "offscreen");
    SDL_SetMainReady();
    QGuiApplication app(argc, argv);
    if (QGuiApplication::platformName() != "offscreen") {
        qCritical("The tests would use the real clipboard");
        return 1;
    }
    TestState test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_state.moc"
