#include <QDesktopServices>
#include <QScopeGuard>
#include <QSignalSpy>

#include "apptest.h"
#include "quietwindow.h"

// The home screen in the app: the real main.qml, Settings and pages of a stream, with false PCs, games and
// streams. tst_page tests how it looks and scrolls.

using Model = FakeComputerModel;

class TestHome : public AppTest
{
    Q_OBJECT

    static qreal scrolled(const Stage& stage) { return stage.item("scroller")->property("contentY").toReal(); }

    static QList<FakeGame> manyGames(int count, int automatic = 0)
    {
        QList<FakeGame> games;
        for (int i = 1; i <= count; i++) {
            games += {i, QString("Game %1").arg(i, 3, 10, QChar('0')), false, i == automatic};
        }
        return games;
    }

    static void pcAtStart(const QString& uuid, int card)
    {
        for (FakePc& pc : Model::s_Start) {
            if (pc.uuid == uuid) {
                pc.card = card;
            }
        }
    }

    // Whether a session was made since the last time, or another page opened
    static bool started(const Stage& stage)
    {
        return !pcGames().takeCalls().filter("session").isEmpty() || !isOpen(stage, "HomePage");
    }

    // The whole tile lies in the view, under the header
    static bool inView(QQuickItem* item)
    {
        const QRectF place = Stage::rect(item);
        return place.top() >= 66 && place.bottom() <= item->window()->height();
    }

    static QList<QQuickItem*> allItems(QQuickItem* root)
    {
        QList<QQuickItem*> items{root};
        for (int i = 0; i < items.size(); i++) {
            items += items[i]->childItems();
        }
        return items;
    }

    static QObject* dialog(const Stage& stage, const QString& name)
    {
        return stage.item("homePage")->findChild<QObject*>(name);
    }

    static bool isVisible(const QObject* dialog) { return dialog && dialog->property("visible").toBool(); }

    // In the open menu
    static void choose(Stage& stage, const QString& entry)
    {
        for (int i = 0; i < 12; i++) {
            QQuickItem* list = stage.item("menuList");
            QVERIFY(list);
            if (list->property("currentItem").value<QQuickItem*>()->property("text").toString() == entry) {
                stage.key(Qt::Key_Return);
                stage.settle();
                return;
            }
            stage.key(Qt::Key_Down);
        }
        QFAIL(qPrintable("No entry " + entry));
    }

    static void openMenu(Stage& stage, QQuickItem* control)
    {
        QVERIFY(control);
        QTest::mouseClick(stage.window, Qt::RightButton, Qt::NoModifier, Stage::rect(control).center().toPoint());
        stage.settle();
    }

    static void endStream(Stage& stage)
    {
        QTRY_COMPARE(pcGames().session->started, 1);
        emit pcGames().session->sessionFinished(0);
        rest(stage);
        QVERIFY(isOpen(stage, "HomePage"));
    }

private slots:
    void neverStartsByItself()
    {
        FakeAppModel::s_Start["u-attic"] = manyGames(3, 2);
        FakeAppModel::s_Start["u-shed"] = manyGames(3, 1);
        FakeAppModel::s_StartRunning.clear();
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QCOMPARE(selectedUuid(stage), QString("u-attic"));
        QCOMPARE(focusedCard(stage), QString("u-attic"));
        QVERIFY(!started(stage));
        // The focus
        stage.key(Qt::Key_Right);
        stage.key(Qt::Key_Left);
        QVERIFY(!started(stage));
        // Off and on
        pcs().setCard("u-attic", Model::Off);
        pcs().setCard("u-attic", Model::Online);
        stage.settle();
        QVERIFY(!started(stage));
        // After a stream
        stage.click(tile(stage, 3));
        rest(stage);
        QCOMPARE(pcGames().takeCalls(), QStringList{"session 3"});
        endStream(stage);
        QVERIFY(!started(stage));
        // Paired
        stage.click(card(stage, "u-shed"));
        stage.settle();
        QCOMPARE(pcs().takeCalls(), QStringList{"pair u-shed 0427"});
        pcs().finishPairing("u-shed");
        rest(stage);
        QCOMPARE(selectedUuid(stage), QString("u-shed"));
        QCOMPARE(pcGames().shownPc(), QString("u-shed"));
        QTRY_COMPARE(focusedCard(stage), QString("u-shed"));
        QVERIFY(!started(stage));
        // An older poll says once more that it isn't
        pcs().setCard("u-shed", Model::NotPaired);
        pcs().setCard("u-shed", Model::Online);
        stage.settle();
        QVERIFY(!started(stage));
        QVERIFY(!isVisible(dialog(stage, "pinDialog")));
        QVERIFY(!isVisible(dialog(stage, "errorDialog")));
        // The app selects another PC
        pcs().remove("u-shed");
        stage.settle();
        QVERIFY(selectedUuid(stage) != "u-shed");
        QVERIFY(!started(stage));
    }

