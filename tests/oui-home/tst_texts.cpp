#include "hometest.h"

#include <QTranslator>

#include "detailstext.h"
#include "longerlanguage.h"
#include "nothingcut.h"

// Whether all texts of the home screen, its menus and its dialogs fit a window of 1280x600: in English, in
// Italian and in a language 30 % longer. tst_texts of oui-settings tests that none is missing in Italian.

using Model = FakeComputerModel;
using Prefs = StreamingPreferences;

class TestTexts : public HomeTest
{
    Q_OBJECT

    Longer m_Longer;
    inline static bool s_Retranslated = false;

    static constexpr const char* PcName = "DESKTOP-4F7Q2LK";
    static constexpr const char* LongGame = "Star Courier: The Long Way Home";

    static void retranslate(Prefs::Language language)
    {
        prefs()->language = language;
        QVERIFY(prefs()->retranslate());
    }

    // "en", "it" or "longer"
    void speak(const QString& language)
    {
        s_Retranslated = true;
        retranslate(language == "it" ? Prefs::LANG_IT : Prefs::LANG_EN);
        if (language == "longer") {
            QCoreApplication::installTranslator(&m_Longer);
            sharedEngine()->retranslate();
        }
    }

    static void addRows(const QStringList& cases)
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("what");
        for (const char* language : {"en", "it", "longer"}) {
            for (const QString& what : cases) {
                QTest::addRow("%s-%s", language, qPrintable(what)) << language << what;
            }
        }
    }

    // The PC that is selected, which runs a game, and two others
    static void setPcs(const FakePc& selected = {"u-1", PcName, Model::Running, LongGame})
    {
        Model::s_Start = {selected, {"u-2", "PC del salotto", Model::NotPaired}, {"u-3", "Ufficio", Model::Off}};
        const QList<QPair<QString, QColor>> games = {{LongGame, "#5A40B8"}, {"Desktop", "#7A4A12"}, {"Steam Big Picture", "#23507A"},
                                                     {"Hollow Lantern", "#8E3350"}, {"Kart Rally Deluxe", "#76702A"}};
        QList<FakeGame> list;
        for (int i = 0; i < games.size(); i++) {
            list += {i + 1, games[i].first, i == 3, i == 4, coverFile(QString("text%1").arg(i), {600, 800}, games[i].second)};
        }
        FakeAppModel::s_Start = {{"u-1", list}, {"u-3", list}};
        FakeAppModel::s_StartRunning.clear();
        if (selected.card == Model::Running) {
            FakeAppModel::s_StartRunning["u-1"] = selected.runningGame.isEmpty() ? 99 : 1;
        }
        prefs()->lastPc = "u-1";
    }

    static Stage::Qml page() { return homeQml("HomePage { anchors.fill: parent; focus: true; updateVersion: '0.9.1' }"); }

    static FakeComputerModel& pcs() { return *Model::s_Last; }
    static QObject* part(const Stage& stage, const char* name) { return stage.item("homePage")->findChild<QObject*>(name); }

    // A function of ConsoleDialogs
    static void call(const Stage& stage, const char* function, const QString& uuid = QString())
    {
        QObject* dialogs = part(stage, "consoleDialogs");
        QVERIFY(uuid.isEmpty() ? QMetaObject::invokeMethod(dialogs, function)
                               : QMetaObject::invokeMethod(dialogs, function, Q_ARG(QVariant, uuid)));
    }

    static bool isOpen(const Stage& stage, const char* dialog) { return part(stage, dialog)->property("visible").toBool(); }

    static void openMenu(Stage& stage, QQuickItem* control)
    {
        QVERIFY(control);
        QTest::mouseClick(stage.window, Qt::RightButton, Qt::NoModifier, Stage::rect(control).center().toPoint());
    }

    static void waitForCovers(const Stage& stage)
    {
        // They are read by another thread
        QTRY_VERIFY(stage.item("cover", stage.item("game3")) && stage.item("cover", stage.item("game3"))->isVisible());
    }

    static void verifyFits(Stage& stage, const QString& picture, bool popupOpen)
    {
        stage.savePicture(picture);
        QQuickItem* window = stage.window->contentItem();
        verifyNothingCut(window);
        const QList<QQuickItem*> layers = window->childItems();
        int pages = 0;
        for (QQuickItem* layer : layers) {
            if (!layer->inherits("QQuickOverlay")) {
                // The buttons of a card lie on it
                verifyApart(layer, 10, {"card"});
                pages++;
                continue;
            }
            const QList<QQuickItem*> popups = layer->childItems();
            for (QQuickItem* popup : popups) {
                if (popup->isVisible() && popup->inherits("QQuickPopupItem")) {
                    // Where the focus waits, over the title
                    verifyApart(popup, 2, {"restingPlace"});
                    // Inside the window
                    QVERIFY(QRectF(0, 0, stage.window->width(), stage.window->height()).contains(Stage::rect(popup)));
                    pages++;
                }
            }
        }
        QCOMPARE(pages, popupOpen ? 2 : 1);
    }

    static QString translated(const char* context, const char* english) { return QCoreApplication::translate(context, english); }

    struct Text { const char* context; const char* english; };

    // The errors that the app gives the pairing dialog
    static QHash<QString, Text> pairingErrors()
    {
        return {
            {"error-no-answer", {"ComputerManager", "The PC didn't answer. Check that it's on and connected to the network, then try again."}},
            {"error-other", {"ComputerManager", "Pairing didn't work. Try again."}},
            {"error-wrong-pin", {"PendingPairingTask", "The PIN entered on the PC didn't match. Try again."}},
            {"error-game-runs", {"PendingPairingTask", "Pairing doesn't work while a game is still running on the PC. Quit it or restart the PC, then try again."}},
            {"error-busy", {"PendingPairingTask", "The PC is busy with another pairing. Wait a moment, then try again."}},
            {"error-otp-refused", {"PendingOTPPairingTask", "The PC didn't accept the PIN or passphrase. Get a new one-time password from Apollo and try again."}},
            {"error-otp-inactive", {"PendingOTPPairingTask", "No one-time password is active on the PC. Get a new one from Apollo and try again."}},
            {"error-otp-unavailable", {"PendingOTPPairingTask", "The PC can't pair with a one-time password right now. Check that Apollo is running on it, then try again."}}};
    }

