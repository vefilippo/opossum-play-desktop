#include "hometest.h"
#include "nothingcut.h"

// The home screen by itself, drawn as on a real screen: how it looks, and that it stays where it is while
// PCs and games come and go. tst_home tests it in the app's window.

using Model = FakeComputerModel;

class TestPage : public HomeTest
{
    Q_OBJECT

    static Stage::Qml page(const QByteArray& more = QByteArray())
    {
        return homeQml("HomePage { anchors.fill: parent; focus: true; " + more + " }");
    }

    static FakeComputerModel& pcs() { return *FakeComputerModel::s_Last; }
    static FakeAppModel& pcGames() { return *FakeAppModel::s_Last; }

    static QQuickItem* card(const Stage& stage, const QString& uuid) { return stage.item("card", stage.item(uuid)); }
    static QQuickItem* tile(const Stage& stage, int appId) { return stage.item(QString("tile%1").arg(appId)); }
    static qreal scrolled(const Stage& stage) { return stage.item("scroller")->property("contentY").toReal(); }
    static qreal top(const QQuickItem* item) { return Stage::rect(item).top(); }

    static void scrollTo(Stage& stage, qreal y)
    {
        stage.item("scroller")->setProperty("contentY", y);
        stage.settle();
        QCOMPARE(scrolled(stage), y);
    }

    static QList<FakeGame> manyGames(int count)
    {
        QList<FakeGame> games;
        for (int i = 1; i <= count; i++) {
            games += {i, QString("Game %1").arg(i, 3, 10, QChar('0'))};
        }
        return games;
    }

    // As in home.png
    static void setMockup()
    {
        Model::s_Start = {{"u-living", "Living-room PC", Model::Running, "Star Courier"},
                          {"u-vm", "Game VM", Model::Online},
                          {"u-office", "Office PC", Model::Off}};
        const QList<QPair<QString, QColor>> games = {
            {"Star Courier", "#5A40B8"}, {"Desktop", "#7A4A12"}, {"Steam Big Picture", "#23507A"},
            {"Hollow Lantern", "#8E3350"}, {"Kart Rally Deluxe", "#76702A"}, {"Puzzle Garden", "#8E5F40"},
            {"Tin Orchard", "#2E6B4F"}, {"Night Ferry", "#3B4A8A"}};
        QList<FakeGame> list;
        for (int i = 0; i < games.size(); i++) {
            list += {i + 1, games[i].first, false, false, coverFile(QString("page%1").arg(i), {600, 800}, games[i].second)};
        }
        FakeAppModel::s_Start = {{"u-living", list}, {"u-vm", list.mid(1, 3)}, {"u-office", list.mid(1, 2)}};
        FakeAppModel::s_StartRunning = {{"u-living", 1}};
    }

    // Texts and controls don't lie over each other, unless one is inside the other
    static void verifyNoOverlap(Stage& stage)
    {
        QList<QQuickItem*> found;
        const std::function<void(QQuickItem*)> collect = [&](QQuickItem* item) {
            if (!item->isVisible()) {
                return;
            }
            // What lies under Wake on purpose has no focus
            if (item->activeFocusOnTab() || (item->inherits("QQuickText") && !item->property("text").toString().isEmpty())) {
                found += item;
            }
            for (QQuickItem* child : item->childItems()) {
                collect(child);
            }
        };
        const auto inside = [](QQuickItem* item, const QQuickItem* root) {
            for (; item; item = item->parentItem()) {
                if (item == root) {
                    return true;
                }
            }
            return false;
        };
        // The page scrolls under the header
        for (const char* part : {"header", "scroller"}) {
            found.clear();
            collect(stage.item(part));
            QVERIFY(found.size() > 1);
            for (QQuickItem* a : found) {
                for (QQuickItem* b : found) {
                    // The buttons on a card lie beside its words
                    const bool onCard = a->objectName() == "card" || b->objectName() == "card";
                    if (a == b || inside(a, b) || inside(b, a) || onCard) {
                        continue;
                    }
                    const QRectF both = Stage::rect(a) & Stage::rect(b);
                    QVERIFY2(both.width() <= 1 || both.height() <= 1,
                             qPrintable(a->property("text").toString() + " over " + b->property("text").toString()));
                }
            }
        }
    }

    static void speak(StreamingPreferences::Language language)
    {
        prefs()->language = language;
        QVERIFY(prefs()->retranslate());
    }