    void cardStartsAutomatically_data()
    {
        QTest::addColumn<QString>("how");
        QTest::newRow("click") << "click";
        // A controller's A is Return
        QTest::newRow("return") << "return";
    }

    void cardStartsAutomatically()
    {
        QFETCH(QString, how);
        FakeAppModel::s_Start["u-loft"] = manyGames(4, 4);
        Model::s_Start += {"u-loft", "Loft", Model::Online};
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        const auto press = [&](const QString& uuid) {
            if (how == "click") {
                stage.item("scroller")->setProperty("contentY", 0);
                stage.settle();
                stage.click(card(stage, uuid));
            } else {
                stage.focus(card(stage, uuid));
                stage.key(Qt::Key_Return);
            }
            rest(stage);
        };
        // Another one, then the one that is selected
        for (int i = 0; i < 2; i++) {
            press("u-loft");
            QCOMPARE(pcGames().takeCalls().filter("session"), QStringList{"session 4"});
            QVERIFY(isOpen(stage, "StreamSegue"));
            QCOMPARE(evaluate(stage, "stackView.currentItem.appName").toString(), QString("Game 004"));
            QCOMPARE(evaluate(stage, "stackView.currentItem.isResume").toBool(), false);
            endStream(stage);
        }
        // The choice was stored
        prefs()->reload();
        QCOMPARE(prefs()->lastPc, QString("u-loft"));

        // Not while a game runs, also when only the list of games knows it yet
        pcGames().setRunning(1);
        press("u-loft");
        QVERIFY(!started(stage));
        pcs().setCard("u-loft", Model::Running, "Game 001");
        press("u-loft");
        QVERIFY(!started(stage));
        QVERIFY(!stage.control("Cancel"));
        // Nor on a PC that is off
        pcGames().setRunning(0);
        pcs().setCard("u-loft", Model::Off);
        press("u-loft");
        QVERIFY(!started(stage));
    }

    // The warning at the start: Escape closes it and does nothing else
    void warnsAtTheStart()
    {
        FakeAppModel::s_Start["u-attic"] = manyGames(3, 1);
        fakeSystem().hasHardwareAcceleration = false;
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QTRY_VERIFY(evaluate(stage, "noHwDecoderDialog.activeFocus").toBool());
        QCOMPARE(stage.focused(), stage.control("OK"));
        QVERIFY(!stage.item("homePage")->hasActiveFocus());
        stage.key(Qt::Key_Escape);
        QTRY_VERIFY(!evaluate(stage, "noHwDecoderDialog.visible").toBool());
        QTRY_COMPARE(focusedCard(stage), QString("u-attic"));
        QVERIFY(!evaluate(stage, "quitConfirmationDialog.visible").toBool());
        QVERIFY(!started(stage));
    }

