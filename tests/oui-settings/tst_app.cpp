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
    Q_INVOKABLE void quitRunningApp() {}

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
            QVERIFY(stage.control("OK"));
            QTRY_VERIFY(!stage.item("homePage")->hasActiveFocus());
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
        QQmlContext* context = sharedEngine()->rootContext();
        const auto restore = qScopeGuard([&] { context->setContextProperty("initialView", "qrc:/gui/home/HomePage.qml"); });
        FakeSession session;
        FakeLauncher launcher;
        context->setContextProperty("launcher", &launcher);
        context->setContextProperty("initialView", "qrc:/gui/" + page + ".qml");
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

    // The app's real dialog, which needs the window and Qt's own controls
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
};

SETTINGS_TEST_MAIN(TestApp)
#include "tst_app.moc"