    // Not the English that shows when a translation is missing
    static void verifySpeaks(Stage& stage, bool italian)
    {
        QCOMPARE(stage.item("settings")->property("text").toString(), QString(italian ? "Impostazioni" : "Settings"));
        QCOMPARE(stage.item("addConsole")->property("text").toString(), QString(italian ? "+ Aggiungi una console" : "+ Add a console"));
    }

private slots:
    void cleanup()
    {
        if (prefs()->language != StreamingPreferences::LANG_EN) {
            speak(StreamingPreferences::LANG_EN);
        }
        HomeTest::cleanup();
    }

    void header()
    {
        setMockup();
        Stage stage(page("onSettingsRequested: window.log += 'settings '; onHelpRequested: window.log += 'help '"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(top(stage.item("scroller")), 66.0);
        QVERIFY(!stage.item("update")->isVisible());
        stage.click(stage.item("settings"));
        stage.click(stage.item("help"));
        QCOMPARE(stage.takeLog(), QString("settings help "));
        // It stays when the page scrolls
        const qreal before = top(stage.item("settings"));
        scrollTo(stage, 100);
        QCOMPARE(top(stage.item("settings")), before);
    }

    void noBrowser()
    {
        fakeSystem().hasBrowser = false;
        Stage stage(page("updateVersion: '9.9'"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(!stage.item("help")->isVisible());
        QVERIFY(!stage.item("update")->isVisible());
    }

    void emptyHome_data()
    {
        QTest::addColumn<bool>("search");
        QTest::newRow("search on") << true;
        QTest::newRow("search off") << false;
    }

    void emptyHome()
    {
        QFETCH(bool, search);
        prefs()->enableMdns = search;
        Model::s_Start.clear();
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto text = [&](const QString& words) {
            QQuickItem* item = stage.find([&](QQuickItem* item) { return item->property("text").toString() == words; });
            return item && item->isVisible();
        };
        QVERIFY(text("No consoles yet. Add your PC to start playing."));
        QCOMPARE(text("Looking on your network…"), search);
        QCOMPARE(stage.focusedName(), QString("addConsole"));
        verifyNothingCut(stage.window->contentItem());
        stage.savePicture(search ? "empty" : "empty-searchOff");

        // The first PC takes its place, and the focus
        pcs().reset({{"u-attic", "Attic", Model::Online}});
        stage.settle();
        QVERIFY(!text("No consoles yet. Add your PC to start playing."));
        QCOMPARE(stage.focused(), card(stage, "u-attic"));
        QVERIFY(tile(stage, 1)->isVisible());
        // And back
        pcs().remove("u-attic");
        stage.settle();
        QVERIFY(text("No consoles yet. Add your PC to start playing."));
        QCOMPARE(stage.focusedName(), QString("addConsole"));
        pcs().reset(Model::somePcs());
        stage.settle();
        QCOMPARE(stage.focused(), card(stage, "u-attic"));
    }

    // PCs that come back don't take the focus from the header
    void backWhileInTheHeader()
    {
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("settings"));
        pcs().reset({});
        stage.settle();
        pcs().reset(Model::somePcs());
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("settings"));
    }

    // Nothing is known at the start; the first one that answers is selected and has the focus
    void selectedLater()
    {
        Model::s_Start = {{"u-attic", "Attic", Model::Checking}, {"u-den", "Den", Model::Checking}};
        for (bool moved : {false, true}) {
            Stage stage(page());
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QCOMPARE(stage.focused(), card(stage, "u-attic"));
            if (moved) {
                stage.key(Qt::Key_Up);
            }
            pcs().setCard("u-den", Model::Online);
            stage.settle();
            QCOMPARE(stage.item("consoles")->property("selectedUuid").toString(), QString("u-den"));
            QCOMPARE(stage.focused(), moved ? stage.item("addConsole") : card(stage, "u-den"));
            QCOMPARE(QSettings().contains("lastpc"), false);
        }
    }

    // Choosing a PC stores only that: another Pheme that runs can have changed other settings
    void choosingStoresOneKey()
    {
        prefs()->save();
        QSettings().sync();
        QFile file(QSettings().fileName());
        // As that one leaves the file
        const auto change = [&](const QByteArray& from, const QByteArray& to) {
            QVERIFY(file.open(QIODevice::ReadWrite));
            QByteArray text = file.readAll();
            QVERIFY2(text.contains(from), text);
            file.resize(0);
            file.seek(0);
            file.write(text.replace(from, to));
            // Each time another one, so that QSettings sees it
            static int hours = 0;
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-3600 * ++hours), QFileDevice::FileModificationTime));
            file.close();
        };
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        change("fps=60", "fps=90");
        stage.click(card(stage, "u-den"));
        stage.settle();
        QCOMPARE(QSettings().value("fps").toInt(), 90);
        QCOMPARE(QSettings().value("lastpc").toString(), QString("u-den"));

