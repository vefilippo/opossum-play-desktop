#include <QDesktopServices>
#include <QScopeGuard>
#include <QSignalSpy>

#include "apptest.h"

// Settings in the app: the real main.qml and home screen, with false PCs

// What main.cpp gives to the pages of the command line
class FakeLauncher : public QObject
{
    Q_OBJECT

public:
    Q_INVOKABLE bool isExecuted() const { return m_Executed; }
    Q_INVOKABLE void execute(QObject*) { m_Executed = true; }
    Q_INVOKABLE void quitRunningApp() { quits++; }

    int quits = 0;

signals:
    void searchingComputer();
    void searchingApp();
    void pairing(QString pcName, QString pin);
    void quittingApp();
    void sessionCreated(QString appName, FakeSession* session);
    void appQuitRequired(QString appName);
    void failed(QString text);
    void success();

private:
    bool m_Executed = false;
};

class TestApp : public AppTest
{
    Q_OBJECT

    // The app as the command line starts it: with this page first
    struct CommandLine
    {
        explicit CommandLine(const QString& page)
        {
            QQmlContext* context = sharedEngine()->rootContext();
            context->setContextProperty("launcher", &launcher);
            context->setContextProperty("initialView", "qrc:/gui/" + page + ".qml");
        }
        ~CommandLine() { sharedEngine()->rootContext()->setContextProperty("initialView", "qrc:/gui/home/HomePage.qml"); }

        FakeLauncher launcher;
    };

    // A dialog of main.qml by its id
    static bool isShown(const Stage& stage, const QString& id) { return evaluate(stage, id + ".visible").toBool(); }
    static QString title(const Stage& stage, const QString& id) { return evaluate(stage, id + ".title").toString(); }

    // A text that can be seen
    static QQuickItem* text(const Stage& stage, const QString& words)
    {
        return stage.find([&](QQuickItem* item) {
            return item->isVisible() && item->inherits("QQuickText") && item->property("text").toString() == words;
        });
    }

    // A control of the open dialog. The home screen has a "Help" too.
    static QQuickItem* inDialog(const Stage& stage, const QString& words)
    {
        return stage.control(words, stage.find([](QQuickItem* item) { return item->inherits("QQuickOverlay"); }));
    }

    static bool waits(const Stage& stage)
    {
        return stage.find([](QQuickItem* item) {
            return item->isVisible() && QString(item->metaObject()->className()).startsWith("KitBusy");
        });
    }

    static void verifyOnOk(Stage& stage)
    {
        stage.settle();
        QVERIFY(stage.control("OK"));
        QCOMPARE(stage.focused(), stage.control("OK"));
    }

    // Controls of Qt's own style, in what can be seen and in what is closed
    static QStringList oldControls(QObject* root)
    {
        QStringList found;
        QSet<QObject*> seen;
        QList<QObject*> left{root};
        while (!left.isEmpty()) {
            QObject* object = left.takeLast();
            if (seen.contains(object)) {
                continue;
            }
            seen += object;
            for (const char* type : {"QQuickBusyIndicator", "QQuickLabel", "QQuickButton", "QQuickDialogButtonBox", "QQuickToolTip"}) {
                if (object->inherits(type)) {
                    found += QString("%1 \"%2\"").arg(type, object->property("text").toString());
                }
            }
            left += object->children();
            if (QQuickItem* item = qobject_cast<QQuickItem*>(object)) {
                for (QQuickItem* child : item->childItems()) {
                    left += child;
                }
            }
        }
        return found;
    }

    static bool homeShown(const Stage& stage) { return isOpen(stage, "HomePage"); }
    static bool settingsOpen(const Stage& stage)
    {
        return evaluate(stage, "stackView.currentItem.objectName").toString() == "settingsPage";
    }

    static void openSettings(Stage& stage)
    {
        stage.click(stage.item("settings"));
        rest(stage);
        QVERIFY(settingsOpen(stage));
    }

    // The four ways to ask for Settings. A controller sends Menu for X, and Hangup for Y and Start.
    enum Way { Button, Shortcut, Menu, Hangup };

    static void ask(Stage& stage, int way)
    {
        switch (way) {
        case Button:
            // As a second click would do, which can come late
            if (QQuickItem* button = stage.item("settings")) {
                QMetaObject::invokeMethod(button, "clicked");
            }
            break;
        case Shortcut:
            // Only macOS has a standard key for it
            evaluate(stage, "settingsShortcut.sequence = 'Ctrl+,'");
            stage.key(Qt::Key_Comma, Qt::ControlModifier);
            break;
        default:
            press(stage, way == Menu ? int(Qt::Key_Menu) : int(Qt::Key_Hangup));
        }
    }