private slots:
    void cleanup()
    {
        QCoreApplication::removeTranslator(&m_Longer);
        if (s_Retranslated) {
            retranslate(Prefs::LANG_EN);
            s_Retranslated = false;
        }
        HomeTest::cleanup();
    }

    // As in the web version's it.ts
    void wordsOfTheWebVersion()
    {
        setPcs({"u-1", PcName, Model::Off});
        Model::s_Start[0].wakeable = false;
        Model::s_Start += {"u-4", "Soffitta", Model::Running};
        speak("it");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto shows = [&](const QString& words) {
            return stage.find([&](QQuickItem* item) { return item->isVisible() && item->inherits("QQuickText") && item->property("text") == words; }) != nullptr;
        };
        for (const char* words : {"Le tue console", "Impostazioni", "Niente rete: faccio il morto.", "Accendi il PC per giocare.",
                                  "Non ancora associata. Selezionala per associarla.", "Online · c'è un gioco aperto", "Su DESKTOP-4F7Q2LK"}) {
            QVERIFY2(shows(QString::fromUtf8(words)), words);
        }
        QCOMPARE(stage.item("addConsole")->property("text").toString(), QString("+ Aggiungi una console"));
    }

    void pageFits_data()
    {
        addRows({"running", "unknown-game", "online", "hidden-too", "no-games", "waiting", "waited-long", "off", "waking", "off-no-wake",
                 "not-paired", "unsupported", "checking", "none-selected", "empty", "empty-no-search"});
    }

    void pageFits()
    {
        QFETCH(QString, language);
        QFETCH(QString, what);
        const QHash<QString, int> cards = {{"running", Model::Running}, {"unknown-game", Model::Running}, {"off", Model::Off},
            {"waking", Model::Off}, {"off-no-wake", Model::Off}, {"not-paired", Model::NotPaired},
            {"unsupported", Model::Unsupported}, {"checking", Model::Checking}};
        const int card = cards.value(what, Model::Online);
        FakePc pc{"u-1", PcName, card, what == "running" ? LongGame : ""};
        pc.wakeable = what != "off-no-wake";
        pc.waking = what == "waking";
        setPcs(pc);
        const bool waits = what == "waiting" || what == "waited-long";
        if (waits) {
            FakeAppModel::s_Start.remove("u-1");
        } else if (what == "no-games") {
            FakeAppModel::s_Start["u-1"] = {{1, "Desktop", true}};
        } else if (what.startsWith("empty")) {
            Model::s_Start.clear();
            prefs()->enableMdns = what == "empty";
        } else if (what == "none-selected") {
            // None is on, and none was ever chosen
            Model::s_Start[0].card = Model::s_Start[1].card = Model::Off;
            prefs()->lastPc.clear();
        }
        speak(language);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        if (what == "waited-long") {
            stage.item("games")->setProperty("patience", 1);
            QTRY_VERIFY(stage.item("games")->property("waitedLong").toBool());
        }
        if (what == "hidden-too") {
            QVERIFY(QMetaObject::invokeMethod(stage.item("homePage"), "act", Q_ARG(QVariant, "u-1"), Q_ARG(QVariant, "showAll")));
        }
        QCOMPARE(stage.item("hint") && stage.item("hint")->isVisible(), what == "none-selected");
        const bool showsGames = (card == Model::Online || card == Model::Running) && !waits && what != "no-games" && what != "none-selected" && !what.startsWith("empty");
        QCOMPARE(stage.item("game3") && stage.item("game3")->isVisible(), showsGames);
        if (showsGames) {
            waitForCovers(stage);
        }
        verifyFits(stage, language + "-page-" + what, false);
    }

    void menusFit_data()
    {
        addRows({"online", "not-paired", "off", "game-running", "game", "game-hidden"});
    }

    void menusFit()
    {
        QFETCH(QString, language);
        QFETCH(QString, what);
        setPcs();
        speak(language);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        waitForCovers(stage);
        const auto card = [&](const char* uuid) { return stage.item("card", stage.item(uuid)); };
        if (what == "game-hidden") {
            QVERIFY(QMetaObject::invokeMethod(stage.item("homePage"), "act", Q_ARG(QVariant, "u-1"), Q_ARG(QVariant, "showAll")));
            stage.settle();
        }
        openMenu(stage, what == "online" ? card("u-1") : what == "not-paired" ? card("u-2") : what == "off" ? card("u-3")
                        : stage.item(what == "game-running" ? "tile1" : what == "game" ? "tile2" : "tile4"));
        stage.settle();
        QVERIFY(stage.item("menuList"));
        verifyFits(stage, language + "-menu-" + what, true);
    }

    void resultsFit_data()
    {
        addRows({"before", "running", "results", "failed"});
    }

    // The speed test
    void resultsFit()
    {
        QFETCH(QString, language);
        QFETCH(QString, what);
        setPcs();
        speak(language);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        waitForCovers(stage);
        call(stage, "speedTest", "u-1");
        stage.settle();
        if (what != "before") {
            stage.key(Qt::Key_Return);
            FakeSpeedTest* test = FakeSpeedTest::s_Last;
            QVERIFY(test->property("running").toBool());
            const int last = what == "running" ? 40000 : 80000;
            for (int bitrate = 5000; bitrate <= last; bitrate *= 2) {
                emit test->stepStarted(bitrate);
                if (what != "running" || bitrate < last) {
                    emit test->stepFinished(bitrate, bitrate * 0.8765, bitrate > 20000 ? 12.3 : 0.4, 10.5);
                }
            }
            if (what == "results") {
                // The longer of the two outcomes
                test->finish(123, 0);
                stage.settle();
                verifyFits(stage, language + "-speedtest-lost", true);
                stage.key(Qt::Key_Return);
                for (int bitrate = 5000; bitrate <= last; bitrate *= 2) {
                    emit test->stepFinished(bitrate, bitrate * 0.8765, 12.3, 10.5);
                }
                test->finish(123, 12500);
            } else if (what == "failed") {
                test->fail(translated("SpeedTestClient", "Apollo answered, but its speed test port %1 can't be reached. "
                                                         "Check that the router forwards TCP and UDP %1 to the host.").arg(47989));
            }
        }
        stage.settle();
        verifyFits(stage, language + "-speedtest-" + what, true);
        // All of it can be seen without scrolling
        QQuickItem* scroller = stage.focused();
        while (scroller && !scroller->inherits("QQuickFlickable")) {
            scroller = scroller->parentItem();
        }
        QVERIFY(scroller);
        QVERIFY(scroller->property("contentHeight").toReal() <= scroller->height() + 1);
    }

    void dialogsFit_data()
    {
        QStringList cases = {"pin", "otp", "otp-busy", "add", "add-busy", "add-failed", "add-blocked", "ports", "ports-unknown", "ports-free",
                             "ports-blocked", "rename", "remove", "details", "unsupported", "quit", "quit-unknown", "quit-and-play", "leave"};
        QStringList errors = pairingErrors().keys();
        errors.sort();
        addRows(cases + errors);
    }

    void dialogsFit()
    {
        QFETCH(QString, language);
        QFETCH(QString, what);
        setPcs({"u-1", PcName, Model::Running, what == "quit-unknown" ? "" : LongGame});
        Model::s_Start[1].name = "DESKTOP-9K3M7TX";
        speak(language);
        Model::s_Start[0].details = DetailsText::details(PcName);
        // The question before the app closes is in main.qml, which makes a window of its own
        Stage stage(homeQml("HomePage { anchors.fill: parent; focus: true; updateVersion: '0.9.1' }\n"
                            "KitDialog { id: leaveDialog; objectName: 'leaveDialog'; title: qsTranslate('main', 'Quit Opossum Play?')\n"
                            "acceptText: qsTranslate('main', 'Quit'); rejectText: qsTranslate('main', 'Cancel') }\n"
                            "function leave() { leaveDialog.open() }"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        waitForCovers(stage);
        const char* opened = "errorDialog";
        if (what == "pin") {
            call(stage, "pairWithPin", "u-2");
            opened = "pinDialog";
        } else if (what == "otp" || what == "otp-busy") {
            call(stage, "pairWithOtp", "u-2");
            opened = "otpDialog";
            if (what == "otp-busy") {
                stage.settle();
                stage.item("otpPin")->setProperty("text", "1234");
                QMetaObject::invokeMethod(part(stage, "otpDialog"), "accept");
                opened = "otpBusyDialog";
            }
        } else if (what.startsWith("add")) {
            call(stage, "add");
            opened = "addDialog";
            if (what != "add") {
                stage.settle();
                stage.item("address")->setProperty("text", "[2001:db8:85a3::8a2e:370:7334]:47989");
                QMetaObject::invokeMethod(part(stage, "addDialog"), "accept");
                opened = "addBusyDialog";
            }
            if (what == "add-failed" || what == "add-blocked") {
                emit fakeComputers().computerAddCompleted(false, what == "add-blocked");
                opened = "errorDialog";
            }
        } else if (what.startsWith("ports")) {
            call(stage, "checkPorts");
            opened = "portsDialog";
            if (what != "ports") {
                const int result = what == "ports-unknown" ? -1 : what == "ports-free" ? 0 : 3;
                emit pcs().connectionTestCompleted(result, result > 0 ? "TCP 47984\nTCP 47989\nUDP 47998" : "");
                opened = "portsResultDialog";
            }
        } else if (what == "rename" || what == "remove" || what == "details") {
            call(stage, qPrintable(what), "u-1");
            opened = what == "rename" ? "renameDialog" : what == "remove" ? "removeDialog" : "detailsDialog";
        } else if (what == "unsupported") {
            call(stage, "explainUnsupported", "u-1");
        } else if (what == "leave") {
            QMetaObject::invokeMethod(stage.host, "leave");
            opened = nullptr;
        } else if (what.startsWith("quit")) {
            if (what == "quit-and-play") {
                stage.click(stage.item("tile3"));
            } else {
                stage.click(stage.item("quitButton"));
            }
            opened = nullptr;
        } else {
            const Text error = pairingErrors().value(what);
            const QString words = translated(error.context, error.english);
            // Also when the text has changed in the app
            QCOMPARE(words == error.english, language == "en");
            call(stage, "pairWithPin", "u-2");
            pcs().finishPairing("u-2", words);
        }
        stage.settle();
        if (opened) {
            QVERIFY2(isOpen(stage, opened), opened);
        }
        verifyFits(stage, language + "-dialog-" + what, true);
        if (what == "details") {
            // The rest of it
            QQuickItem* scroller = stage.item("detailsText");
            while (scroller && !scroller->inherits("QQuickFlickable")) {
                scroller = scroller->parentItem();
            }
            QVERIFY(scroller);
            const qreal end = scroller->property("contentHeight").toReal() - scroller->height();
            QVERIFY(end > 0);
            scroller->setProperty("contentY", end);
            verifyFits(stage, language + "-dialog-details-end", true);
        }
    }
};

SETTINGS_TEST_MAIN(TestTexts)
#include "tst_texts.moc"
