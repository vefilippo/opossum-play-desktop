#include <QElapsedTimer>

#include "hometest.h"

// The games of the selected PC: GameGrid.qml, GameTile.qml and QuitGameDialog.qml
class TestGames : public HomeTest
{
    Q_OBJECT

    // The part of the page around the games: it scrolls, and something as high as the cards is above
    static Stage::Qml page(const QByteArray& properties = QByteArray())
    {
        return homeQml(
            "KitFocusArea { objectName: 'page'; anchors.fill: parent; focus: true; flickable: scroller\n"
            "Rectangle { anchors.fill: parent; color: Theme.bg }\n"
            "Flickable { id: scroller; objectName: 'scroller'; anchors.fill: parent; contentHeight: column.height + 48\n"
            "  boundsBehavior: Flickable.StopAtBounds\n"
            "  Column { id: column; x: 28; y: 22; width: parent.width - 56; spacing: 24\n"
            "    Item { width: parent.width; height: 130\n"
            "      KitButton { objectName: 'card'; text: 'A card'; width: implicitWidth } }\n"
            "    GameGrid { objectName: 'games'; width: parent.width; pc: testSelected.pc; appModel: testGames; flickable: scroller\n"
            "      onStart: (appId, name, resume) => window.log += 'start ' + appId + ' ' + name + ' ' + resume + ';'\n"
            "      onQuit: (name, nextAppId, nextName) => window.log += 'quit ' + name + ' ' + nextAppId + ' ' + nextName + ';'\n"
            "      onPairRequested: window.log += 'pair;'\n"
            "      onWakeRequested: window.log += 'wake;'\n"
            + properties + " } } } }\n"
            // Another part of the screen, such as the header
            "KitFocusArea { x: 600; width: 200; height: 40; KitButton { objectName: 'other'; text: 'Other'; width: implicitWidth } }\n");
    }

    void show(const QString& uuid, bool withHidden = false)
    {
        selected().choose(uuid);
        games().showPc(uuid, withHidden);
    }

    static QString tile(int appId) { return "tile" + QString::number(appId); }
    static QString runName()
    {
        return QString("qt%1-%2").arg(QT_VERSION_MAJOR).arg(qgetenv("QT_QUICK_BACKEND") == "software" ? "software" : "gpu");
    }

    static bool shows(Stage& stage, const QString& text)
    {
        return stage.find([&](QQuickItem* item) {
            return item->inherits("QQuickText") && item->isVisible() && item->property("text").toString() == text;
        });
    }

    static int countItems(QQuickItem* root, const QString& name)
    {
        int count = root->objectName() == name ? 1 : 0;
        const QList<QQuickItem*> children = root->childItems();
        for (QQuickItem* child : children) {
            count += countItems(child, name);
        }
        return count;
    }

    static bool coverShows(Stage& stage, int appId)
    {
        QQuickItem* cover = stage.item("cover", stage.item(tile(appId)));
        return cover && cover->isVisible();
    }

    // As when another program becomes the active one, and back
    static void setActive(Stage& stage, bool active)
    {
        QFocusEvent event(active ? QEvent::FocusIn : QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(stage.window, &event);
        stage.settle();
    }

    static void openMenu(Stage& stage, int appId)
    {
        stage.focus(stage.item(tile(appId)));
        stage.key(Qt::Key_Menu);
        QVERIFY(stage.item("menuList"));
    }

    // "Play", "Hide (on)", "Hide (disabled)": what the open menu says
    static QStringList menuLines(Stage& stage)
    {
        QQuickItem* list = stage.item("menuList");
        QStringList lines;
        for (int i = 0; list && i < list->property("count").toInt(); i++) {
            QQuickItem* line = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, line), Q_ARG(int, i));
            if (!line) {
                return {"no line"};
            }
            const QVariantMap entry = line->property("entry").value<QJSValue>().toVariant().toMap();
            QString text = line->property("text").toString();
            if (entry.contains("checked")) {
                text += entry["checked"].toBool() ? " on" : " off";
            }
            lines += text + (line->isEnabled() ? "" : " disabled");
        }
        return lines;
    }