    static bool canLeave(const Stage& stage) { return evaluate(stage, "canLeave()").toBool(); }

    // On a page that mustn't be left: no way leads to Settings
    static void verifyShut(Stage& stage)
    {
        const int before = depth(stage);
        QVERIFY(!canLeave(stage));
        for (int way : {Button, Shortcut, Menu, Hangup}) {
            ask(stage, way);
            QVERIFY2(!settingsOpen(stage), QByteArray::number(way));
            QCOMPARE(depth(stage), before);
        }
    }

    // And after it
    static void verifyOpensAgain(Stage& stage)
    {
        rest(stage);
        QCOMPARE(depth(stage), 1);
        QVERIFY(homeShown(stage));
        openSettings(stage);
        QCOMPARE(depth(stage), 2);
    }

    static void push(Stage& stage, const QString& page, const QString& properties)
    {
        evaluate(stage, QString("stackView.push(Qt.createComponent('qrc:/gui/%1.qml').createObject(stackView, {%2}))")
                 .arg(page, properties));
    }

    static QVariantMap selectedPc(const Stage& stage)
    {
        QQuickItem* page = stage.item("settingsPage");
        const QVariant pc = page->property("selectedPc");
        return (pc.userType() == qMetaTypeId<QJSValue>() ? pc.value<QJSValue>().toVariant() : pc).toMap();
    }

private slots:
    void opensOnce_data()
    {
        QTest::addColumn<int>("way");
        QTest::newRow("button") << int(Button);
        QTest::newRow("shortcut") << int(Shortcut);
        QTest::newRow("menu") << int(Menu);
        QTest::newRow("hangup") << int(Hangup);
    }

    void opensOnce()
    {
        QFETCH(int, way);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QVERIFY(homeShown(stage));
        if (way == Menu) {
            // On a PC it opens that PC's own menu
            stage.focus(stage.item("addConsole"));
        }
        ask(stage, way);
        // Also while it slides in
        ask(stage, way);
        rest(stage);
        QVERIFY(settingsOpen(stage));
        QCOMPARE(depth(stage), 2);
        QCOMPARE(Stage::rect(stage.item("settingsPage")), QRectF(0, 0, stage.window->width(), stage.window->height()));
        QVERIFY(stage.item("settingsPage")->hasActiveFocus());
        ask(stage, way);
        rest(stage);
        QCOMPARE(depth(stage), 2);

        stage.click(stage.item("back"));
        rest(stage);
        QCOMPARE(depth(stage), 1);
        QVERIFY(homeShown(stage));
    }