        // The one that is chosen already
        change("fps=90", "fps=120");
        const QDateTime written = QFileInfo(file.fileName()).lastModified();
        stage.click(card(stage, "u-den"));
        stage.settle();
        QCOMPARE(QFileInfo(file.fileName()).lastModified(), written);
    }

    // Up and down between the cards, the games and the header, from every column
    void arrows()
    {
        setMockup();
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto go = [&](Qt::Key key) { stage.key(key); return stage.focused(); };
        for (int id : pcGames().appIds().mid(0, 6)) {
            stage.focus(tile(stage, id));
            QCOMPARE(go(Qt::Key_Up)->objectName(), QString("quitButton"));
            QCOMPARE(go(Qt::Key_Up)->objectName(), QString("card"));
        }
        // Without a game that runs there is nothing between them
        pcGames().setRunning(0);
        pcs().setCard("u-living", Model::Online);
        stage.settle();
        for (int id : pcGames().appIds().mid(0, 6)) {
            stage.focus(tile(stage, id));
            QCOMPARE(go(Qt::Key_Up)->objectName(), QString("card"));
            QVERIFY(go(Qt::Key_Down)->objectName().startsWith("tile"));
        }
        pcGames().setRunning(1);
        pcs().setCard("u-living", Model::Running, "Star Courier");
        stage.settle();
        // Down doesn't stop at "Quit", from the card nor from the buttons on it
        for (const char* uuid : {"u-living", "u-vm", "u-office"}) {
            for (const char* part : {"card", "more"}) {
                stage.focus(stage.item(part, stage.item(uuid)));
                QVERIFY(go(Qt::Key_Down)->objectName().startsWith("tile"));
            }
        }
        stage.focus(card(stage, "u-office"));
        QCOMPARE(go(Qt::Key_Up)->objectName(), QString("addConsole"));
        QCOMPARE(go(Qt::Key_Up)->objectName(), QString("settings"));
        QCOMPARE(go(Qt::Key_Down)->objectName(), QString("addConsole"));
        QCOMPARE(go(Qt::Key_Down)->objectName(), QString("card"));

        // A PC that is off
        stage.click(card(stage, "u-office"));
        stage.settle();
        stage.focus(card(stage, "u-living"));
        QCOMPARE(go(Qt::Key_Down)->objectName(), QString("wakeButton"));
        QCOMPARE(go(Qt::Key_Up)->objectName(), QString("card"));
    }

    // A second press on Wake does nothing to another PC, and the focus goes on to the games
    void wakeTwice()
    {
        for (const char* uuid : {"u-attic", "u-shed"}) {
            Model::s_Start = {{"u-attic", "Attic", Model::Off}, {"u-den", "Den", Model::Online}, {"u-shed", "Shed", Model::Off}};
            FakeAppModel::s_Start["u-shed"] = manyGames(3);
            prefs()->lastPc = uuid;
            Stage stage(page());
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            const auto selectedUuid = [&] { return stage.item("consoles")->property("selectedUuid").toString(); };
            QCOMPARE(selectedUuid(), QString(uuid));
            stage.key(Qt::Key_Down);
            QCOMPARE(stage.focusedName(), QString("wakeButton"));
            stage.key(Qt::Key_Return);
            stage.settle();
            stage.key(Qt::Key_Return);
            stage.settle();
            QCOMPARE(pcs().takeCalls(), QStringList{QString("wake %1").arg(uuid)});
            QCOMPARE(selectedUuid(), QString(uuid));
            pcs().setCard(uuid, Model::Online);
            stage.settle();
            QCOMPARE(selectedUuid(), QString(uuid));
            QVERIFY2(stage.focusedName().startsWith("tile"), qPrintable(stage.focusedName()));
            QCOMPARE(pcs().takeCalls(), QStringList());

            // Another change, with the focus on a game: the selected PC's own card gets it, not the middle one
            pcs().setCard(uuid, Model::Checking);
            stage.settle();
            QCOMPARE(stage.focused(), card(stage, uuid));
        }
    }

    // No PC was ever chosen and none is on
    void noneSelected()
    {
        Model::s_Start = {{"u-attic", "Attic", Model::Off}, {"u-den", "Den", Model::Off}};
        prefs()->lastPc.clear();
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* hint = stage.item("hint");
        const auto shown = [&] { return stage.settle(), hint->isVisible(); };
        QVERIFY(shown());
        QCOMPARE(hint->property("text").toString(), QString("Choose a console to see its games."));
        QVERIFY(!stage.item("mascot"));
        QVERIFY(Stage::rect(hint).top() > Stage::rect(card(stage, "u-den")).bottom());
        QVERIFY(Stage::rect(hint).bottom() < stage.window->height());
        stage.savePicture("none-selected");
        // Chosen by the user
        stage.click(card(stage, "u-den"));
        QVERIFY(!shown());
        // By the app
        prefs()->lastPc.clear();
        pcs().reset({{"u-shed", "Shed", Model::Off}});
        QVERIFY(shown());
        pcs().setCard("u-shed", Model::Online);
        QVERIFY(!shown());
        // Nor on the empty page
        pcs().reset({});
        QVERIFY(!shown());
    }

    // The PC goes off and comes back: the page is where it was
    void pcComesBack_data()
    {
        QTest::addColumn<int>("focus"); // 0: the card, else a game
        QTest::addColumn<qreal>("y");
        QTest::addColumn<bool>("scrolls");
        QTest::newRow("top") << 0 << 0.0 << false;
        QTest::newRow("scrolled") << 0 << 900.0 << false;
        QTest::newRow("at a game") << 40 << -1.0 << false;
        QTest::newRow("scrolled meanwhile") << 0 << 900.0 << true;
    }

    void pcComesBack()
    {
        QFETCH(int, focus);
        QFETCH(qreal, y);
        QFETCH(bool, scrolls);
        FakeAppModel::s_Start["u-attic"] = manyGames(60);
        // Without its games the page still scrolls a little
        for (int i = 0; i < 6; i++) {
            Model::s_Start += {QString("u-x%1").arg(i), QString("X %1").arg(i, 2, 10, QChar('0')), Model::Off};
        }
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* focused = focus ? tile(stage, focus) : card(stage, "u-attic");
        stage.focus(focused);
        stage.settle();
        if (y >= 0) {
            scrollTo(stage, y);
        }
        const qreal before = scrolled(stage);
        const qreal onScreen = top(focused);
        pcs().setCard("u-attic", Model::Off);
        stage.settle();
        // What is said about it can be seen
        QVERIFY(top(stage.item("mascot")) < stage.window->height());
        if (scrolls) {
            scrollTo(stage, 50);
        }
        pcs().setCard("u-attic", Model::Online);
        stage.settle();
        QTRY_COMPARE(scrolled(stage), scrolls ? 50.0 : before);
        QCOMPARE(stage.focused(), focused);
        if (!scrolls) {
            QCOMPARE(top(focused), onScreen);
        }
        QCOMPARE(stage.item("consoles")->property("selectedUuid").toString(), QString("u-attic"));
    }

    // Another row of cards, or higher cards: what the user looks at stays
    void cardsGrow_data()
    {
        QTest::addColumn<QString>("at");
        QTest::newRow("game with the focus") << "game";
        QTest::newRow("game with the focus, by mouse") << "clicked";
        QTest::newRow("game under the mouse") << "mouse";
        QTest::newRow("scrolled to the games") << "scrolled";
        QTest::newRow("card") << "card";
    }

    void cardsGrow()
    {
        QFETCH(QString, at);
        FakeAppModel::s_Start["u-attic"] = manyGames(60);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* game = tile(stage, 8);
        QQuickItem* seen = at == "card" ? card(stage, "u-attic") : game;
        if (at == "game") {
            stage.focus(game);
        } else if (at == "clicked") {
            game->setProperty("focusReason", int(Qt::MouseFocusReason));
            game->forceActiveFocus(Qt::MouseFocusReason);
            scrollTo(stage, 200);
        } else if (at == "mouse") {
            game = seen = tile(stage, 2);
            QTest::mouseMove(stage.window, Stage::rect(game).center().toPoint());
        } else if (at == "scrolled") {
            scrollTo(stage, 700);
            seen = tile(stage, 20);
        }
        stage.settle();
        const qreal before = top(seen);
        QVERIFY(before > 0 && before < stage.window->height());

        // Two more rows, and the first two of them come before the others
        QList<FakePc> more = Model::somePcs();
        more += {"u-1", "Basement", Model::Online};
        more += {"u-2", "Bath", Model::Online};
        more += {"u-3", "Yard", Model::Online};
        more += {"u-4", "Zoo", Model::Online};
        pcs().reset(more);
        stage.settle();
        QCOMPARE(top(seen), before);
        // A text of two lines
        pcs().setCard("u-4", Model::Running, "A game with a name that is far too long for one line of the card");
        stage.settle();
        QCOMPARE(top(seen), before);
        pcs().setCard("u-4", Model::Online);
        stage.settle();
        QCOMPARE(top(seen), before);
        pcs().reset(Model::somePcs());
        stage.settle();
        QCOMPARE(top(seen), before);
    }

    // A PC gets another name and with it another place: the page follows its card only if it had the focus
    void renamed()
    {
        for (int i = 0; i < 24; i++) {
            Model::s_Start += {QString("u-x%1").arg(i), QString("X %1").arg(i, 2, 10, QChar('0')), Model::Off};
        }
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(card(stage, "u-den"));
        pcs().renameComputer(0, "Zebra");
        stage.settle();
        QCOMPARE(scrolled(stage), 0.0);
        QCOMPARE(stage.focused(), card(stage, "u-den"));
        pcs().renameComputer(pcs().indexOf("u-den"), "Yard");
        stage.settle();
        QCOMPARE(stage.focused(), card(stage, "u-den"));
        const QRectF place = Stage::rect(card(stage, "u-den"));
        QVERIFY(place.top() >= 66 && place.bottom() <= stage.window->height());
    }

    void fitsAt1280x600_data()
    {
        QTest::addColumn<int>("language");
        QTest::addColumn<int>("selected");
        const QList<QPair<const char*, int>> cards = {{"off", Model::Off}, {"not paired", Model::NotPaired},
            {"running", Model::Running}, {"unsupported", Model::Unsupported}, {"checking", Model::Checking}};
        for (int language : {int(StreamingPreferences::LANG_EN), int(StreamingPreferences::LANG_IT)}) {
            for (const auto& card : cards) {
                QTest::addRow("%s %s", language == StreamingPreferences::LANG_EN ? "english" : "italian", card.first)
                    << language << card.second;
            }
        }
    }

    void fitsAt1280x600()
    {
        QFETCH(int, language);
        QFETCH(int, selected);
        speak(StreamingPreferences::Language(language));
        setMockup();
        Model::s_Start[0].card = selected;
        prefs()->lastPc = "u-living";
        Stage stage(page("updateVersion: '0.9.1'"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        verifySpeaks(stage, language == StreamingPreferences::LANG_IT);
        QVERIFY(stage.item("update")->isVisible());
        verifyNothingCut(stage.window->contentItem());
        verifyNoOverlap(stage);
    }

    void pictures()
    {
        setMockup();
        const auto waitForCovers = [](Stage& stage) {
            // They are read by another thread
            QTRY_VERIFY(stage.item("cover", stage.item("game3")) && stage.item("cover", stage.item("game3"))->isVisible());
        };
        for (const char* language : {"en", "it"}) {
            speak(*language == 'e' ? StreamingPreferences::LANG_EN : StreamingPreferences::LANG_IT);
            for (int height : {600, 720}) {
                const QString name = QString("home-%1-%2").arg(language).arg(height);
                prefs()->lastPc.clear();
                {
                    Stage stage(page(), {1280, height});
                    QVERIFY2(stage.ready(), qPrintable(stage.error()));
                    verifySpeaks(stage, *language == 'i');
                    waitForCovers(stage);
                    stage.savePicture(name);
                    stage.click(card(stage, "u-office"));
                    stage.savePicture(name + "-off");
                }
                prefs()->lastPc.clear();
                Stage stage(page("updateVersion: '0.9.1'"), {1280, height});
                QVERIFY2(stage.ready(), qPrintable(stage.error()));
                waitForCovers(stage);
                stage.savePicture(name + "-update");
            }
            const QList<FakePc> pcs = Model::s_Start;
            Model::s_Start.clear();
            {
                Stage stage(page());
                stage.savePicture(QString("home-%1-empty").arg(language));
            }
            Model::s_Start = pcs;
        }
    }
};

SETTINGS_TEST_MAIN(TestPage)
#include "tst_page.moc"