private slots:
    void sixAcross()
    {
        QList<FakeGame> many;
        for (int i = 1; i <= 7; i++) {
            many += {i, QString("Game %1").arg(i)};
        }
        games().setGames("u-attic", many);
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));

        QVERIFY(shows(stage, "On Attic"));
        QVERIFY(!shows(stage, "Hidden games too"));
        const QRectF first = Stage::rect(stage.item(tile(1)));
        for (int i = 2; i <= 6; i++) {
            const QRectF one = Stage::rect(stage.item(tile(i)));
            const QRectF before = Stage::rect(stage.item(tile(i - 1)));
            QCOMPARE(one.top(), first.top());
            QVERIFY(one.width() >= 180);
            QCOMPARE(one.left(), std::floor(one.left()));
            const qreal gap = one.left() - before.right();
            QVERIFY2(gap >= 16 && gap <= 17, qPrintable(QString::number(gap)));
        }
        QCOMPARE(first.left(), 28.0);
        QVERIFY(Stage::rect(stage.item(tile(6))).right() >= 1280 - 28 - 1);
        const QRectF seventh = Stage::rect(stage.item(tile(7)));
        QCOMPARE(seventh.left(), first.left());
        QCOMPARE(seventh.top(), first.bottom() + 16);

        // Three to four, and the name keeps its two lines
        const QRectF face = Stage::rect(stage.item("face", stage.item(tile(1))));
        QCOMPARE(face.height(), std::round(face.width() * 4 / 3));

        stage.window->resize(620, 600);
        stage.settle();
        QCOMPARE(Stage::rect(stage.item(tile(3))).left(), 28.0);
    }

    void pressStarts()
    {
        show("u-den");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(shows(stage, "Resume"));
        QCOMPARE(countItems(stage.item("games"), "resume"), 1);
        stage.click(stage.item(tile(2)));
        QCOMPARE(stage.takeLog(), QString("start 2 Hades true;"));

        games().setRunning(0);
        stage.settle();
        QVERIFY(!shows(stage, "Resume"));
        stage.click(stage.item(tile(5)));
        QCOMPARE(stage.takeLog(), QString("start 5 Stardew Valley false;"));
        for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
            stage.focus(stage.item(tile(1)));
            stage.key(key);
            QCOMPARE(stage.takeLog(), QString("start 1 Desktop false;"));
        }
    }

    void anotherRuns()
    {
        show("u-den");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));

        stage.focus(stage.item(tile(5)));
        stage.key(Qt::Key_Return);
        QVERIFY(shows(stage, "Quit Hades?"));
        QVERIFY(shows(stage, "Unsaved progress is lost."));
        QVERIFY(stage.control("Quit and play Stardew Valley"));
        QCOMPARE(stage.focused(), stage.control("Cancel"));
        stage.savePicture("question");
        stage.key(Qt::Key_Return);
        QVERIFY(!stage.control("Cancel"));
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(stage.focusedName(), tile(5));

        stage.key(Qt::Key_Return);
        stage.click(stage.control("Quit and play Stardew Valley"));
        QCOMPARE(stage.takeLog(), QString("quit Hades 5 Stardew Valley;"));
    }

    // The heading's button and the menu's line: both ask, as today
    void quitAlone()
    {
        show("u-den");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* button = stage.control("Quit Hades");
        QVERIFY(button);
        QCOMPARE(Stage::rect(button).right(), 1280.0 - 28);
        stage.click(button);
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(stage.focused(), stage.control("Cancel"));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString());
        stage.click(button);
        stage.settle();
        stage.click(stage.control("Quit game"));
        QCOMPARE(stage.takeLog(), QString("quit Hades 0 ;"));

        openMenu(stage, 2);
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QVERIFY(shows(stage, "Quit Hades?"));
        stage.click(stage.control("Quit game"));
        QCOMPARE(stage.takeLog(), QString("quit Hades 0 ;"));

        // It ended by itself: nothing left to do
        stage.click(button);
        games().setRunning(0);
        stage.click(stage.control("Quit game"));
        QCOMPARE(stage.takeLog(), QString());
        QVERIFY(!stage.control("Quit Hades"));

        // A game that isn't in the PC's list has no name
        games().setRunning(99);
        stage.settle();
        stage.click(stage.control("Quit game"));
        QVERIFY(shows(stage, "Quit the running game?"));
    }

    void anotherEndsWhileAsking()
    {
        show("u-den");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto ask = [&] {
            games().setRunning(2);
            stage.settle();
            stage.click(stage.item(tile(5)));
            QVERIFY(shows(stage, "Quit Hades?"));
        };
        const auto accept = [&] { stage.click(stage.control("Quit and play Stardew Valley")); };

        ask();
        games().setRunning(0);
        accept();
        QCOMPARE(stage.takeLog(), QString("start 5 Stardew Valley false;"));

        // The new one was started from elsewhere
        ask();
        games().setRunning(5);
        accept();
        QCOMPARE(stage.takeLog(), QString("start 5 Stardew Valley true;"));

        // A third one: the yes was not for that
        ask();
        games().setRunning(1);
        accept();
        QCOMPARE(stage.takeLog(), QString());
        QVERIFY(shows(stage, "Quit Desktop?"));
        accept();
        QCOMPARE(stage.takeLog(), QString("quit Desktop 5 Stardew Valley;"));

        // The game to play is gone
        ask();
        games().remove(5);
        accept();
        QCOMPARE(stage.takeLog(), QString());
    }

    // With the games, what was asked about them goes
    void pcGoesWhileAsking_data()
    {
        QTest::addColumn<bool>("deleted");
        QTest::newRow("off") << false;
        QTest::newRow("deleted") << true;
    }
    void pcGoesWhileAsking()
    {
        QFETCH(bool, deleted);
        const auto go = [&] {
            if (deleted) {
                consoles().remove("u-den");
            } else {
                consoles().setCard("u-den", FakeComputerModel::Off);
            }
        };
        const QList<FakePc> all = consoles().pcs();
        show("u-den");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.click(stage.item(tile(5)));
        QVERIFY(stage.control("Cancel"));
        go();
        stage.settle();
        QVERIFY(!stage.control("Cancel"));

        consoles().reset(all);
        // They went with the PC
        games().setGames("u-den", FakeAppModel::s_Start["u-den"]);
        show("u-den");
        stage.settle();
        openMenu(stage, 5);
        go();
        stage.settle();
        QVERIFY(!stage.item("menuList"));
        QCOMPARE(stage.takeLog(), QString());
    }

    void menuConditions_data()
    {
        QTest::addColumn<bool>("running");
        QTest::addColumn<bool>("hidden");
        QTest::addColumn<bool>("direct");
        QTest::addColumn<QStringList>("lines");
        QTest::newRow("plain") << false << false << false << QStringList{"Play", "Start automatically off", "Hide off"};
        QTest::newRow("running") << true << false << false
                                 << QStringList{"Resume", "Quit game", "Start automatically off", "Hide off disabled"};
        QTest::newRow("hidden") << false << true << false << QStringList{"Play", "Start automatically off disabled", "Hide on"};
        QTest::newRow("automatic") << false << false << true << QStringList{"Play", "Start automatically on", "Hide off disabled"};
        QTest::newRow("running, hidden") << true << true << false
                                         << QStringList{"Resume", "Quit game", "Start automatically off disabled", "Hide on"};
    }
    void menuConditions()
    {
        QFETCH(bool, running);
        QFETCH(bool, hidden);
        QFETCH(bool, direct);
        QFETCH(QStringList, lines);
        FakeGame game{7, "Zelda"};
        game.hidden = hidden;
        game.directLaunch = direct;
        games().setGames("u-attic", {{1, "Celeste"}, game});
        games().setRunning("u-attic", running ? 7 : 0);
        show("u-attic", true);
        Stage stage(page("withHidden: true"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(shows(stage, "Hidden games too"));

        openMenu(stage, 7);
        stage.settle();
        QCOMPARE(menuLines(stage), lines);
    }

    void menuWays_data()
    {
        QTest::addColumn<QString>("way");
        for (const char* way : {"right", "dots", "menu key"}) {
            QTest::newRow(way) << QString(way);
        }
    }
    void menuWays()
    {
        QFETCH(QString, way);
        show("u-attic");
        games().takeCalls();
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* games_ = stage.item("games");
        QCOMPARE(countItems(games_, "dots"), 0);
        QQuickItem* control = stage.item(tile(3));
        const QPoint middle = Stage::rect(control).center().toPoint();
        const auto open = [&] {
            if (way == "right") {
                QTest::mouseClick(stage.window, Qt::RightButton, Qt::NoModifier, middle);
            } else if (way == "dots") {
                QTest::mouseMove(stage.window, QPoint(600, 40));
                QTest::mouseMove(stage.window, middle);
                QTRY_COMPARE(countItems(games_, "dots"), 1);
                QQuickItem* dots = stage.item("dots");
                const QPoint place = Stage::rect(dots).center().toPoint();
                // They stay while the mouse is over them
                QTest::mouseMove(stage.window, place - QPoint(2, 0));
                QTest::mouseMove(stage.window, place);
                stage.settle();
                QCOMPARE(stage.item("dots"), dots);
                QTest::mouseClick(stage.window, Qt::LeftButton, Qt::NoModifier, place);
            } else {
                stage.focus(control);
                stage.key(Qt::Key_Menu);
            }
            stage.settle();
        };

        open();
        QCOMPARE(menuLines(stage), (QStringList{"Play", "Start automatically off", "Hide off"}));
        stage.savePicture("menu-" + way);
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QCOMPARE(games().takeCalls(), QStringList{"direct 3"});
        QCOMPARE(stage.focusedName(), tile(3));
        open();
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QCOMPARE(games().takeCalls(), QStringList{"notdirect 3"});
        open();
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QCOMPARE(games().takeCalls(), QStringList{"hide 3"});
        open();
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QCOMPARE(games().takeCalls(), QStringList{"unhide 3"});
        open();
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("start 3 Portal 2 false;"));

        // The game goes while its menu is open
        open();
        games().remove(3);
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QCOMPARE(games().takeCalls(), QStringList());
        QCOMPARE(stage.takeLog(), QString());
    }

    void dotsFollowTheMouse()
    {
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto over = [&](int appId) { return stage.item("dots", stage.item("game" + QString::number(appId))) != nullptr; };
        QTest::mouseMove(stage.window, Stage::rect(stage.item(tile(1))).center().toPoint());
        QTRY_VERIFY(over(1));
        QTest::mouseMove(stage.window, Stage::rect(stage.item(tile(2))).center().toPoint());
        QTRY_VERIFY(over(2) && !over(1));
        QTest::mouseMove(stage.window, QPoint(600, 40));
        QTRY_VERIFY(!over(2));
        // Arrows skip them
        QTest::mouseMove(stage.window, Stage::rect(stage.item(tile(1))).center().toPoint());
        QTRY_VERIFY(over(1));
        stage.focus(stage.item(tile(1)));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focusedName(), tile(2));
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedName(), QString("card"));
    }

    void runningMovesFirst()
    {
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* control = stage.item(tile(3));
        const QRectF first = Stage::rect(stage.item(tile(1)));
        const QRectF third = Stage::rect(control);
        stage.focus(control);
        games().setRunning(3);
        stage.settle();
        QCOMPARE(stage.item(tile(3)), control);
        QCOMPARE(stage.focused(), control);
        QVERIFY(stage.hasRing(control));
        QCOMPARE(Stage::rect(control), first);
        QVERIFY(stage.control("Quit Portal 2"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focusedName(), tile(1));

        stage.focus(control);
        games().setRunning(0);
        stage.settle();
        QCOMPARE(stage.focused(), control);
        QCOMPARE(Stage::rect(control), third);
    }

    void states_data()
    {
        QTest::addColumn<int>("card");
        QTest::addColumn<bool>("wakeable");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("button");
        QTest::addColumn<QString>("says");
        using Pc = FakeComputerModel;
        QTest::newRow("checking") << int(Pc::Checking) << true << "Checking…" << "" << "";
        QTest::newRow("off") << int(Pc::Off) << true << "Turn on the PC to play." << "Wake" << "wake;";
        QTest::newRow("offNoWake") << int(Pc::Off) << false << "Turn on the PC to play." << "" << "";
        QTest::newRow("notPaired") << int(Pc::NotPaired) << true << "Not paired yet." << "Pair" << "pair;";
        QTest::newRow("unsupported") << int(Pc::Unsupported) << true
            << "This app doesn't support the PC's streaming software. Update Opossum Play, or install Apollo on the PC." << "" << "";
        QTest::newRow("noGames") << int(Pc::Online) << true
            << "No games to show. Hidden ones are in the card's menu, under Show all games." << "" << "";
    }
    void states()
    {
        QFETCH(int, card);
        QFETCH(bool, wakeable);
        QFETCH(QString, text);
        QFETCH(QString, button);
        QFETCH(QString, says);
        consoles().change("u-attic", [&](FakePc& pc) { pc.card = card; pc.wakeable = wakeable; });
        if (card == FakeComputerModel::Online) {
            games().setGames("u-attic", {{4, "Zelda", true}});
        }
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(shows(stage, "On Attic"));
        QVERIFY(shows(stage, text));
        QCOMPARE(countItems(stage.item("games"), "mascot"), card == FakeComputerModel::Off ? 1 : 0);
        QStringList buttons;
        stage.find([&](QQuickItem* item) {
            if (item->isVisible() && item->activeFocusOnTab()) {
                buttons += item->property("text").toString();
            }
            return false;
        }, stage.item("games"));
        QCOMPARE(buttons, button.isEmpty() ? QStringList() : QStringList{button});
        stage.savePicture(QString("state-") + QTest::currentDataTag());
        if (!button.isEmpty()) {
            stage.click(stage.control(button));
        }
        QCOMPARE(stage.takeLog(), says);

        // The games come back when it is online
        games().setGames("u-attic", {{1, "Celeste"}});
        consoles().setCard("u-attic", FakeComputerModel::Online);
        stage.settle();
        QVERIFY(!shows(stage, text));
        QVERIFY(stage.item(tile(1))->isVisible());
    }

    // A PC that has just been paired is online for a while before its list comes, and one without games
    // never says so
    void listComesLate()
    {
        const QString none = "No games came from the PC. Add them in Apollo on the PC.";
        games().setGames("u-attic", {});
        games().setGames("u-shed", {});
        consoles().setCard("u-shed", FakeComputerModel::Online);
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* root = stage.item("games");
        QCOMPARE(root->property("patience").toInt(), 15000);
        QVERIFY(shows(stage, "Checking…"));
        root->setProperty("patience", 400);
        QElapsedTimer since;
        const auto waitsAgain = [&] {
            QVERIFY(shows(stage, "Checking…"));
            QVERIFY(!shows(stage, none));
            QTRY_VERIFY(shows(stage, none));
            QVERIFY2(since.elapsed() >= 380, qPrintable(QString::number(since.elapsed())));
            QVERIFY(!shows(stage, "Checking…"));
        };

        since.start();
        consoles().setCard("u-attic", FakeComputerModel::Off);
        consoles().setCard("u-attic", FakeComputerModel::Online);
        waitsAgain();
        stage.savePicture("state-noList");

        // It comes online again
        consoles().setCard("u-attic", FakeComputerModel::Off);
        QVERIFY(!shows(stage, none));
        since.restart();
        consoles().setCard("u-attic", FakeComputerModel::Online);
        waitsAgain();

        // Another PC, which has the same trouble
        since.restart();
        show("u-shed");
        waitsAgain();

        // The games come after all
        games().setGames("u-shed", {{1, "Celeste"}});
        QVERIFY(!shows(stage, none));
        QVERIFY(stage.item(tile(1))->isVisible());

        // Or all of them are hidden
        games().setGames("u-shed", {{2, "Hades", true}});
        QVERIFY(shows(stage, "No games to show. Hidden ones are in the card's menu, under Show all games."));
    }

    void waking()
    {
        consoles().setCard("u-attic", FakeComputerModel::Off);
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        consoles().wakeComputer(consoles().indexOf("u-attic"));
        stage.settle();
        QQuickItem* button = stage.control("Waking…");
        QVERIFY(button);
        // It keeps the focus, looks disabled and does nothing
        QCOMPARE(button->opacity(), 0.45);
        QCOMPARE(button->property("accessibleName").toString(), QString("Waking…"));
        stage.savePicture("waking");
        stage.click(button);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focused(), button);
        QCOMPARE(stage.takeLog(), QString());
        consoles().wakingEnds("u-attic");
        QCOMPARE(button->opacity(), 1.0);
        QCOMPARE(stage.focused(), stage.control("Wake"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("wake;"));
    }

    // Their shadow is faint: Qt draws one written with rgba() black
    void mascotShadow_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QPointF>("shadow");
        // In the file's units, from its top left: where only the shadow is
        QTest::newRow("playing dead") << "mascot-playing-dead-on-dark" << QPointF(550, 422);
        QTest::newRow("waiting") << "mascot-waiting-on-dark" << QPointF(390, 440);
    }
    void mascotShadow()
    {
        QFETCH(QString, name);
        QFETCH(QPointF, shadow);
        Stage stage(homeQml("Rectangle { anchors.fill: parent; color: Theme.bg }\n"
                            "Image { objectName: 'mascot'; source: 'qrc:/gui/home/" + name.toUtf8() + ".svg' }"));
        QVERIFY2(stage.window, qPrintable(stage.error()));
        const QImage picture = stage.settle();
        const QColor color = picture.pixelColor((shadow * picture.devicePixelRatio()).toPoint());
        // 35 % black over Theme.bg, #1D0F1D
        QVERIFY2(qAbs(color.red() - 19) <= 1 && qAbs(color.green() - 10) <= 1 && qAbs(color.blue() - 19) <= 1,
                 qPrintable(color.name()));
    }

    void noPc()
    {
        consoles().reset({});
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QCOMPARE(stage.item("games")->height(), 0.0);
        QVERIFY(!stage.item("games")->isVisible());
    }

    void coversArrive()
    {
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto keepsName = [&](int appId, const QString& name) {
            QQuickItem* text = stage.item("nameOnCover", stage.item(tile(appId)));
            return text && text->isVisible() && text->property("text").toString() == name && !coverShows(stage, appId);
        };
        const auto trueSize = [&](int appId) {
            QQuickItem* picture = stage.item("picture", stage.item(tile(appId)));
            return picture ? picture->property("fileSize").toSize() : QSize();
        };
        QVERIFY(keepsName(1, "Celeste"));

        const QUrl file = coverFile("celeste", {600, 800}, Qt::darkCyan);
        games().coverArrives(1, file);
        // Read by another thread: the name is still there
        QVERIFY(keepsName(1, "Celeste"));
        QTRY_VERIFY(coverShows(stage, 1));
        QVERIFY(!stage.item("nameOnCover", stage.item(tile(1)))->isVisible());
        QQuickItem* cover = stage.item("cover", stage.item(tile(1)));
        const qreal ratio = stage.window->effectiveDevicePixelRatio();
        QCOMPARE(cover->property("sourceSize").toSize(), (QSizeF(cover->width(), cover->height()) * ratio).toSize());
        // Drawn as it is, not scaled again: that is slow in software
        QCOMPARE(cover->implicitWidth(), std::round(cover->width() * ratio));
        QCOMPARE(cover->implicitHeight(), std::round(cover->height() * ratio));

        // Sizes of placeholders
        for (const QSize size : {QSize(130, 180), QSize(628, 888)}) {
            games().coverArrives(2, coverFile(QString("placeholder%1").arg(size.width()), size));
            QTRY_COMPARE(trueSize(2), size);
            stage.settle();
            QVERIFY(keepsName(2, "Hades"));
        }
        // Another shape is a cover, also after a placeholder, and the other way round
        games().coverArrives(2, coverFile("tall", {600, 900}));
        QTRY_VERIFY(coverShows(stage, 2));
        games().coverArrives(2, coverFile("placeholder628", {628, 888}));
        QTRY_VERIFY(keepsName(2, "Hades"));
        QTRY_COMPARE(trueSize(2), QSize(628, 888));
        stage.settle();
        QVERIFY(keepsName(2, "Hades"));
        games().coverArrives(3, coverFile("wide", {800, 600}));
        QTRY_VERIFY(coverShows(stage, 3));
        // The large pictures don't stay in memory
        QTRY_COMPARE(countItems(stage.item("games"), "trueSize"), 0);
        QCOMPARE(trueSize(3), QSize(800, 600));
        stage.savePicture("placeholders");
    }

    // Whatever happens to the games while the program is in the background, while the focus is in another
    // part of the screen or while another page covers this one (as a stream does): the focus stays there,
    // and when it comes back it is on something that shows
    void focusIsNeverLost_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        QTest::addColumn<QString>("away");
        const QList<QStringList> cases = {
            {"moves", "Portal 2", "Portal 2"},
            {"removed", "Hades", "Portal 2"},
            {"last removed", "Portal 2", "Hades"},
            {"hidden ones too", "Hades", "Hades"},
            {"all removed", "Hades", "A card"},
            {"ends", "Quit Hades", "Desktop"},
            {"wakes", "Wake", "Celeste"},
            {"is waking", "Wake", "Waking…"},
            {"was waking", "Wake", "Celeste"},
            {"is checked", "Wake", "A card"},
            {"is paired", "Pair", "Celeste"},
            {"goes off", "Hades", "Wake"},
            {"goes off and on", "Hades", "Hades"},
            {"goes off, no wake", "Hades", "A card"},
            {"all PCs gone", "Hades", "A card"}};
        for (const QStringList& one : cases) {
            for (const char* away : {"here", "background", "other", "covered"}) {
                QTest::newRow(qPrintable(one[0] + ", " + away)) << one[0] << one[1] << one[2] << QString(away);
            }
        }
    }
    void focusIsNeverLost()
    {
        QFETCH(QString, what);
        QFETCH(QString, before);
        QFETCH(QString, after);
        QFETCH(QString, away);
        using Pc = FakeComputerModel;
        const QString uuid = what == "ends" ? "u-den" : "u-attic";
        if (before == "Wake") {
            consoles().setCard(uuid, Pc::Off);
        } else if (before == "Pair") {
            consoles().setCard(uuid, Pc::NotPaired);
        } else if (what == "goes off, no wake") {
            consoles().change(uuid, [](FakePc& pc) { pc.wakeable = false; });
        }
        show(uuid);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* part = stage.item("page");
        const auto text = [&] { return stage.focused() ? stage.focused()->property("text").toString() : QString(); };
        stage.focus(stage.control(before));
        stage.settle();
        QCOMPARE(text(), before);

        if (away == "background") {
            setActive(stage, false);
        } else if (away != "here") {
            stage.focus(stage.item("other"));
            part->setVisible(away != "covered");
            stage.settle();
        }

        if (what == "moves") {
            games().setRunning(3);
        } else if (what == "removed") {
            games().remove(2);
        } else if (what == "last removed") {
            games().remove(3);
        } else if (what == "hidden ones too") {
            games().showPc(uuid, true);
        } else if (what == "all removed") {
            games().setGames(uuid, {});
        } else if (what == "ends") {
            games().setRunning(0);
        } else if (what == "wakes" || what == "is paired") {
            consoles().setCard(uuid, Pc::Online);
        } else if (what == "is waking") {
            consoles().wakeComputer(consoles().indexOf(uuid));
        } else if (what == "was waking") {
            consoles().wakeComputer(consoles().indexOf(uuid));
            stage.settle();
            consoles().setCard(uuid, Pc::Online);
        } else if (what == "is checked") {
            consoles().setCard(uuid, Pc::Checking);
        } else if (what == "all PCs gone") {
            consoles().reset({});
            games().showPc("", false);
        } else {
            consoles().setCard(uuid, Pc::Off);
            if (what == "goes off and on") {
                stage.settle();
                consoles().setCard(uuid, Pc::Online);
            }
        }
        stage.settle();

        if (away == "background") {
            QVERIFY(!stage.focused());
            setActive(stage, true);
        } else if (away != "here") {
            QCOMPARE(text(), QString("Other"));
            part->setVisible(true);
            // As a page that is shown again gets the focus
            part->forceActiveFocus(Qt::TabFocusReason);
            stage.settle();
        }
        QCOMPARE(text(), after);
        QVERIFY(stage.focused()->isVisible() && stage.focused()->isEnabled());
        QVERIFY(stage.hasRing(stage.focused()));
        // Nothing holds the focus back
        stage.focus(stage.item("card"));
        stage.settle();
        QCOMPARE(text(), QString("A card"));
    }

    // When the games part has nothing for the focus, it goes to the card of the selected PC. Another card
    // may be nearer, but a second press would choose that PC, pair it or start a game there.
    void focusGoesToItsOwnCard_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("what");
        QTest::addColumn<bool>("inBackground");
        const QList<QStringList> cases = {
            {"game", "off"}, {"game", "checking"}, {"game", "unsupported"}, {"game", "no games"}, {"game", "hidden only"},
            {"game", "deleted"}, {"menu", "deleted"}, {"Pair", "deleted"},
            {"Quit", "off"}, {"Wake", "checking"}, {"Pair", "checking"}, {"Wake", "no games"},
            {"menu", "off"}, {"menu", "no games"}, {"question", "off"}, {"question", "no games"}};
        for (const QStringList& one : cases) {
            for (bool inBackground : {false, true}) {
                QTest::newRow(qPrintable(one[0] + ", " + one[1] + (inBackground ? ", background" : "")))
                    << one[0] << one[1] << inBackground;
            }
        }
    }
    void focusGoesToItsOwnCard()
    {
        QFETCH(QString, from);
        QFETCH(QString, what);
        QFETCH(bool, inBackground);
        using Pc = FakeComputerModel;
        // The first of three cards, with a game that runs
        const QString uuid = "u-attic";
        games().setRunning(uuid, from == "Quit" || from == "question" ? 1 : 0);
        consoles().change(uuid, [&](FakePc& pc) {
            pc.card = from == "Wake" ? Pc::Off : from == "Pair" ? Pc::NotPaired : Pc::Online;
            pc.wakeable = from == "Wake";
        });
        show(uuid);
        Stage stage(homeQml(
            "KitFocusArea { anchors.fill: parent; focus: true; flickable: scroller\n"
            "Flickable { id: scroller; anchors.fill: parent; contentHeight: column.height + 48\n"
            "  Column { id: column; x: 28; y: 22; width: parent.width - 56; spacing: 24\n"
            "    ConsoleList { id: cards; width: parent.width; model: testConsoles; selectedUuid: testSelected.uuid }\n"
            "    GameGrid { width: parent.width; pc: testSelected.pc; appModel: testGames; flickable: scroller\n"
            "      fallback: () => cards.selectedCard() } } } }"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QString start = from == "Quit" ? "Quit Celeste" : from == "Wake" || from == "Pair" ? from : "Portal 2";
        stage.focus(start == "Wake" ? stage.item("wakeButton") : stage.control(start));
        stage.settle();
        if (from == "menu") {
            stage.key(Qt::Key_Menu);
            QVERIFY(stage.item("menuList"));
        } else if (from == "question") {
            stage.key(Qt::Key_Return);
            QVERIFY(stage.control("Cancel"));
        }
        if (inBackground) {
            setActive(stage, false);
        }
        if (what == "off") {
            consoles().setCard(uuid, Pc::Off);
        } else if (what == "checking") {
            consoles().setCard(uuid, Pc::Checking);
        } else if (what == "deleted") {
            // Another PC is selected, which has a game with the same id, or isn't paired either
            if (from == "Pair") {
                consoles().setCard("u-den", Pc::Off);
            }
            games().setGames("u-den", {{1, "Desktop"}, {3, "Hades"}});
            consoles().remove(uuid);
            games().showPc(selected().uuid(), false);
        } else if (what == "unsupported") {
            consoles().setCard(uuid, Pc::Unsupported);
        } else {
            games().setGames(uuid, what == "no games" ? QList<FakeGame>() : QList<FakeGame>{{9, "Secret", true}});
            if (from == "Wake") {
                consoles().setCard(uuid, Pc::Online);
            }
        }
        stage.settle();
        if (inBackground) {
            setActive(stage, true);
        }
        if (from == "question" && what == "no games") {
            // The game still runs, so this is still there. It asks first.
            QCOMPARE(stage.focusedName(), QString("quitButton"));
        } else {
            QCOMPARE(stage.focusedName(), QString("card"));
            QCOMPARE(stage.focused()->parentItem()->objectName(), what == "deleted" ? (from == "Pair" ? "u-shed" : "u-den") : uuid);
        }
        QVERIFY(stage.hasRing(stage.focused()));
        QVERIFY(!stage.item("menuList"));
        QVERIFY(!stage.control("Cancel"));
    }

    // The game that had the focus when the PC went off gets it back only if the user stayed
    void leftWhileOff()
    {
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item(tile(3)));
        consoles().setCard("u-attic", FakeComputerModel::Off);
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("wakeButton"));
        stage.focus(stage.item("card"));
        consoles().setCard("u-attic", FakeComputerModel::Online);
        stage.settle();
        QCOMPARE(stage.focusedName(), QString("card"));

        games().setRunning(2);
        stage.settle();
        stage.focus(stage.item("quitButton"));
        games().setRunning(0);
        stage.settle();
        QCOMPARE(stage.focusedName(), tile(1));
    }

    // Who uses the mouse sees no ring
    void focusByMouseHasNoRing_data()
    {
        QTest::addColumn<bool>("inBackground");
        QTest::newRow("here") << false;
        QTest::newRow("background") << true;
    }
    void focusByMouseHasNoRing()
    {
        QFETCH(bool, inBackground);
        consoles().setCard("u-attic", FakeComputerModel::Off);
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.click(stage.control("Wake"));
        QCOMPARE(stage.takeLog(), QString("wake;"));
        if (inBackground) {
            setActive(stage, false);
        }
        consoles().setCard("u-attic", FakeComputerModel::Checking);
        stage.settle();
        if (inBackground) {
            setActive(stage, true);
        }
        QCOMPARE(stage.focusedName(), QString("card"));
        QVERIFY(!stage.hasRing(stage.focused()));
    }

    // Keys sent right after the change, before anything else could happen
    void whatIsGoneTakesNoKeys()
    {
        consoles().change("u-den", [](FakePc& pc) { pc.wakeable = false; });
        show("u-den");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item(tile(2)));
        consoles().setCard("u-den", FakeComputerModel::Off);
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Menu);
        QCOMPARE(stage.takeLog(), QString());
        QVERIFY(!stage.item("menuList"));

        consoles().setCard("u-den", FakeComputerModel::Running, "Hades");
        stage.settle();
        stage.focus(stage.control("Quit Hades"));
        games().setRunning(0);
        stage.key(Qt::Key_Return);
        QVERIFY(!stage.control("Cancel"));
        QCOMPARE(stage.takeLog(), QString());
    }

    // From this one, a picture of that size is a cover
    void appCollectorGame()
    {
        FakeGame game{1, "Overcooked"};
        game.appCollectorGame = true;
        game.cover = coverFile("collector", {628, 888});
        games().setGames("u-attic", {game});
        show("u-attic");
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QTRY_VERIFY(coverShows(stage, 1));
    }

    void manyGames()
    {
        QList<QUrl> covers;
        for (int i = 0; i < 12; i++) {
            covers += coverFile(QString("many%1").arg(i), {600, 800}, QColor::fromHsv(i * 30, 200, 150));
        }
        QList<FakeGame> many;
        for (int i = 1; i <= 300; i++) {
            FakeGame game{i, QString("Game %1").arg(i, 3, 10, QChar('0'))};
            game.cover = covers[i % covers.size()];
            many += game;
        }
        games().setGames("u-attic", many);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QElapsedTimer timer;
        timer.start();
        show("u-attic");
        QCoreApplication::processEvents();
        stage.window->grabWindow();
        const qint64 shown = timer.elapsed();
        qInfo("%s: 300 games shown in %lld ms", qPrintable(runName()), shown);
        if (runName() == "qt5-software") {
            QVERIFY2(shown < 1000, qPrintable(QString::number(shown)));
        }

        QQuickItem* root = stage.item("games");
        QQuickItem* scroller = stage.item("scroller");
        const auto fewCovers = [&] {
            const int count = countItems(root, "cover");
            return count > 0 && count <= 40;
        };
        QVERIFY2(fewCovers(), qPrintable(QString::number(countItems(root, "cover"))));
        // Nor does it ask the PC for more
        QVERIFY2(games().coversRead.size() <= 40, qPrintable(QString::number(games().coversRead.size())));

        const auto inView = [&](int appId) {
            const QRectF place = Stage::rect(stage.item(tile(appId)));
            return place.top() >= 0 && place.bottom() <= stage.window->height();
        };
        stage.focus(stage.item(tile(1)));
        stage.key(Qt::Key_End);
        stage.settle();
        QCOMPARE(stage.focusedName(), tile(300));
        QVERIFY(inView(300));
        QTRY_VERIFY(coverShows(stage, 300));
        QVERIFY(fewCovers());
        QVERIFY(!stage.item("cover", stage.item(tile(1))));
        QVERIFY(games().coversRead.size() <= 80);
        stage.savePicture("many-end");
        // In the middle there are covers above and below
        scroller->setProperty("contentY", 7000);
        stage.settle();
        QVERIFY2(fewCovers(), qPrintable(QString::number(countItems(root, "cover"))));
        QVERIFY(countItems(root, "cover") > 24);
        stage.key(Qt::Key_Home);
        stage.settle();
        QCOMPARE(stage.focusedName(), tile(1));
        QVERIFY(inView(1));
        QTRY_VERIFY(coverShows(stage, 1));

        // The whole way down, a quarter of the view at a time
        qint64 longest = 0;
        int steps = 0;
        QElapsedTimer all;
        all.start();
        const qreal end = scroller->property("contentHeight").toReal() - scroller->height();
        for (qreal y = 0; y < end; y += scroller->height() / 4, steps++) {
            timer.restart();
            scroller->setProperty("contentY", y);
            QCoreApplication::processEvents();
            stage.window->grabWindow();
            longest = qMax(longest, timer.elapsed());
        }
        qInfo("%s: scrolling, %lld ms for %d steps, the longest %lld ms", qPrintable(runName()), all.elapsed(), steps, longest);

        stage.focus(stage.item(tile(150)));
        stage.settle();
        timer.restart();
        stage.key(Qt::Key_Down);
        qInfo("%s: an arrow among 300 games, %lld ms", qPrintable(runName()), timer.elapsed());
        QCOMPARE(stage.focusedName(), tile(156));
    }

    void cornersRound()
    {
        for (int id : {1, 2, 5}) {
            games().showPc("u-den", false);
            games().coverArrives(id, coverFile(QString("corner%1").arg(id), {600, 800}, Qt::white));
        }
        games().change(5, [](FakeGame& game) { game.hidden = true; });
        show("u-den", true);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        for (int id : {1, 2, 5}) {
            QTRY_VERIFY(coverShows(stage, id));
        }
        const QImage picture = stage.settle();
        const qreal ratio = picture.devicePixelRatio();
        const auto at = [&](QPointF point) { return picture.pixelColor((point * ratio).toPoint()).rgb(); };
        const QColor bg = QColor("#1D0F1D");
        for (int id : {1, 2, 5}) {
            const QRectF cover = Stage::rect(stage.item("cover", stage.item(tile(id))));
            QCOMPARE(QColor(at(cover.topLeft())), bg);
            QCOMPARE(QColor(at(cover.topRight() - QPointF(1, 0))), bg);
            QCOMPARE(QColor(at(cover.bottomLeft() - QPointF(0, 1))), bg);
            QCOMPARE(QColor(at(cover.bottomRight() - QPointF(1, 1))), bg);
            QVERIFY(QColor(at(cover.center())).lightness() > 80);
        }
        QCOMPARE(QColor(at(Stage::rect(stage.item(tile(1))).center())), QColor(Qt::white));
        // The running one's border is amber
        const QRectF running = Stage::rect(stage.item("cover", stage.item(tile(2))));
        QCOMPARE(QColor(at(QPointF(running.center().x(), running.top() + 1))), QColor("#F2A33A"));
    }

    // As in home.png
    void looks()
    {
        const QList<QPair<QString, QColor>> mockup = {{"Star Courier", "#5A40B8"}, {"Desktop", "#7A4A12"},
            {"Steam Big Picture", "#23507A"}, {"Hollow Lantern", "#8E3350"}, {"Kart Rally Deluxe", "#76702A"},
            {"The Extraordinarily Long Adventures of Somebody With a Very Long Name", "#8E5F40"}};
        QList<FakeGame> list;
        for (int i = 0; i < mockup.size(); i++) {
            FakeGame game{i + 1, mockup[i].first};
            game.cover = coverFile(QString("look%1").arg(i), {600, 800}, mockup[i].second);
            list += game;
        }
        list += {7, "Without a Cover"};
        list += {8, "Another Extraordinarily Long Name of a Game That Has No Cover"};
        list[3].hidden = true;
        games().setGames("u-den", list);
        games().setRunning("u-den", 1);
        consoles().change("u-den", [](FakePc& pc) { pc.name = "Living-room PC"; pc.runningGame = "Star Courier"; });
        show("u-den", true);
        Stage stage(page("withHidden: true"), {1280, 900});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QTRY_VERIFY(coverShows(stage, 5));
        QTRY_VERIFY(coverShows(stage, 6));
        QTest::mouseMove(stage.window, Stage::rect(stage.item(tile(2))).center().toPoint());
        stage.savePicture("games");
        stage.focus(stage.item(tile(1)));
        stage.savePicture("games-focus");
        // For screen readers
        QCOMPARE(stage.item(tile(1))->property("accessibleDescription").toString(), QString("Resume"));
        QCOMPARE(stage.item(tile(2))->property("accessibleDescription").toString(), QString());
        QCOMPARE(stage.item(tile(4))->property("accessibleDescription").toString(), QString("Hidden"));
    }
};

SETTINGS_TEST_MAIN(TestGames)
#include "tst_games.moc"