    // A second press while it slides out must not leave the page below too
    void backOnlyOnce()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        openSettings(stage);
        QQuickItem* page = stage.item("settingsPage");
        QMetaObject::invokeMethod(page, "back");
        QMetaObject::invokeMethod(page, "back");
        rest(stage);
        QCOMPARE(depth(stage), 1);
        QVERIFY(!evaluate(stage, "quitConfirmationDialog.visible").toBool());
    }

    // Settings over a stream that starts would be closed in its place when it ends
    void notOverAStream_data()
    {
        QTest::addColumn<QString>("end");
        QTest::newRow("finished") << "finished";
        QTest::newRow("error") << "error";
        QTest::newRow("quits the game") << "quit";
        QTest::newRow("escape") << "escape";
    }

    void notOverAStream()
    {
        QFETCH(QString, end);
        FakeSession session;
        sharedEngine()->rootContext()->setContextProperty("testSession", &session);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        push(stage, "StreamSegue", "appName: 'Game', session: testSession");
        // Also while it slides in
        verifyShut(stage);
        rest(stage);
        verifyShut(stage);
        QCOMPARE(depth(stage), 2);

        if (end == "escape") {
            stage.key(Qt::Key_Escape);
        } else if (end == "quit") {
            emit session.quitStarting();
            verifyShut(stage);
            rest(stage);
            verifyShut(stage);
            emit fakeComputers().quitAppCompleted(QVariant());
        } else {
            if (end == "error") {
                emit session.displayLaunchError(s_Error);
            }
            emit session.sessionFinished(0);
            QCOMPARE(evaluate(stage, "streamSegueErrorDialog.visible").toBool(), end == "error");
            evaluate(stage, "streamSegueErrorDialog.close()");
            QTRY_VERIFY(!evaluate(stage, "streamSegueErrorDialog.visible").toBool());
        }
        verifyOpensAgain(stage);
    }

    // Coming back to this page would quit the game a second time
    void notWhileAGameQuits_data()
    {
        QTest::addColumn<QString>("end");
        QTest::newRow("done") << "done";
        QTest::newRow("error") << "error";
        QTest::newRow("starts another") << "next";
    }

    void notWhileAGameQuits()
    {
        QFETCH(QString, end);
        FakeSession session;
        sharedEngine()->rootContext()->setContextProperty("testSession", &session);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        push(stage, "QuitSegue", end == "next" ? "appName: 'Game', nextSession: testSession, nextAppName: 'Other'"
                                                : "appName: 'Game'");
        verifyShut(stage);
        rest(stage);
        verifyShut(stage);

        emit fakeComputers().quitAppCompleted(end == "error" ? QVariant(s_Error) : QVariant());
        if (end == "next") {
            verifyShut(stage);
            rest(stage);
            verifyShut(stage);
            emit session.sessionFinished(0);
        } else if (end == "error") {
            rest(stage);
            QCOMPARE(stage.focused(), stage.control("OK"));
            QVERIFY(text(stage, "Game wasn't quit"));
            QVERIFY(text(stage, s_Error));
            savePicture(stage, "quit-error");
            stage.key(Qt::Key_Escape);
            QTRY_VERIFY(!stage.control("OK"));
        }
        verifyOpensAgain(stage);
    }

    // The pages of the command line, which end with the app
    void notFromTheCommandLine_data()
    {
        QTest::addColumn<QString>("page");
        QTest::newRow("pair") << "CliPair";
        QTest::newRow("quit") << "CliQuitStreamSegue";
        QTest::newRow("stream") << "CliStartStreamSegue";
    }

    void notFromTheCommandLine()
    {
        QFETCH(QString, page);
        FakeSession session;
        CommandLine commandLine(page);
        FakeLauncher& launcher = commandLine.launcher;
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        QVERIFY(launcher.isExecuted());
        emit launcher.searchingComputer();
        verifyShut(stage);
        if (page == "CliStartStreamSegue") {
            // Another game runs: it quits, and then the stream starts
            push(stage, "QuitSegue", "appName: 'Game'");
            rest(stage);
            verifyShut(stage);
            emit fakeComputers().quitAppCompleted(QVariant());
            verifyShut(stage);
            rest(stage);
            QCOMPARE(depth(stage), 1);
            verifyShut(stage);
            emit launcher.sessionCreated("Other", &session);
            rest(stage);
            QCOMPARE(depth(stage), 2);
            verifyShut(stage);
        }
        emit launcher.failed(s_Error);
        verifyShut(stage);
    }

    // One step for one press, and a held key neither goes back twice nor asks to quit
    void heldEscapeGoesBackOnce_data()
    {
        QTest::addColumn<int>("key");
        QTest::newRow("escape") << int(Qt::Key_Escape);
        QTest::newRow("back") << int(Qt::Key_Back);
    }

    void heldEscapeGoesBackOnce()
    {
        QFETCH(int, key);
        const Qt::Key pressed = Qt::Key(key);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        openSettings(stage);
        QCOMPARE(depth(stage), 2);
        const auto asked = [&] { return evaluate(stage, "quitConfirmationDialog.visible").toBool(); };
        QTest::keyPress(stage.window, pressed);
        for (int i = 0; i < 4; i++) {
            stage.repeatKey(pressed);
        }
        rest(stage);
        stage.repeatKey(pressed);
        QTest::keyRelease(stage.window, pressed);
        rest(stage);
        QCOMPARE(depth(stage), 1);
        QVERIFY(!asked());
        stage.repeatKey(pressed);
        QVERIFY(!asked());
        stage.key(pressed);
        QVERIFY(asked());
    }

    // Settings tests the PC that is selected on the home screen, whoever selected it
    void selectedPcIsTheOneOfHome()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QCOMPARE(selectedUuid(stage), QString("u-attic"));
        openSettings(stage);
        QCOMPARE(selectedPc(stage).value("uuid").toString(), QString("u-attic"));
        stage.key(Qt::Key_Escape);
        rest(stage);

        chooseCard(stage, "u-den");
        openSettings(stage);
        const QVariantMap pc = selectedPc(stage);
        QCOMPARE(pc.value("uuid").toString(), QString("u-den"));
        QCOMPARE(pc.value("name").toString(), QString("Den"));
        QCOMPARE(pc.value("index").toInt(), 1);
        QCOMPARE(pc.value("online").toBool(), true);
        QCOMPARE(pc.value("paired").toBool(), true);
        QCOMPARE(pc.value("model").value<QObject*>(), &pcs());
        QVERIFY(stage.item("testConnection")->isEnabled());
    }

    void selectedPcSurvivesReorder()
    {
        const FakePc attic{"u-attic", "Attic"}, bath{"u-bath", "Bath"}, den{"u-den", "Den"}, alcove{"u-den", "Alcove"};
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        chooseCard(stage, "u-den");
        openSettings(stage);
        QQuickItem* test = stage.item("testConnection");
        stage.focus(test);

        // Another PC comes in front
        pcs().reset({attic, bath, den});
        QCOMPARE(selectedPc(stage).value("index").toInt(), 2);
        QCOMPARE(selectedPc(stage).value("uuid").toString(), QString("u-den"));
        // It was never gone: a disabled button loses the focus
        QCOMPARE(stage.focused(), test);
        // Removed before it
        pcs().remove("u-attic");
        QCOMPARE(selectedPc(stage).value("index").toInt(), 1);
        // Renamed, which also moves it
        pcs().reset({alcove, bath});
        QCOMPARE(selectedPc(stage).value("name").toString(), QString("Alcove"));
        QCOMPARE(selectedPc(stage).value("index").toInt(), 0);
        // Turned off
        pcs().setCard("u-den", FakeComputerModel::Off);
        QCOMPARE(selectedPc(stage).value("online").toBool(), false);
        QVERIFY(!test->isEnabled());
        pcs().setCard("u-den", FakeComputerModel::NotPaired);
        QCOMPARE(selectedPc(stage).value("paired").toBool(), false);
        // Others don't disturb
        pcs().setCard("u-den", FakeComputerModel::Online);
        QSignalSpy spy(stage.item("settingsPage"), SIGNAL(selectedPcChanged()));
        pcs().change("u-bath", [](FakePc& pc) { pc.name = "Bathroom"; });
        pcs().setCard("u-den", FakeComputerModel::Online);
        QCOMPARE(spy.count(), 0);
    }

    // The home screen selects another one then, or none
    void deletedPcIsNotTested()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        chooseCard(stage, "u-den");
        openSettings(stage);
        pcs().remove("u-den");
        QCOMPARE(selectedPc(stage).value("uuid").toString(), QString("u-attic"));
        pcs().reset({});
        QQuickItem* page = stage.item("settingsPage");
        QVERIFY(QQmlExpression(qmlContext(page), page, "selectedPc === null").evaluate().toBool());
        QVERIFY(!stage.item("testConnection")->isEnabled());
    }

    // The app's real dialog
    void realSpeedTestOpens()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        openSettings(stage);
        stage.focus(stage.item("testConnection"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QVERIFY(stage.control("Start"));
        QCOMPARE(depth(stage), 2);
        stage.key(Qt::Key_Escape);
        rest(stage);
        QTRY_VERIFY(!stage.control("Start"));
        QCOMPARE(depth(stage), 2);
        QTRY_COMPARE(stage.focusedName(), QString("testConnection"));
    }

    // Closing the app with Settings open saves
    void savedWhenTheAppCloses()
    {
        {
            Stage stage(mainQml());
            QVERIFY2(stage.window, qPrintable(stage.error()));
            openSettings(stage);
            stage.click(stage.item("enableVsync"));
            QVERIFY(!prefs()->enableVsync);
        }
        prefs()->reload();
        QVERIFY(!prefs()->enableVsync);
    }

    void startupWarningsQueue_data()
    {
        QTest::addColumn<QString>("first");
        QTest::addColumn<QString>("words");
        QTest::addColumn<QString>("answer");
        QTest::addColumn<QString>("url");
        const QString help = "https://github.com/vefilippo/opossum-play-desktop/blob/publish/docs/help.md#hardware-decoding";
        QTest::newRow("no decoder") << "noHwDecoderDialog" << "No hardware decoding" << "OK" << "";
        QTest::newRow("no decoder, help") << "noHwDecoderDialog" << "No hardware decoding" << "Help" << help;
        QTest::newRow("no decoder, escape") << "noHwDecoderDialog" << "No hardware decoding" << "" << "";
        QTest::newRow("xwayland") << "xWaylandDialog" << "Hardware decoding is off on XWayland" << "OK" << "";
        QTest::newRow("xwayland, help") << "xWaylandDialog" << "Hardware decoding is off on XWayland" << "Help" << help;
        QTest::newRow("other version") << "wow64Dialog" << "There is a better version for this PC" << "Not now" << "";
        QTest::newRow("other version, download") << "wow64Dialog" << "There is a better version for this PC" << "Download"
                                                 << "https://github.com/vefilippo/opossum-play-desktop/releases";
    }

    // Two at once: one after the other, by keys as with a controller
    void startupWarningsQueue()
    {
        QFETCH(QString, first);
        QFETCH(QString, words);
        QFETCH(QString, answer);
        QFETCH(QString, url);
        QDesktopServices::setUrlHandler("https", this, "openUrl");
        const auto restore = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
        m_Urls.clear();
        fakeSystem().hasHardwareAcceleration = false;
        fakeSystem().isRunningXWayland = first == "xWaylandDialog";
        fakeSystem().isWow64 = first == "wow64Dialog";
        fakeSystem().unmappedGamepads = "Pad <b>One</b>, Pad Two";
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QVERIFY(isShown(stage, first));
        QVERIFY(!isShown(stage, "unmappedGamepadDialog"));
        QCOMPARE(title(stage, first), words);
        QVERIFY(text(stage, words));
        QCOMPARE(stage.focused(), stage.control(first == "wow64Dialog" ? "Download" : "OK"));
        savePicture(stage, first);
        if (answer.isEmpty()) {
            stage.key(Qt::Key_Escape);
        } else {
            for (Qt::Key key : {Qt::Key_Up, Qt::Key_Left}) {
                if (stage.focused() != inDialog(stage, answer)) {
                    stage.key(key);
                }
            }
            QCOMPARE(stage.focused(), inDialog(stage, answer));
            stage.key(Qt::Key_Return);
        }
        QCOMPARE(m_Urls, url.isEmpty() ? QStringList() : QStringList{url});

        QVERIFY(!isShown(stage, first));
        QVERIFY(isShown(stage, "unmappedGamepadDialog"));
        QCOMPARE(title(stage, "unmappedGamepadDialog"), QString("Controller not recognised"));
        verifyOnOk(stage);
        QVERIFY(evaluate(stage, "unmappedGamepadDialog.text").toString().contains("Pad <b>One</b>, Pad Two"));
        QVERIFY(inDialog(stage, "Help"));
        stage.key(Qt::Key_Escape);
        stage.settle();
        QVERIFY(!isShown(stage, "unmappedGamepadDialog"));
        QVERIFY(!isShown(stage, first));
        QVERIFY(!isShown(stage, "quitConfirmationDialog"));
        QCOMPARE(focusedCard(stage), QString("u-attic"));
    }

    void errorBeforeQuit_data()
    {
        QTest::addColumn<bool>("connected");
        QTest::addColumn<bool>("error");
        QTest::addColumn<QString>("words");
        QTest::newRow("ended") << true << true << "The stream ended";
        QTest::newRow("never started") << false << true << "The stream couldn't start";
        QTest::newRow("no error") << true << false << "";
    }

    // From the command line, where the app ends with the stream: not before the message was read
    void errorBeforeQuit()
    {
        QFETCH(bool, connected);
        QFETCH(bool, error);
        QFETCH(QString, words);
        FakeSession session;
        CommandLine commandLine("CliStartStreamSegue");
        QSignalSpy quits(sharedEngine(), &QQmlEngine::quit);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        emit commandLine.launcher.sessionCreated("Hades", &session);
        rest(stage);
        QTRY_COMPARE(session.started, 1);
        if (connected) {
            emit session.connectionStarted();
            QVERIFY(!stage.window->isVisible());
        }
        if (error) {
            emit session.displayLaunchError(s_Error);
        }
        QVERIFY(!isShown(stage, "streamSegueErrorDialog"));
        emit session.sessionFinished(0);
        if (!error) {
            QCOMPARE(quits.count(), 1);
            return;
        }
        QCOMPARE(quits.count(), 0);
        QVERIFY(stage.window->isVisible());
        QVERIFY(isShown(stage, "streamSegueErrorDialog"));
        QCOMPARE(title(stage, "streamSegueErrorDialog"), words);
        QVERIFY(text(stage, s_Error));
        QVERIFY(!waits(stage));
        QVERIFY(!text(stage, "Starting Hades..."));
        verifyOnOk(stage);
        savePicture(stage, connected ? "error-ended" : "error-start");
        QCOMPARE(quits.count(), 0);
        stage.key(Qt::Key_Return);
        QCOMPARE(quits.count(), 1);
    }

    // The title is about the last stream, not about the one before it
    void errorTitleStartsAgain()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        FakeSession first, second;
        sharedEngine()->rootContext()->setContextProperty("testSession", &first);
        push(stage, "StreamSegue", "appName: 'Game', session: testSession");
        rest(stage);
        emit first.connectionStarted();
        emit first.sessionFinished(0);
        rest(stage);
        sharedEngine()->rootContext()->setContextProperty("testSession", &second);
        push(stage, "StreamSegue", "appName: 'Game', session: testSession");
        rest(stage);
        emit second.stageFailed("RTSP handshake", 60, "TCP 48010");
        emit second.sessionFinished(1);
        rest(stage);
        QVERIFY(isShown(stage, "streamSegueErrorDialog"));
        QCOMPARE(title(stage, "streamSegueErrorDialog"), QString("The stream couldn't start"));
        const QString message = evaluate(stage, "streamSegueErrorDialog.text").toString();
        QVERIFY(message.startsWith("Starting RTSP handshake failed: Error 60"));
        QVERIFY(message.contains("TCP 48010"));
        QVERIFY(message.contains("is blocking Opossum Play."));
        savePicture(stage, "error-stage");
        stage.key(Qt::Key_Escape);
        QCOMPARE(evaluate(stage, "streamSegueErrorDialog.text").toString(), QString());
    }

    // The game's name stays while the stages go by
    void startingKeepsTheName()
    {
        for (const bool resume : {false, true}) {
            FakeSession session;
            sharedEngine()->rootContext()->setContextProperty("testSession", &session);
            Stage stage(mainQml());
            QVERIFY2(stage.window, qPrintable(stage.error()));
            push(stage, "StreamSegue", QString("appName: 'Hades', session: testSession, isResume: %1").arg(resume ? "true" : "false"));
            rest(stage);
            QTRY_COMPARE(session.started, 1);
            const QString words = resume ? "Resuming Hades..." : "Starting Hades...";
            QVERIFY(text(stage, words));
            QVERIFY(!text(stage, "Connecting to the PC…"));
            QTRY_VERIFY(waits(stage));
            for (const char* stageName : {"platform initialization", "RTSP handshake"}) {
                emit session.stageStarting(stageName);
                stage.settle();
                QVERIFY(text(stage, words));
                QVERIFY(text(stage, "Connecting to the PC…"));
            }
            savePicture(stage, resume ? "resuming" : "starting");
            // Nothing of it is there when the page slides out after the stream
            emit session.connectionStarted();
            QVERIFY(!text(stage, words));
            QVERIFY(!waits(stage));
            emit session.sessionFinished(0);
        }
    }

    void launchWarningShows()
    {
        FakeSession session;
        sharedEngine()->rootContext()->setContextProperty("testSession", &session);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        push(stage, "StreamSegue", "appName: 'Hades', session: testSession");
        rest(stage);
        QTRY_COMPARE(session.started, 1);

        QElapsedTimer clock;
        clock.start();
        emit session.displayLaunchWarning(s_Warnings[0]);
        stage.settle();
        QVERIFY(text(stage, s_Warnings[0]));
        QTest::qWait(1500);
        // The second one takes the place of the first, and has its own three seconds
        emit session.displayLaunchWarning(s_Warnings[1]);
        stage.settle();
        savePicture(stage, "starting-warning");
        QVERIFY(!text(stage, s_Warnings[0]));
        QVERIFY(text(stage, s_Warnings[1]));
        clock.restart();
        QTRY_VERIFY_WITH_TIMEOUT(!text(stage, s_Warnings[1]), 3400);
        QVERIFY2(clock.elapsed() >= 2800, QByteArray::number(clock.elapsed()));
        QVERIFY(text(stage, "Starting Hades..."));
    }

    void streamHint_data()
    {
        QTest::addColumn<int>("gamepads");
        QTest::addColumn<bool>("mac");
        QTest::addColumn<bool>("menu");
        QTest::addColumn<QString>("hint");
        const QString pad = "Stream menu: Select+L1+R1+Y · Leave the game: Start+Select+L1+R1";
        QTest::newRow("controller") << 1 << false << true << pad;
        QTest::newRow("controller on a mac") << 1 << true << true << pad;
        QTest::newRow("alt") << 0 << false << true << "Stream menu: Ctrl+Alt+Shift+\\ · Leave the game: Ctrl+Alt+Shift+Q";
        QTest::newRow("option") << 0 << true << true << "Stream menu: Control+Option+Shift+\\ · Leave the game: Control+Option+Shift+Q";
        // X11 and Wayland
        QTest::newRow("controller, no menu") << 1 << false << false << "Leave the game: Start+Select+L1+R1";
        QTest::newRow("keyboard, no menu") << 0 << false << false << "Leave the game: Ctrl+Alt+Shift+Q";
    }

    void streamHint()
    {
        QFETCH(int, gamepads);
        QFETCH(bool, mac);
        QFETCH(bool, menu);
        QFETCH(QString, hint);
        fakeGamepads().gamepads = gamepads;
        FakeSession session;
        session.hasStreamMenu = menu;
        sharedEngine()->rootContext()->setContextProperty("testSession", &session);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        push(stage, "StreamSegue", QString("appName: 'Hades', session: testSession, isMac: %1").arg(mac ? "true" : "false"));
        rest(stage);
        QTRY_COMPARE(session.started, 1);
        QVERIFY(text(stage, hint));
    }

    void cliPairShowsPin()
    {
        for (const bool works : {true, false}) {
            CommandLine commandLine("CliPair");
            QSignalSpy quits(sharedEngine(), &QQmlEngine::quit);
            Stage stage(mainQml());
            QVERIFY2(stage.window, qPrintable(stage.error()));
            rest(stage);
            emit commandLine.launcher.searchingComputer();
            QVERIFY(text(stage, "Establishing connection to PC..."));
            emit commandLine.launcher.pairing("<u>Den</u>", "0427");
            stage.settle();
            QVERIFY(text(stage, "Pair with <u>Den</u>"));
            QVERIFY(text(stage, "Enter this PIN on the PC."));
            QCOMPARE(evaluate(stage, "stackView.currentItem.children[0].code").toString(), QString("0427"));
            QVERIFY(waits(stage));
            savePicture(stage, "pair");
            if (works) {
                emit commandLine.launcher.success();
            } else {
                emit commandLine.launcher.failed(s_Error);
            }
            verifyOnOk(stage);
            QVERIFY(!waits(stage));
            // It isn't always a failure: the PC can be paired already
            QVERIFY(text(stage, works ? "Paired" : "Pairing"));
            QVERIFY(text(stage, works ? "Pairing completed successfully" : s_Error));
            savePicture(stage, works ? "paired" : "pair-failed");
            QCOMPARE(quits.count(), 0);
            stage.key(Qt::Key_Return);
            QCOMPARE(quits.count(), 1);
        }
        // Escape leaves while it waits
        CommandLine commandLine("CliPair");
        QSignalSpy quits(sharedEngine(), &QQmlEngine::quit);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        stage.key(Qt::Key_Escape);
        QCOMPARE(quits.count(), 1);
    }

    void cliQuitQuestion_data()
    {
        QTest::addColumn<QString>("game");
        QTest::addColumn<QString>("question");
        QTest::addColumn<QString>("answer");
        QTest::addColumn<QString>("quitting");
        QTest::newRow("cancel") << "Hades" << "Quit Hades?" << "Cancel" << "";
        QTest::newRow("escape") << "Hades" << "Quit Hades?" << "" << "";
        QTest::newRow("quit") << "Hades" << "Quit Hades?" << "Quit game" << "Quitting Hades...";
        // One that isn't in the PC's list
        QTest::newRow("quit without a name") << "" << "Quit the running game?" << "Quit game" << "Quitting the game...";
    }

    void cliQuitQuestion()
    {
        QFETCH(QString, game);
        QFETCH(QString, question);
        QFETCH(QString, answer);
        QFETCH(QString, quitting);
        CommandLine commandLine("CliStartStreamSegue");
        QSignalSpy quits(sharedEngine(), &QQmlEngine::quit);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        emit commandLine.launcher.searchingApp();
        QVERIFY(text(stage, "Loading app list..."));
        emit commandLine.launcher.appQuitRequired(game);
        stage.settle();
        QVERIFY(text(stage, question));
        QVERIFY(text(stage, "Unsaved progress is lost."));
        QCOMPARE(stage.focused(), stage.control("Cancel"));
        QCOMPARE(quits.count(), 0);
        savePicture(stage, "quit-question");
        if (answer == "Quit game") {
            stage.click(inDialog(stage, answer));
            rest(stage);
            QVERIFY(isOpen(stage, "QuitSegue"));
            QVERIFY(text(stage, quitting));
            QVERIFY(waits(stage));
            QCOMPARE(commandLine.launcher.quits, 1);
            QCOMPARE(quits.count(), 0);
            savePicture(stage, "quitting");
            emit fakeComputers().quitAppCompleted(QVariant());
            rest(stage);
        } else {
            stage.key(answer.isEmpty() ? Qt::Key_Escape : Qt::Key_Return);
            QCOMPARE(quits.count(), 1);
            QCOMPARE(commandLine.launcher.quits, 0);
        }
    }

    // The launcher says it again at every news of the PC, until the game is gone
    void cliAsksOnce()
    {
        CommandLine commandLine("CliStartStreamSegue");
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        emit commandLine.launcher.searchingApp();
        emit commandLine.launcher.appQuitRequired("Hades");
        stage.settle();
        stage.key(Qt::Key_Tab);
        QCOMPARE(stage.focused(), stage.control("Quit game"));
        emit commandLine.launcher.appQuitRequired("Other");
        stage.settle();
        QVERIFY(text(stage, "Quit Hades?"));
        QCOMPARE(stage.focused(), stage.control("Quit game"));
        stage.key(Qt::Key_Return);
        rest(stage);
        QVERIFY(isOpen(stage, "QuitSegue"));
        emit commandLine.launcher.appQuitRequired("Hades");
        stage.settle();
        QVERIFY(!text(stage, "Quit Hades?"));
        QVERIFY(text(stage, "Quitting Hades..."));
        emit fakeComputers().quitAppCompleted(QVariant());
        rest(stage);
        // Still running for a moment, as far as the PC has told
        emit commandLine.launcher.appQuitRequired("Hades");
        stage.settle();
        QVERIFY(!text(stage, "Quit Hades?"));
        QCOMPARE(commandLine.launcher.quits, 1);
    }

    // The game that quits for the command line, and what went wrong
    void cliQuitsAGame()
    {
        CommandLine commandLine("CliQuitStreamSegue");
        QSignalSpy quits(sharedEngine(), &QQmlEngine::quit);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        emit commandLine.launcher.searchingComputer();
        QVERIFY(text(stage, "Establishing connection to PC..."));
        emit commandLine.launcher.quittingApp();
        QVERIFY(text(stage, "Quitting app..."));
        emit commandLine.launcher.failed(s_Error);
        verifyOnOk(stage);
        QVERIFY(text(stage, "The game wasn't quit"));
        QVERIFY(!waits(stage));
        QVERIFY(!text(stage, "Quitting app..."));
        QVERIFY(text(stage, s_Error));
        QCOMPARE(quits.count(), 0);
        stage.key(Qt::Key_Escape);
        QCOMPARE(quits.count(), 1);
    }

    // The launcher hears of it first, then the page that quits: one message, and one press ends the app
    void cliQuitFails()
    {
        CommandLine commandLine("CliStartStreamSegue");
        QSignalSpy quits(sharedEngine(), &QQmlEngine::quit);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        emit commandLine.launcher.searchingApp();
        emit commandLine.launcher.appQuitRequired("Hades");
        stage.settle();
        stage.click(stage.control("Quit game"));
        rest(stage);
        QVERIFY(isOpen(stage, "QuitSegue"));
        emit commandLine.launcher.failed(s_Error);
        emit fakeComputers().quitAppCompleted(QVariant(s_Error));
        rest(stage);
        QCOMPARE(depth(stage), 1);
        QVERIFY(text(stage, "The stream couldn't start"));
        QVERIFY(!text(stage, "Hades wasn't quit"));
        QVERIFY(!waits(stage));
        verifyOnOk(stage);
        savePicture(stage, "cli-quit-failed");
        QCOMPARE(quits.count(), 0);
        stage.key(Qt::Key_Return);
        QCOMPARE(quits.count(), 1);
    }

    // The command line goes on under a warning of the start, which keeps the keys until it is closed
    void warningOverTheCommandLine()
    {
        fakeSystem().hasHardwareAcceleration = false;
        FakeSession session;
        CommandLine commandLine("CliStartStreamSegue");
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        verifyOnOk(stage);
        push(stage, "QuitSegue", "appName: 'Hades'");
        QCOMPARE(stage.focused(), stage.control("OK"));
        rest(stage);
        verifyOnOk(stage);
        emit fakeComputers().quitAppCompleted(QVariant());
        QCOMPARE(stage.focused(), stage.control("OK"));
        rest(stage);
        QCOMPARE(depth(stage), 1);
        verifyOnOk(stage);
        emit commandLine.launcher.sessionCreated("Other", &session);
        rest(stage);
        QVERIFY(isOpen(stage, "StreamSegue"));
        verifyOnOk(stage);
        stage.key(Qt::Key_Return);
        QVERIFY(!isShown(stage, "noHwDecoderDialog"));
        // Then they go to the page that is open now
        QVERIFY(evaluate(stage, "stackView.currentItem.activeFocus").toBool());
    }

    void noOldLook_data()
    {
        QTest::addColumn<QString>("page");
        for (const char* page : {"CliPair", "CliQuitStreamSegue", "CliStartStreamSegue"}) {
            QTest::newRow(page) << QString(page);
        }
    }

    // The pages of the command line come without the home screen, and those of a stream open over them
    void noOldLook()
    {
        QFETCH(QString, page);
        CommandLine commandLine(page);
        FakeSession session;
        sharedEngine()->rootContext()->setContextProperty("testSession", &session);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        rest(stage);
        QCOMPARE(stage.window->color(), QColor("#1D0F1D"));
        QCOMPARE(oldControls(stage.window), QStringList());
        push(stage, "QuitSegue", "appName: 'Game'");
        rest(stage);
        push(stage, "StreamSegue", "appName: 'Game', session: testSession");
        rest(stage);
        QTRY_COMPARE(session.started, 1);
        emit session.displayLaunchWarning(s_Warnings[0]);
        stage.settle();
        QCOMPARE(oldControls(stage.window), QStringList());
    }

public:
    Q_INVOKABLE void openUrl(const QUrl& url) { m_Urls += url.toString(); }

private:
    QStringList m_Urls;
};

SETTINGS_TEST_MAIN(TestApp)
#include "tst_app.moc"
