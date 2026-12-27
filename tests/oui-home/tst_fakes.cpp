#include "hometest.h"

// That hometest.h gives a page what it says, on both Qt versions
class TestFakes : public HomeTest
{
    Q_OBJECT

private slots:
    void pageSeesTheModels()
    {
        Stage stage(Stage::Qml{
            "focus: true\n"
            "Repeater { id: pcs; model: testConsoles\n"
            "  Text { objectName: model.uuid; text: model.name + '/' + model.cardState + '/' + model.runningGame + '/' + model.waking } }\n"
            "Repeater { model: testGames; Text { objectName: 'game' + model.appid; text: model.name + '/' + model.running } }\n"
            "Text { objectName: 'state'; text: (testSelected.pc ? testSelected.pc.name : 'none') + '/' + testGames.count + '/' + testGames.runningAppName\n"
            "  property bool isRunning: !!testSelected.pc && testSelected.pc.cardState === ComputerModel.Running }\n",
            "import ComputerModel 1.0\n"});
        QVERIFY2(stage.window, qPrintable(stage.error()));
        const auto text = [&](const char* name) {
            QQuickItem* item = stage.item(name);
            return item ? item->property("text").toString() : QString("no item");
        };

        QCOMPARE(text("u-den"), QString("Den/4/Hades/false"));
        QCOMPARE(text("state"), QString("Attic/0/"));
        games().showPc("u-den", false);
        QCOMPARE(text("state"), QString("Attic/3/Hades"));
        QCOMPARE(text("game2"), QString("Hades/true"));
        QCOMPARE(stage.item("state")->property("isRunning").toBool(), false);
        selected().choose("u-den");
        QCOMPARE(stage.item("state")->property("isRunning").toBool(), true);

        // The tile of a game that ends is the same one, further down
        QQuickItem* tile = stage.item("game2");
        games().setRunning(0);
        QCOMPARE(games().appIds(), (QList<int>{1, 2, 5}));
        QCOMPARE(stage.item("game2"), tile);
        QCOMPARE(text("game2"), QString("Hades/false"));

        consoles().setCard("u-attic", FakeComputerModel::Off);
        consoles().wakeComputer(0);
        QCOMPARE(text("u-attic"), QString("Attic/1//true"));
        consoles().wakingEnds("u-attic");
        QCOMPARE(text("u-attic"), QString("Attic/1//false"));
        QCOMPARE(consoles().takeCalls(), QStringList{"wake u-attic"});
        QCOMPARE(games().takeCalls(), QStringList{"show u-den"});
    }

    void pageMakesItsOwn()
    {
        Stage stage(Stage::Qml{
            "property alias pc: chosen.pc\n"
            "SelectedPc { id: chosen; model: consoles; lastUuid: 'u-shed' }\n"
            "ComputerModel { id: consoles; Component.onCompleted: initialize(ComputerManager) }\n"
            "AppModel { id: games; Component.onCompleted: { initialize(ComputerManager); showPc('u-attic', true); setAppHidden(1, true); createSessionForApp(3).exec(null) } }\n",
            "import ComputerModel 1.0\nimport AppModel 1.0\nimport SelectedPc 1.0\nimport ComputerManager 1.0\n"});
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QCOMPARE(stage.host->property("pc").toMap().value("uuid").toString(), QString("u-shed"));
        QVERIFY(FakeComputerModel::s_Last != &consoles());
        QCOMPARE(FakeAppModel::s_Last->takeCalls(), (QStringList{"show u-attic hidden", "hide 1", "session 3"}));
        QCOMPARE(FakeAppModel::s_Last->session->started, 1);
    }

    void coversAreFiles()
    {
        games().showPc("u-attic", false);
        const QUrl file = coverFile("celeste");
        Stage stage(Stage::Qml{"Repeater { model: testGames; Image { objectName: 'cover' + model.appid; source: model.boxart } }"});
        QVERIFY2(stage.window, qPrintable(stage.error()));
        QCOMPARE(stage.item("cover1")->property("sourceSize").toSize(), QSize(200, 266));
        games().coverArrives(1, file);
        QCOMPARE(stage.item("cover1")->property("sourceSize").toSize(), QSize(600, 800));
        QCOMPARE(games().coversRead, (QSet<int>{1, 2, 3}));
    }
};

SETTINGS_TEST_MAIN(TestFakes)
#include "tst_fakes.moc"