    // Two presses, one stream
    void doublePressStartsOnce()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QMetaObject::invokeMethod(tile(stage, 1), "clicked");
        QMetaObject::invokeMethod(tile(stage, 1), "clicked");
        rest(stage);
        QCOMPARE(pcGames().takeCalls().filter("session"), QStringList{"session 1"});
        QCOMPARE(depth(stage), 2);
    }

    void showAllNeverStarts()
    {
        FakeAppModel::s_Start["u-attic"] = {{1, "Celeste", false, true}, {4, "Zelda", true}};
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QVERIFY(!tile(stage, 4));
        pcGames().takeCalls();
        openMenu(stage, card(stage, "u-attic"));
        choose(stage, "Show all games");
        QCOMPARE(pcGames().takeCalls(), QStringList{"show u-attic hidden"});
        QVERIFY(tile(stage, 4));
        QVERIFY(stage.find([](QQuickItem* item) { return item->isVisible() && item->property("text") == "Hidden games too"; }));
        QVERIFY(isOpen(stage, "HomePage"));
        // The other PC doesn't show its own, and a press on the card goes back to the usual ones
        chooseCard(stage, "u-den");
        QVERIFY(!pcGames().withHidden());
        openMenu(stage, card(stage, "u-den"));
        choose(stage, "Show all games");
        QVERIFY(pcGames().withHidden());
        chooseCard(stage, "u-den");
        QVERIFY(!pcGames().withHidden());

        // It went off while the menu was open
        openMenu(stage, card(stage, "u-attic"));
        pcs().setCard("u-attic", Model::Off);
        choose(stage, "Show all games");
        QCOMPARE(selectedUuid(stage), QString("u-den"));
    }

    // The entries of a card's menu do what they say, to the PC they were opened for
    void cardMenu_data()
    {
        QTest::addColumn<QString>("uuid");
        QTest::addColumn<QString>("entry");
        QTest::addColumn<QString>("call");
        QTest::addColumn<QString>("dialogName");
        QTest::newRow("wake") << "u-off" << "Wake" << "wake u-off" << "";
        QTest::newRow("pin") << "u-shed" << "Pair with a PIN" << "pair u-shed 0427" << "pinDialog";
        QTest::newRow("otp") << "u-shed" << "Pair with a one-time password" << "" << "otpDialog";
        QTest::newRow("ports") << "u-den" << "Check blocked ports" << "ports u-aa" << "portsDialog";
        QTest::newRow("rename") << "u-den" << "Rename" << "" << "renameDialog";
        QTest::newRow("details") << "u-den" << "Details" << "" << "detailsDialog";
        QTest::newRow("remove") << "u-den" << "Remove" << "" << "removeDialog";
    }

    void cardMenu()
    {
        QFETCH(QString, uuid);
        QFETCH(QString, entry);
        QFETCH(QString, call);
        QFETCH(QString, dialogName);
        Model::s_Start += {"u-off", "Tower", Model::Off};
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        openMenu(stage, card(stage, uuid));
        // Another PC comes in front
        QList<FakePc> more = pcs().pcs();
        more.prepend({"u-aa", "Aa", Model::Online});
        pcs().reset(more);
        choose(stage, entry);
        QCOMPARE(pcs().takeCalls(), call.isEmpty() ? QStringList() : QStringList{call});
        if (!dialogName.isEmpty()) {
            QObject* opened = dialog(stage, dialogName);
            QVERIFY(isVisible(opened));
            if (dialogName != "portsDialog") {
                QVERIFY(opened->property("title").toString().contains(pcs().pc(uuid).name));
            }
            stage.key(Qt::Key_Escape);
            QTRY_VERIFY(!isVisible(opened));
            QTRY_COMPARE(focusedCard(stage), uuid);
        }
        // None of them selects the PC
        QCOMPARE(selectedUuid(stage), QString("u-attic"));
    }

    // The PC changed while its menu was open: what no longer fits it does nothing
    void cardMenuTooLate_data()
    {
        QTest::addColumn<QString>("entry");
        QTest::addColumn<int>("before");
        QTest::addColumn<int>("after");
        QTest::newRow("pin, paired") << "Pair with a PIN" << int(Model::NotPaired) << int(Model::Online);
        QTest::newRow("otp, paired") << "Pair with a one-time password" << int(Model::NotPaired) << int(Model::Online);
        QTest::newRow("pin, off") << "Pair with a PIN" << int(Model::NotPaired) << int(Model::Off);
        QTest::newRow("speed, off") << "Test connection" << int(Model::Online) << int(Model::Off);
        QTest::newRow("speed, not paired") << "Test connection" << int(Model::Online) << int(Model::NotPaired);
    }

    void cardMenuTooLate()
    {
        QFETCH(QString, entry);
        QFETCH(int, before);
        QFETCH(int, after);
        pcAtStart("u-den", before);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        openMenu(stage, card(stage, "u-den"));
        pcs().setCard("u-den", Model::CardState(after));
        choose(stage, entry);
        QCOMPARE(pcs().takeCalls(), QStringList());
        for (const char* name : {"pinDialog", "otpDialog", "errorDialog"}) {
            QVERIFY2(!isVisible(dialog(stage, name)), name);
        }
        QCOMPARE(FakeSpeedTest::s_Started, QStringList());
        QTRY_COMPARE(focusedCard(stage), QString("u-den"));
    }

    void unsupportedIsExplained()
    {
        pcAtStart("u-den", Model::Unsupported);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        stage.click(card(stage, "u-den"));
        QVERIFY(isVisible(dialog(stage, "errorDialog")));
        QVERIFY(dialog(stage, "errorDialog")->property("title").toString().contains("Den"));
    }

    void pcGoesAway()
    {
        for (int i = 0; i < 9; i++) {
            Model::s_Start += {QString("u-x%1").arg(i), QString("X %1").arg(i), Model::Online};
        }
        FakeAppModel::s_Start["u-attic"] = manyGames(40);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        // The focus on another card than the selected one, further down
        stage.focus(card(stage, "u-x5"));
        stage.settle();
        stage.item("scroller")->setProperty("contentY", 150);
        stage.settle();
        const auto unchanged = [&] {
            stage.settle();
            return selectedUuid(stage) == "u-attic" && focusedCard(stage) == "u-x5" && scrolled(stage) == 150;
        };
        QVERIFY(unchanged());
        pcs().setCard("u-attic", Model::Off);
        QVERIFY(unchanged());
        QVERIFY(!tile(stage, 1)->isVisible());
        QVERIFY(stage.item("mascot"));
        pcs().setCard("u-attic", Model::Online);
        QVERIFY(unchanged());
        QVERIFY(tile(stage, 1)->isVisible());
    }

    void backFromAStream_data()
    {
        QTest::addColumn<QString>("end");
        QTest::newRow("finished") << "finished";
        QTest::newRow("error") << "error";
        QTest::newRow("quits the game") << "quits";
    }

    void backFromAStream()
    {
        QFETCH(QString, end);
        FakeAppModel::s_Start["u-attic"] = manyGames(60);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QQuickItem* game = tile(stage, 40);
        stage.focus(game);
        stage.settle();
        const qreal y = scrolled(stage);
        QVERIFY(y > 0);
        stage.key(Qt::Key_Return);
        rest(stage);
        QCOMPARE(pcGames().takeCalls().filter("session"), QStringList{"session 40"});
        QTRY_COMPARE(pcGames().session->started, 1);

        // The PCs aren't asked how they are while the stream runs
        const auto polling = [] { return fakeComputers().calls.filter("olling"); };
        QCOMPARE(polling().last(), QString("startPolling"));
        fakeComputers().calls.clear();
        emit pcGames().session->connectionStarted();
        QVERIFY(!stage.window->isVisible());
        QCOMPARE(polling(), QStringList{"stopPollingAsync"});

        if (end == "error") {
            emit pcGames().session->displayLaunchError(s_Error);
        }
        if (end == "quits") {
            emit pcGames().session->quitStarting();
            rest(stage);
            QVERIFY(isOpen(stage, "QuitSegue"));
            emit fakeComputers().quitAppCompleted(QVariant());
        } else {
            emit pcGames().session->sessionFinished(0);
        }
        rest(stage);
        QVERIFY(isOpen(stage, "HomePage"));
        QVERIFY(stage.window->isVisible());
        QTRY_COMPARE(polling(), (QStringList{"stopPollingAsync", "startPolling"}));
        if (end == "error") {
            // Keys go to the message, not to the game behind it
            QTRY_VERIFY(!stage.item("homePage")->hasActiveFocus());
            stage.settle();
            QVERIFY(!stage.item("homePage")->hasActiveFocus());
            stage.key(Qt::Key_Escape);
            QTRY_VERIFY(!evaluate(stage, "streamSegueErrorDialog.visible").toBool());
            QVERIFY(!started(stage));
        }
        QTRY_COMPARE(stage.focused(), game);
        stage.settle();
        QCOMPARE(selectedUuid(stage), QString("u-attic"));
        QCOMPARE(scrolled(stage), y);

        // The PC says only now that the game runs, and later that it doesn't
        pcs().setCard("u-attic", Model::Running, "Game 040");
        pcGames().setRunning(40);
        stage.settle();
        QCOMPARE(pcGames().appIds().first(), 40);
        QCOMPARE(stage.focused(), game);
        QVERIFY(inView(game));
        pcs().setCard("u-attic", Model::Online);
        pcGames().setRunning(0);
        stage.settle();
        QCOMPARE(stage.focused(), game);
        QVERIFY(inView(game));

        // Not after the user went elsewhere
        stage.item("scroller")->setProperty("contentY", 0);
        stage.settle();
        pcGames().setRunning(39);
        pcGames().setRunning(0);
        stage.settle();
        QCOMPARE(scrolled(stage), 0.0);
    }

    // The game moved to the front while the stream covered the page
    void movedDuringTheStream()
    {
        FakeAppModel::s_Start["u-attic"] = manyGames(60);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        stage.focus(tile(stage, 40));
        stage.key(Qt::Key_Return);
        rest(stage);
        pcs().setCard("u-attic", Model::Running, "Game 040");
        pcGames().setRunning(40);
        endStream(stage);
        QTRY_VERIFY(inView(tile(stage, 40)));
        QCOMPARE(stage.focused(), tile(stage, 40));
    }

    // The stream ends while another program is active: nothing in the window has the active focus then
    void backInTheBackground_data()
    {
        QTest::addColumn<QString>("meanwhile");
        QTest::newRow("nothing") << "";
        QTest::newRow("a question opens") << "question";
        QTest::newRow("the stream failed") << "error";
    }

    void backInTheBackground()
    {
        QFETCH(QString, meanwhile);
        for (const bool automatic : {false, true}) {
            FakeAppModel::s_Start["u-attic"] = manyGames(60, automatic ? 40 : 0);
            Stage stage(mainQml());
            QVERIFY2(stage.window, qPrintable(stage.error()));
            if (!automatic) {
                stage.focus(tile(stage, 40));
            }
            stage.key(Qt::Key_Return);
            rest(stage);
            QCOMPARE(pcGames().takeCalls().filter("session"), QStringList{"session 40"});
            QTRY_COMPARE(pcGames().session->started, 1);

            OtherProgram browser(stage.window);
            QVERIFY(browser.isActive());
            QVERIFY(!stage.focused());
            // Now it is the first one, far from where the page is
            pcs().setCard("u-attic", Model::Running, "Game 040");
            pcGames().setRunning(40);
            if (meanwhile == "error") {
                emit pcGames().session->displayLaunchError(s_Error);
            }
            endStream(stage);
            stage.settle();
            if (meanwhile == "question") {
                evaluate(stage, "quitConfirmationDialog.open()");
                stage.settle();
            }
            QVERIFY(browser.goBack());
            stage.settle();
            if (meanwhile != "") {
                const QString dialog = meanwhile == "error" ? "streamSegueErrorDialog" : "quitConfirmationDialog";
                QTRY_VERIFY(evaluate(stage, dialog + ".activeFocus").toBool());
                QVERIFY(!stage.item("homePage")->hasActiveFocus());
                stage.key(Qt::Key_Escape);
                QTRY_VERIFY(!evaluate(stage, dialog + ".visible").toBool());
            }
            QTRY_COMPARE(stage.focused(), tile(stage, 40));
            QTRY_VERIFY(inView(tile(stage, 40)));
            QVERIFY(stage.focused()->property("visualFocus").toBool());
            QVERIFY(!started(stage));
        }
    }

    // Started from the card: the game is shown, wherever it is
    void backFromAnAutomaticStart_data()
    {
        QTest::addColumn<bool>("connects");
        QTest::addColumn<QString>("goesWrong");
        QTest::newRow("no error") << true << "";
        QTest::newRow("failed start") << false << "stream";
        QTest::newRow("error after it connected") << true << "stream";
        QTest::newRow("the game wasn't quit") << true << "quit";
    }

    void backFromAnAutomaticStart()
    {
        QFETCH(bool, connects);
        QFETCH(QString, goesWrong);
        FakeAppModel::s_Start["u-attic"] = manyGames(60, 50);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        stage.key(Qt::Key_Return);
        rest(stage);
        QTRY_COMPARE(pcGames().session->started, 1);
        if (connects) {
            emit pcGames().session->connectionStarted();
        }
        if (goesWrong == "quit") {
            emit pcGames().session->quitStarting();
            rest(stage);
            QVERIFY(isOpen(stage, "QuitSegue"));
            emit fakeComputers().quitAppCompleted(QVariant(s_Error));
            rest(stage);
        } else {
            if (goesWrong == "stream") {
                emit pcGames().session->displayLaunchError(s_Error);
            }
            endStream(stage);
        }
        if (goesWrong != "") {
            QTRY_COMPARE(stage.focused(), stage.control("OK"));
            stage.key(Qt::Key_Return);
        }
        QTRY_COMPARE(stage.focused(), tile(stage, 50));
        stage.settle();
        QVERIFY(inView(tile(stage, 50)));
        QVERIFY(tile(stage, 50)->property("visualFocus").toBool());
    }

    void quitAndPlay()
    {
        prefs()->lastPc = "u-den";
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QCOMPARE(selectedUuid(stage), QString("u-den"));
        pcGames().takeCalls();
        stage.focus(tile(stage, 5));
        stage.key(Qt::Key_Return);
        stage.settle();
        stage.click(stage.control("Quit and play Stardew Valley"));
        rest(stage);
        QVERIFY(isOpen(stage, "QuitSegue"));
        QCOMPARE(evaluate(stage, "stackView.currentItem.appName").toString(), QString("Hades"));
        QCOMPARE(pcGames().takeCalls(), (QStringList{"session 5", "quit"}));
        emit fakeComputers().quitAppCompleted(QVariant());
        rest(stage);
        QVERIFY(isOpen(stage, "StreamSegue"));
        QCOMPARE(evaluate(stage, "stackView.currentItem.appName").toString(), QString("Stardew Valley"));
        endStream(stage);
        QCOMPARE(selectedUuid(stage), QString("u-den"));
        QTRY_COMPARE(stage.focused(), tile(stage, 5));
        pcGames().setRunning(5);
        stage.settle();
        QCOMPARE(stage.focused(), tile(stage, 5));
    }

    void quitAlone()
    {
        prefs()->lastPc = "u-den";
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        pcGames().takeCalls();
        stage.click(stage.item("quitButton"));
        stage.settle();
        stage.click(stage.control("Quit game"));
        rest(stage);
        QCOMPARE(pcGames().takeCalls(), QStringList{"quit"});
        emit fakeComputers().quitAppCompleted(QVariant());
        rest(stage);
        QVERIFY(isOpen(stage, "HomePage"));
        QTRY_COMPARE(stage.focused(), tile(stage, 2));
        pcs().setCard("u-den", Model::Online);
        pcGames().setRunning(0);
        stage.settle();
        QCOMPARE(stage.focused(), tile(stage, 2));
    }

    // The answer never comes when the PC is gone
    void pcGoneWhileAGameQuits()
    {
        prefs()->lastPc = "u-den";
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        stage.click(stage.item("quitButton"));
        stage.settle();
        stage.click(stage.control("Quit game"));
        rest(stage);
        pcs().remove("u-shed");
        rest(stage);
        QVERIFY(isOpen(stage, "QuitSegue"));
        pcs().remove("u-den");
        rest(stage);
        QVERIFY(isOpen(stage, "HomePage"));
        QCOMPARE(depth(stage), 1);
        QVERIFY(stage.item("homePage")->hasActiveFocus());
    }

    void settingsAndBack()
    {
        FakeAppModel::s_Start["u-den"] = manyGames(60);
        FakeAppModel::s_StartRunning.clear();
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        chooseCard(stage, "u-den");
        stage.focus(tile(stage, 40));
        stage.settle();
        const qreal y = scrolled(stage);
        // On a tile the Menu key opens its menu. A controller's Start sends Hangup.
        press(stage, Qt::Key_Hangup);
        rest(stage);
        QVERIFY(isOpen(stage, "SettingsPage"));
        const QVariant pc = stage.item("settingsPage")->property("selectedPc");
        QCOMPARE((pc.userType() == qMetaTypeId<QJSValue>() ? pc.value<QJSValue>().toVariant() : pc).toMap().value("uuid").toString(),
                 QString("u-den"));
        QVERIFY(stage.item("testConnection")->isEnabled());
        stage.key(Qt::Key_Escape);
        rest(stage);
        QCOMPARE(stage.focused(), tile(stage, 40));
        QVERIFY(stage.hasRing(tile(stage, 40)));
        QCOMPARE(scrolled(stage), y);
    }

    void languageChange()
    {
        const auto restore = qScopeGuard([] {
            prefs()->language = StreamingPreferences::LANG_EN;
            prefs()->retranslate();
        });
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        chooseCard(stage, "u-den");
        stage.focus(tile(stage, 5));
        pcGames().takeCalls();
        press(stage, Qt::Key_Hangup);
        rest(stage);
        stage.open("app");
        QMetaObject::invokeMethod(stage.item("language"), "chosen", Q_ARG(QVariant, int(StreamingPreferences::LANG_IT)));
        stage.settle();
        stage.key(Qt::Key_Escape);
        rest(stage);
        QVERIFY(isOpen(stage, "HomePage"));
        QCOMPARE(depth(stage), 1);
        QCOMPARE(stage.item("settings")->property("text").toString(), QString("Impostazioni"));
        QCOMPARE(selectedUuid(stage), QString("u-den"));
        QCOMPARE(stage.focused(), tile(stage, 5));
        // Nothing was asked for again, and the page still follows the list
        QCOMPARE(pcGames().takeCalls(), QStringList());
        QCOMPARE(pcs().rowCount(), 3);
        pcs().setCard("u-den", Model::Off);
        stage.settle();
        QVERIFY(stage.item("mascot"));
    }

    void keyboardOnly()
    {
        FakeAppModel::s_StartRunning.clear();
        pcAtStart("u-den", Model::Online);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QCOMPARE(focusedCard(stage), QString("u-attic"));
        QVERIFY(stage.hasRing(stage.focused()));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focusedName(), QString("more"));
        stage.key(Qt::Key_Right);
        QCOMPARE(focusedCard(stage), QString("u-den"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(selectedUuid(stage), QString("u-den"));
        QCOMPARE(focusedCard(stage), QString("u-den"));
        stage.key(Qt::Key_Down);
        QVERIFY(stage.focusedName().startsWith("tile"));
        QQuickItem* game = stage.focused();
        // Its menu
        press(stage, Qt::Key_Menu);
        choose(stage, "Start automatically");
        QCOMPARE(pcGames().takeCalls().last(), "direct " + game->objectName().mid(4));
        QCOMPARE(stage.focused(), game);
        // Up to Settings, and back
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedName(), QString("card"));
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedName(), QString("addConsole"));
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedName(), QString("settings"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("help"));
        stage.key(Qt::Key_Right);
        stage.key(Qt::Key_Return);
        rest(stage);
        QVERIFY(isOpen(stage, "SettingsPage"));
        stage.key(Qt::Key_Escape);
        rest(stage);
        QCOMPARE(stage.focusedName(), QString("settings"));
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedName(), QString("card"));
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        rest(stage);
        QVERIFY(isOpen(stage, "StreamSegue"));
        endStream(stage);
        // Escape asks, and once more goes back
        stage.key(Qt::Key_Escape);
        stage.settle();
        QVERIFY(evaluate(stage, "quitConfirmationDialog.visible").toBool());
        QVERIFY(stage.control("Quit"));
        stage.key(Qt::Key_Escape);
        QTRY_VERIFY(!evaluate(stage, "quitConfirmationDialog.visible").toBool());
        QVERIFY(stage.focusedName().startsWith("tile"));
    }

    void quitIsConfirmed()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QSignalSpy spy(sharedEngine(), &QQmlEngine::quit);
        stage.key(Qt::Key_Escape);
        stage.settle();
        QCOMPARE(spy.count(), 0);
        stage.key(Qt::Key_Return);
        QTRY_COMPARE(spy.count(), 1);
    }

    // A real dialog is open while the card it came from goes: the focus finds another place
    void removedUnderADialog_data()
    {
        QTest::addColumn<QString>("entry");
        QTest::addColumn<bool>("byUser");
        QTest::newRow("details") << "Details" << false;
        QTest::newRow("rename") << "Rename" << false;
        QTest::newRow("remove, meanwhile") << "Remove" << false;
        QTest::newRow("remove, yes") << "Remove" << true;
    }

    void removedUnderADialog()
    {
        QFETCH(QString, entry);
        QFETCH(bool, byUser);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        stage.focus(card(stage, "u-den"));
        press(stage, Qt::Key_Menu);
        choose(stage, entry);
        QVERIFY(!stage.item("homePage")->hasActiveFocus());
        if (byUser) {
            stage.click(stage.control("Remove"));
        } else {
            pcs().remove("u-den");
        }
        stage.settle();
        QTRY_COMPARE(focusedCard(stage), QString("u-shed"));
        QVERIFY(!stage.item("u-den"));
        QCOMPARE(pcs().takeCalls(), byUser ? QStringList{"delete u-den"} : QStringList());
        // Keys work again
        stage.key(Qt::Key_Left);
        QVERIFY(stage.item("homePage")->hasActiveFocus());
    }

    // The app's own SpeedTestDialog
    void realSpeedTest()
    {
        fakeGamepads().setUiNavMode(false);
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QQuickItem* den = card(stage, "u-den");
        stage.focus(den);
        press(stage, Qt::Key_Menu);
        choose(stage, "Test connection");
        QTRY_VERIFY(stage.control("Start"));
        QCOMPARE(fakeGamepads().uiNavMode, 0);
        // Another PC comes in front
        QList<FakePc> more = pcs().pcs();
        more.prepend({"u-aa", "Aa", Model::Online});
        pcs().reset(more);
        stage.settle();
        stage.click(stage.control("Start"));
        QCOMPARE(FakeSpeedTest::s_Started, QStringList{"u-den"});
        stage.key(Qt::Key_Escape);
        QTRY_VERIFY(!stage.control("Close"));
        QTRY_COMPARE(stage.focused(), den);
        QCOMPARE(fakeGamepads().uiNavMode, 0);
        QCOMPARE(depth(stage), 1);
        // Its PC goes
        press(stage, Qt::Key_Menu);
        choose(stage, "Test connection");
        QTRY_VERIFY(stage.control("Start"));
        pcs().remove("u-den");
        QTRY_VERIFY(!stage.control("Start"));
        QTRY_COMPARE(focusedCard(stage), QString("u-shed"));
        QCOMPARE(fakeGamepads().uiNavMode, 0);
    }

    // With what a controller sends: arrows and Return
    void speedTestByController()
    {
        // As in the app, where it is off until someone turns it on
        fakeGamepads().setUiNavMode(false);
        prefs()->autoAdjustBitrate = true;
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QQuickItem* den = card(stage, "u-den");
        stage.focus(den);
        press(stage, Qt::Key_Menu);
        choose(stage, "Test connection");
        const auto isOn = [&](const char* text) {
            stage.settle();
            return stage.focused() && stage.focused() == stage.control(text) && stage.hasRing(stage.focused())
                   && fakeGamepads().uiNavMode == 0;
        };
        QTRY_VERIFY(isOn("Start"));
        stage.key(Qt::Key_Down);
        QVERIFY(isOn("Close"));
        stage.key(Qt::Key_Up);
        QVERIFY(isOn("Start"));

        stage.key(Qt::Key_Return);
        QVERIFY(isOn("Cancel"));
        QCOMPARE(FakeSpeedTest::s_Started, QStringList{"u-den"});
        FakeSpeedTest* test = FakeSpeedTest::s_Last;
        emit test->stepStarted(5000);
        QVERIFY(isOn("Cancel"));
        emit test->stepFinished(5000, 5000, 0, 0.4);
        emit test->stepStarted(80000);
        emit test->stepFinished(80000, 61500, 21.3, 4);
        test->finish(12, 40000);
        QVERIFY(isOn("Use 40 Mbps"));
        stage.key(Qt::Key_Left);
        QVERIFY(isOn("Test again"));
        stage.key(Qt::Key_Right);
        QVERIFY(isOn("Use 40 Mbps"));
        stage.key(Qt::Key_Down);
        QVERIFY(isOn("Close"));
        stage.key(Qt::Key_Up);
        stage.key(Qt::Key_Right);
        QVERIFY(isOn("Use 40 Mbps"));

        // Not at once: it could be meant for Cancel
        const QObject* tooEarly = dialog(stage, "tooEarly");
        QVERIFY(tooEarly);
        QTRY_VERIFY(!tooEarly->property("running").toBool());
        stage.key(Qt::Key_Return);
        QTRY_VERIFY(!stage.control("Close"));
        QTRY_COMPARE(stage.focused(), den);
        QCOMPARE(prefs()->bitrateKbps, 40000);
        QCOMPARE(fakeGamepads().uiNavMode, 0);
        QCOMPARE(depth(stage), 1);
    }

    // A PC says its own name and those of its games, so they are no markup in the older pages, either
    void namesAreNoMarkup()
    {
        const QString name = "<u>Den</u>";
        for (FakePc& pc : Model::s_Start) {
            pc.name = pc.uuid == "u-den" ? name : pc.name;
        }
        FakeAppModel::s_Start["u-attic"] = {{1, name}};
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        // How many texts have the name
        const auto plain = [&] {
            int count = 0;
            for (QQuickItem* item : allItems(stage.window->contentItem())) {
                if (item->inherits("QQuickText") && item->isVisible() && item->property("text").toString().contains(name)) {
                    count++;
                    // Text.PlainText
                    if (item->property("textFormat").toInt() != 0) {
                        qWarning() << "Markup:" << item->property("text").toString();
                    }
                }
            }
            return count;
        };
        stage.focus(card(stage, "u-den"));
        press(stage, Qt::Key_Menu);
        choose(stage, "Test connection");
        QTRY_VERIFY(stage.control("Start"));
        QVERIFY(plain() >= 2);
        stage.key(Qt::Key_Escape);
        QTRY_VERIFY(!stage.control("Start"));

        evaluate(stage, "streamSegueErrorDialog.text = 'It is <u>Den</u>'; streamSegueErrorDialog.open()");
        QTRY_VERIFY(stage.control("OK"));
        QVERIFY(plain() >= 1);
        stage.key(Qt::Key_Escape);
        QTRY_VERIFY(!stage.control("OK"));

        chooseCard(stage, "u-attic");
        stage.click(tile(stage, 1));
        rest(stage);
        QVERIFY(isOpen(stage, "StreamSegue"));
        QVERIFY(plain() >= 1);
        QTRY_COMPARE(pcGames().session->started, 1);
        emit pcGames().session->quitStarting();
        rest(stage);
        QVERIFY(isOpen(stage, "QuitSegue"));
        QVERIFY(plain() >= 1);
        emit fakeComputers().quitAppCompleted(QVariant());
        rest(stage);
    }

    // A PC added by its address when there was none: its card has the focus when the dialog is gone
    void addsTheFirstOne()
    {
        Model::s_Start.clear();
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("address"));
        stage.focused()->setProperty("text", "10.0.0.7");
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(fakeComputers().calls.last(), QString("add 10.0.0.7"));
        pcs().reset({{"u-new", "New", Model::NotPaired}});
        stage.settle();
        QVERIFY(!stage.item("homePage")->hasActiveFocus());
        emit fakeComputers().computerAddCompleted(true, false);
        QTRY_COMPARE(focusedCard(stage), QString("u-new"));
    }

    void newShortcut()
    {
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QObject* add = dialog(stage, "addDialog");
        QTest::keySequence(stage.window, QKeySequence::New);
        QVERIFY(isVisible(add));
        stage.settle();
        stage.key(Qt::Key_Escape);
        QTRY_VERIFY(!isVisible(add));
        // Not over a stream
        stage.click(tile(stage, 1));
        rest(stage);
        QTest::keySequence(stage.window, QKeySequence::New);
        QVERIFY(!isVisible(add));
    }

    void updateShown()
    {
        QDesktopServices::setUrlHandler("https", this, "openUrl");
        const auto restore = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
        m_Urls.clear();
        Stage stage(mainQml());
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QVERIFY(!stage.item("update")->isVisible());
        stage.click(stage.item("help"));
        QCOMPARE(m_Urls, QStringList{"https://github.com/vefilippo/opossum-play-desktop/blob/publish/docs/help.md"});
        m_Urls.clear();

        // While Settings is open
        stage.click(stage.item("settings"));
        rest(stage);
        emit FakeUpdateChecker::s_Last->onUpdateAvailable("0.9.1", "https://example.com/0.9.1");
        stage.key(Qt::Key_Escape);
        rest(stage);
        QVERIFY(stage.item("update")->isVisible());
        QCOMPARE(stage.item("update")->property("text").toString(), QString("Version 0.9.1 is available"));
        stage.click(stage.item("update"));
        QCOMPARE(m_Urls, QStringList{"https://example.com/0.9.1"});
    }

public:
    Q_INVOKABLE void openUrl(const QUrl& url) { m_Urls += url.toString(); }

private:
    QStringList m_Urls;
};

SETTINGS_TEST_MAIN(TestHome)
#include "tst_home.moc"
