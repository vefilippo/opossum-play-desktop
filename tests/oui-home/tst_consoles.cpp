#include <QAccessible>
#include <QTranslator>

#include "hometest.h"
#include "nothingcut.h"

// The cards of the PCs: ConsoleList and ConsoleCard

using Model = FakeComputerModel;

// Italian of about the length it will have, for what a card says
class CardsInItalian : public QTranslator
{
public:
    bool isEmpty() const override { return false; }
    QString translate(const char*, const char* source, const char*, int) const override
    {
        static const QHash<QString, QString> texts = {
            {"Your consoles", "Le tue console"},
            {"Add a console", "Aggiungi una console"},
            {"Checking…", "Controllo in corso…"},
            {"Online · a game is running", "Online · c'è un gioco in esecuzione"},
            {"Online · %1 is running", "Online · %1 è in esecuzione"},
            {"Not paired yet. Select it to pair.", "Non ancora associato. Selezionalo per associarlo."},
            {"No signal. I'm playing dead.", "Niente rete: faccio il morto."},
            {"The PC's streaming software isn't supported", "Il software di streaming del PC non è supportato"},
            {"Wake", "Risveglia"},
            {"Waking…", "Risveglio in corso…"},
        };
        return texts.value(QString::fromUtf8(source));
    }
};

class TestConsoles : public HomeTest
{
    Q_OBJECT

private:
    // The list as on the page: in a Flickable, in a KitFocusArea, with the games' place below
    static Stage::Qml page(int margin = 28, const QByteArray& more = QByteArray())
    {
        return homeQml(QByteArray(R"(
            property alias chosenUuid: consoles.selectedUuid
            Rectangle { anchors.fill: parent; color: Theme.bg }
            KitFocusArea {
                id: area
                objectName: "area"
                anchors.fill: parent
                focus: true
                flickable: Flickable {
                    id: page
                    objectName: "page"
                    parent: area
                    anchors.fill: parent
                    contentHeight: consoles.height + 44
                    ConsoleList {
                        id: consoles
                        objectName: "consoles"
                        x: MARGIN
                        y: 22
                        width: page.width - 2 * x
                        model: testConsoles
                        selectedUuid: "u-attic"
                        onChosen: (uuid) => window.log += "chosen " + uuid + ";"
                        onAddRequested: window.log += "add;"
                        onAction: (uuid, name) => {
                            window.log += name + " " + uuid + ";"
                            if (name === "wake")
                                testConsoles.wakeComputer(testConsoles.indexOf(uuid))
                        }
                    }
                }
            })").replace("MARGIN", QByteArray::number(margin)) + more);
    }

    static QList<FakePc> sevenPcs()
    {
        return {{"u-1", "Attic", Model::Running, "Star Courier"}, {"u-2", "Bedroom", Model::Online},
                {"u-3", "Cellar", Model::Off}, {"u-4", "Den", Model::NotPaired}, {"u-5", "Office", Model::Checking},
                {"u-6", "Shed", Model::Unsupported}, {"u-7", "Tower", Model::Running}};
    }

    // A part of a PC's card: card name state dot wake more
    static QQuickItem* part(Stage& stage, const QString& uuid, const QString& name)
    {
        QQuickItem* whole = stage.item(uuid);
        return whole ? stage.item(name, whole) : nullptr;
    }

    // Where the focus is, as "u-attic/card"
    static QString place(Stage& stage)
    {
        QString name = stage.focusedName();
        for (QQuickItem* p = stage.focused(); p; p = p->parentItem()) {
            if (p->objectName().startsWith("u-")) {
                return p->objectName() + "/" + name;
            }
        }
        return name;
    }

    static bool menuIsOpen(Stage& stage) { return stage.item("menuList"); }

    static QStringList menuTexts(Stage& stage)
    {
        QStringList texts;
        QQuickItem* list = stage.item("menuList");
        const int count = list ? list->property("count").toInt() : 0;
        for (int i = 0; i < count; i++) {
            QQuickItem* line = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, line), Q_ARG(int, i));
            texts += !line ? QString("?") : line->property("text").toString()
                             + (line->isEnabled() ? "" : " (disabled)") + (line->property("danger").toBool() ? " (danger)" : "");
        }
        return texts;
    }

    // As when another program comes to the front, and this one again
    static void setActive(Stage& stage, bool active)
    {
        QFocusEvent event(active ? QEvent::FocusIn : QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(stage.window, &event);
    }

    // What a controller's A, or another button, sends
    static void controllerKey(Stage& stage, Qt::Key key)
    {
        for (QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease}) {
            QKeyEvent event(type, key, Qt::NoModifier);
            QCoreApplication::sendEvent(stage.window, &event);
        }
    }

private slots:
    void cardTexts_data()
    {
        QTest::addColumn<int>("card");
        QTest::addColumn<QString>("game");
        QTest::addColumn<bool>("wakeable");
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("filled");
        QTest::addColumn<bool>("wake");
        QTest::newRow("checking") << int(Model::Checking) << "" << true << "Checking…" << false << false;
        QTest::newRow("online") << int(Model::Online) << "" << true << "Online" << true << false;
        QTest::newRow("running") << int(Model::Running) << "Hades" << true << "Online · Hades is running" << true << false;
        QTest::newRow("unknown game") << int(Model::Running) << "" << true << "Online · a game is running" << true << false;
        // Not taken for a place of arg()
        QTest::newRow("percent") << int(Model::Running) << "100%1 <b>Orange</b>" << true
                                 << "Online · 100%1 <b>Orange</b> is running" << true << false;
        QTest::newRow("not paired") << int(Model::NotPaired) << "" << true << "Not paired yet. Select it to pair." << true << false;
        QTest::newRow("off") << int(Model::Off) << "" << true << "No signal. I'm playing dead." << false << true;
        QTest::newRow("off, can't wake") << int(Model::Off) << "" << false << "No signal. I'm playing dead." << false << false;
        QTest::newRow("unsupported") << int(Model::Unsupported) << "" << true
                                     << "The PC's streaming software isn't supported" << true << false;
    }

    void cardTexts()
    {
        QFETCH(int, card);
        QFETCH(QString, game);
        QFETCH(bool, wakeable);
        QFETCH(QString, text);
        QFETCH(bool, filled);
        QFETCH(bool, wake);
        // Made with the state, and changed to it
        for (const bool later : {false, true}) {
            consoles().reset({{"u-a", "Attic", later ? int(Model::Checking) : card, later ? QString() : game, wakeable}});
            Stage stage(page());
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            if (later) {
                consoles().setCard("u-a", Model::CardState(card), game);
            }
            QQuickItem* words = part(stage, "u-a", "state");
            QVERIFY(words);
            QCOMPARE(words->property("text").toString(), text);
            QCOMPARE(part(stage, "u-a", "name")->property("text").toString(), QString("Attic"));
            const QImage picture = stage.settle();
            const QPointF dot = Stage::rect(part(stage, "u-a", "dot")).center() * picture.devicePixelRatio();
            const QColor amber("#F2A33A");
            QCOMPARE(picture.pixelColor(dot.toPoint()) == amber, filled);
            QCOMPARE(part(stage, "u-a", "wake")->isVisible(), wake);
            QVERIFY(part(stage, "u-a", "more")->isVisible());

            QAccessibleInterface* reader = QAccessible::queryAccessibleInterface(part(stage, "u-a", "card"));
            QVERIFY(reader);
            QCOMPARE(reader->text(QAccessible::Name), QString("Attic"));
            QCOMPARE(reader->text(QAccessible::Description), text);
        }
    }

    void heading()
    {
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* title = stage.find([](QQuickItem* item) { return item->property("text").toString() == "Your consoles"; });
        QVERIFY(title);
        const QFont font = title->property("font").value<QFont>();
        QCOMPARE(font.pixelSize(), 28);
        QCOMPARE(int(font.weight()), int(QFont::ExtraBold));
        QQuickItem* add = stage.item("addConsole");
        QCOMPARE(QAccessible::queryAccessibleInterface(add)->text(QAccessible::Name), QString("Add a console"));
        stage.click(add);
        QCOMPARE(stage.takeLog(), QString("add;"));

        // Also when there is no PC
        consoles().reset({});
        stage.settle();
        QCOMPARE(place(stage), QString("addConsole"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("add;"));
    }

    void threeAcross_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("columns");
        QTest::newRow("1280") << 1280 << 3;
        QTest::newRow("the page at 1280") << 1224 << 3;
        QTest::newRow("700") << 700 << 2;
        QTest::newRow("676") << 676 << 2;
        QTest::newRow("675") << 675 << 1;
        QTest::newRow("narrower than a card") << 300 << 1;
    }

    void threeAcross()
    {
        QFETCH(int, width);
        QFETCH(int, columns);
        consoles().reset(sevenPcs());
        Stage stage(page(0), QSize(width, 600));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QList<QRectF> cards;
        for (const FakePc& pc : consoles().pcs()) {
            cards += Stage::rect(stage.item(pc.uuid));
        }
        for (int i = 0; i < cards.size(); i++) {
            const QRectF& card = cards[i];
            QCOMPARE(card, QRectF(card.toRect()));
            QVERIFY(card.width() >= qMin(width, 330));
            QCOMPARE(card.height(), cards[0].height());
            if (i % columns == 0) {
                QCOMPARE(card.left(), 0.0);
            } else {
                QCOMPARE(card.left() - cards[i - 1].right(), 16.0);
                QCOMPARE(card.top(), cards[i - 1].top());
            }
            if (i % columns == columns - 1) {
                QCOMPARE(card.right(), qreal(width));
            }
            if (i >= columns) {
                QCOMPARE(card.top() - cards[i - columns].bottom(), 16.0);
            }
        }
        QCOMPARE(Stage::rect(stage.item("consoles")).bottom(), cards.last().bottom());
        if (columns == 3) {
            QCOMPARE(cards[0].height(), 80.0);
        }
    }

    void selectedLooks()
    {
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QColor amber("#F2A33A"), surface("#2A172A"), surface2("#3B1F3A");
        const auto look = [&](const QString& uuid) {
            QQuickItem* shape = part(stage, uuid, "shape");
            return QPair<QColor, QColor>(shape->property("color").value<QColor>(),
                                         shape->property("border").value<QObject*>()->property("color").value<QColor>());
        };
        const auto borderWidth = [&](const QString& uuid) {
            return part(stage, uuid, "shape")->property("border").value<QObject*>()->property("width").toInt();
        };
        QCOMPARE(look("u-attic"), qMakePair(surface2, amber));
        QCOMPARE(borderWidth("u-attic"), 3);
        QCOMPARE(look("u-den"), qMakePair(surface, QColor("#55354F")));
        QCOMPARE(borderWidth("u-den"), 1);

        // The words don't move when it is selected
        const QRectF before = Stage::rect(part(stage, "u-den", "name"));
        stage.host->setProperty("chosenUuid", "u-den");
        stage.settle();
        QCOMPARE(look("u-den"), qMakePair(surface2, amber));
        QCOMPARE(look("u-attic").first, surface);
        QCOMPARE(Stage::rect(part(stage, "u-den", "name")), before);

        // The ring is outside the border, with something between, and doesn't cover the neighbours
        stage.focus(part(stage, "u-den", "card"));
        stage.settle();
        QQuickItem* ring = stage.item("focusRing", part(stage, "u-den", "card"));
        QVERIFY(ring->isVisible());
        const QRectF card = Stage::rect(stage.item("u-den"));
        QCOMPARE(Stage::rect(ring), card.adjusted(-5, -5, 5, 5));
        // The buttons stay on top of the focused card
        stage.click(part(stage, "u-den", "more"));
        stage.settle();
        QVERIFY(menuIsOpen(stage));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString());
    }

    void pressChooses()
    {
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* den = part(stage, "u-den", "card");
        stage.click(den);
        QCOMPARE(stage.takeLog(), QString("chosen u-den;"));
        QVERIFY(!stage.hasRing(den));

        stage.focus(den);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("chosen u-den;"));
        stage.repeatKey(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString());
        // Return on this page, Space where Tab moves
        for (Qt::Key key : {Qt::Key_Return, Qt::Key_Space}) {
            controllerKey(stage, key);
            QCOMPARE(stage.takeLog(), QString("chosen u-den;"));
        }
        // Also the one that is selected already, for "start automatically"
        stage.click(part(stage, "u-attic", "card"));
        QCOMPARE(stage.takeLog(), QString("chosen u-attic;"));
        // The list only says it
        QCOMPARE(stage.host->property("chosenUuid").toString(), QString("u-attic"));
    }

    void selectedCard()
    {
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto card = [&] {
            QVariant found;
            QMetaObject::invokeMethod(stage.item("consoles"), "selectedCard", Q_RETURN_ARG(QVariant, found));
            return found.value<QQuickItem*>();
        };
        stage.host->setProperty("chosenUuid", "u-den");
        QVERIFY(card());
        QCOMPARE(card(), part(stage, "u-den", "card"));
        consoles().remove("u-shed");
        consoles().remove("u-attic");
        QCOMPARE(card(), part(stage, "u-den", "card"));
        // None when the list doesn't have it, not another one
        stage.host->setProperty("chosenUuid", "u-attic");
        QVERIFY(!card());
        consoles().reset({});
        QVERIFY(!card());
    }

    void focusDoesNotChoose()
    {
        consoles().reset(sevenPcs());
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.host->setProperty("chosenUuid", "u-2");
        QMetaObject::invokeMethod(stage.item("consoles"), "focusSelected");
        QCOMPARE(place(stage), QString("u-2/card"));
        QVERIFY(stage.hasRing(stage.focused()));
        const QList<QPair<Qt::Key, QString>> way = {
            {Qt::Key_Right, "u-2/more"}, {Qt::Key_Right, "u-3/card"}, {Qt::Key_Right, "u-3/wake"},
            {Qt::Key_Right, "u-3/more"}, {Qt::Key_Left, "u-3/wake"}, {Qt::Key_Left, "u-3/card"},
            {Qt::Key_Down, "u-6/card"}, {Qt::Key_Left, "u-5/more"}, {Qt::Key_Left, "u-5/card"},
            {Qt::Key_Left, "u-4/more"}, {Qt::Key_Down, "u-7/more"}, {Qt::Key_Left, "u-7/card"},
            {Qt::Key_Up, "u-4/card"}, {Qt::Key_Up, "u-1/card"}, {Qt::Key_Up, "addConsole"}};
        for (const auto& step : way) {
            stage.key(step.first);
            QCOMPARE(place(stage), step.second);
        }
        QCOMPARE(stage.takeLog(), QString());

        // Without a selected PC the first card, without PCs the button
        stage.host->setProperty("chosenUuid", "");
        QMetaObject::invokeMethod(stage.item("consoles"), "focusSelected");
        QCOMPARE(place(stage), QString("u-1/card"));
        consoles().reset({});
        QMetaObject::invokeMethod(stage.item("consoles"), "focusSelected");
        QCOMPARE(place(stage), QString("addConsole"));
    }

    // Texts of several lines make the cards higher: Down from the dots doesn't lead to their own card
    void arrowsOverHighCards()
    {
        consoles().reset({{"u-1", "One", Model::Running, QString("A game with a long name ").repeated(6)},
                          {"u-2", "Two", Model::Off}});
        Stage stage(page(0), QSize(340, 600));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QVERIFY(stage.item("u-1")->height() > 110);
        stage.focus(part(stage, "u-1", "more"));
        stage.key(Qt::Key_Down);
        QVERIFY2(place(stage).startsWith("u-2/"), qPrintable(place(stage)));
        stage.focus(part(stage, "u-2", "card"));
        for (const char* expected : {"u-2/wake", "u-2/more"}) {
            stage.key(Qt::Key_Right);
            QCOMPARE(place(stage), QString(expected));
        }
        stage.key(Qt::Key_Up);
        QVERIFY2(place(stage).startsWith("u-1/"), qPrintable(place(stage)));
    }

    void menuEntries_data()
    {
        QTest::addColumn<int>("card");
        QTest::addColumn<bool>("wakeable");
        QTest::addColumn<bool>("waking");
        QTest::addColumn<QStringList>("entries");
        const QStringList always = {"Check blocked ports", "Rename", "Details", "Remove (danger)"};
        const QStringList paired = QStringList{"Show all games", "Test connection"} + always;
        const QStringList unpaired = QStringList{"Pair with a PIN", "Pair with a one-time password"} + always;
        QTest::newRow("checking") << int(Model::Checking) << true << false << QStringList{"Wake"} + always;
        QTest::newRow("online") << int(Model::Online) << true << false << paired;
        QTest::newRow("running") << int(Model::Running) << true << false << paired;
        QTest::newRow("not paired") << int(Model::NotPaired) << true << false << unpaired;
        QTest::newRow("off") << int(Model::Off) << true << false << QStringList{"Wake"} + always;
        QTest::newRow("waking") << int(Model::Off) << true << true << QStringList{"Wake (disabled)"} + always;
        QTest::newRow("off, can't wake") << int(Model::Off) << false << false << always;
        // As today: by whether it is paired
        QTest::newRow("unsupported, paired") << int(Model::Unsupported) << true << false << paired;
        QTest::newRow("unsupported, not paired") << int(Model::Unsupported) << true << false << unpaired;
    }

    void menuEntries()
    {
        QFETCH(int, card);
        QFETCH(bool, wakeable);
        QFETCH(bool, waking);
        QFETCH(QStringList, entries);
        FakePc pc{"u-a", "Attic", card};
        pc.wakeable = wakeable;
        pc.waking = waking;
        // Only an unsupported PC's card doesn't say it
        pc.paired = qstrcmp(QTest::currentDataTag(), "unsupported, paired") == 0;
        consoles().reset({pc});
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.click(part(stage, "u-a", "more"));
        stage.settle();
        QCOMPARE(menuTexts(stage), entries);
    }

    void menuActions()
    {
        static const QHash<QString, QString> names = {
            {"Show all games", "showAll"}, {"Wake", "wake"}, {"Pair with a PIN", "pin"},
            {"Pair with a one-time password", "otp"}, {"Test connection", "speed"}, {"Check blocked ports", "ports"},
            {"Rename", "rename"}, {"Details", "details"}, {"Remove (danger)", "delete"}};
        QSet<QString> seen;
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        for (Model::CardState card : {Model::Online, Model::NotPaired, Model::Off}) {
            QStringList texts{""};
            for (int i = 0; i < texts.size(); i++) {
                consoles().change("u-den", [&](FakePc& pc) { pc.card = card; pc.waking = false; });
                stage.focus(part(stage, "u-den", "more"));
                stage.key(Qt::Key_Return);
                stage.settle();
                texts = menuTexts(stage);
                QVERIFY(!texts.isEmpty());
                for (int down = 0; down < i; down++) {
                    stage.key(Qt::Key_Down);
                }
                stage.key(Qt::Key_Return);
                QVERIFY(names.contains(texts[i]));
                QCOMPARE(stage.takeLog(), names[texts[i]] + " u-den;");
                seen += texts[i];
            }
        }
        QCOMPARE(seen.size(), names.size());
    }

    void menuFourWays()
    {
        consoles().setCard("u-den", Model::Off);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QStringList entries = {"Wake", "Check blocked ports", "Rename", "Details", "Remove (danger)"};
        for (const QString& name : {QString("card"), QString("wake"), QString("more")}) {
            for (const QString& way : {QString("press"), QString("right click"), QString("long press"), QString("menu key")}) {
                if (way == "press" && name != "more") {
                    continue;
                }
                // From another card
                stage.focus(part(stage, "u-attic", "card"));
                QQuickItem* target = part(stage, "u-den", name);
                const QPoint point = name == "card" ? Stage::rect(target).topLeft().toPoint() + QPoint(90, 20)
                                                    : Stage::rect(target).center().toPoint();
                if (way == "press") {
                    stage.click(target);
                } else if (way == "right click") {
                    QTest::mouseClick(stage.window, Qt::RightButton, Qt::NoModifier, point);
                } else if (way == "long press") {
                    QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, point);
                    QTRY_VERIFY(menuIsOpen(stage));
                    QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, point);
                } else {
                    stage.focus(target);
                    controllerKey(stage, Qt::Key_Menu);
                }
                stage.settle();
                const QByteArray what = (name + ", " + way).toUtf8();
                QVERIFY2(menuTexts(stage) == entries, what);
                stage.key(Qt::Key_Down);
                stage.key(Qt::Key_Down);
                stage.key(Qt::Key_Return);
                QCOMPARE(stage.takeLog(), QString("rename u-den;"));
                QVERIFY2(place(stage).startsWith("u-den/"), what + " leaves the focus on " + place(stage).toUtf8());
            }
        }
        // And removal has a key of its own
        for (const char* name : {"card", "wake", "more"}) {
            stage.focus(part(stage, "u-den", name));
            stage.key(Qt::Key_Delete);
            QCOMPARE(stage.takeLog(), QString("delete u-den;"));
            stage.repeatKey(Qt::Key_Delete);
            QCOMPARE(stage.takeLog(), QString());
        }
    }

    // Each opens for its own PC, also when the list changes under it
    void menuKeepsItsPc()
    {
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(part(stage, "u-den", "card"));
        stage.key(Qt::Key_Menu);
        stage.settle();
        QList<FakePc> pcs = consoles().pcs();
        pcs.prepend({"u-new", "Aardvark", Model::Online});
        consoles().reset(pcs);
        stage.settle();
        QVERIFY(menuIsOpen(stage));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("showAll u-den;"));
        QCOMPARE(place(stage), QString("u-den/card"));

        // Of a PC that goes away it closes
        stage.key(Qt::Key_Menu);
        stage.settle();
        QVERIFY(menuIsOpen(stage));
        consoles().remove("u-den");
        stage.settle();
        QVERIFY(!menuIsOpen(stage));
        QCOMPARE(place(stage), QString("u-shed/card"));
        QVERIFY(stage.hasRing(stage.focused()));
        QCOMPARE(stage.takeLog(), QString());

        // Of another one it stays
        stage.key(Qt::Key_Menu);
        stage.settle();
        consoles().remove("u-attic");
        stage.settle();
        QVERIFY(menuIsOpen(stage));
        stage.key(Qt::Key_Escape);
        QCOMPARE(place(stage), QString("u-shed/card"));
    }

    void wakeOnce()
    {
        consoles().setCard("u-den", Model::Off);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* wake = part(stage, "u-den", "wake");
        const auto text = [&] { return wake->property("text").toString(); };
        QCOMPARE(text(), QString("Wake"));
        for (const bool byKeyboard : {false, true}) {
            if (byKeyboard) {
                stage.focus(wake);
                stage.key(Qt::Key_Return);
                stage.repeatKey(Qt::Key_Return);
            } else {
                stage.click(wake);
                stage.click(wake);
            }
            QCOMPARE(stage.takeLog(), QString("wake u-den;"));
            QCOMPARE(consoles().takeCalls(), QStringList{"wake u-den"});
            QCOMPARE(text(), QString("Waking…"));
            QVERIFY(!wake->isEnabled());
            // A disabled button can't keep the focus
            QCOMPARE(place(stage), QString("u-den/card"));
            QCOMPARE(stage.hasRing(stage.focused()), byKeyboard);
            stage.click(wake);
            QCOMPARE(stage.takeLog(), QString());

            // Its place opens the menu as the rest of the card does
            const QPoint point = Stage::rect(wake).center().toPoint();
            for (Qt::MouseButton button : {Qt::RightButton, Qt::LeftButton}) {
                QTest::mousePress(stage.window, button, Qt::NoModifier, point);
                if (button == Qt::RightButton) {
                    QTest::mouseRelease(stage.window, button, Qt::NoModifier, point);
                }
                QTRY_VERIFY(menuIsOpen(stage));
                if (button == Qt::LeftButton) {
                    QTest::mouseRelease(stage.window, button, Qt::NoModifier, point);
                }
                stage.settle();
                QCOMPARE(menuTexts(stage).value(0), QString("Wake (disabled)"));
                stage.key(Qt::Key_Escape);
                QCOMPARE(place(stage), QString("u-den/card"));
                QCOMPARE(stage.takeLog(), QString());
            }

            // After the 60 seconds
            consoles().wakingEnds("u-den");
            QCOMPARE(text(), QString("Wake"));
            QVERIFY(wake->isEnabled());
        }

        // It comes online while the button has the focus
        stage.focus(wake);
        consoles().setCard("u-den", Model::Online);
        QVERIFY(!wake->isVisible());
        QCOMPARE(place(stage), QString("u-den/card"));
        consoles().setCard("u-den", Model::Off);
        QCOMPARE(text(), QString("Wake"));
        QVERIFY(wake->isEnabled());
    }

    void listChangesUnderFocus_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("byKeyboard");
        QTest::newRow("card") << "card" << true;
        QTest::newRow("card by mouse") << "card" << false;
        QTest::newRow("dots") << "more" << true;
    }

    void listChangesUnderFocus()
    {
        QFETCH(QString, name);
        QFETCH(bool, byKeyboard);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* den = part(stage, "u-den", name);
        if (byKeyboard) {
            stage.focus(den);
        } else {
            stage.click(den);
        }
        QCOMPARE(place(stage), "u-den/" + name);
        const auto same = [&] {
            stage.settle();
            return stage.focused() == den && part(stage, "u-den", name) == den && stage.hasRing(den) == byKeyboard;
        };

        // The answers of every few seconds
        consoles().change("u-den", [](FakePc&) {});
        QVERIFY(same());
        // One is found, in front
        QList<FakePc> pcs = consoles().pcs();
        pcs.prepend({"u-new", "Aardvark", Model::Online});
        consoles().reset(pcs);
        QVERIFY(same());
        QCOMPARE(Stage::rect(stage.item("u-new")).topLeft(), QPointF(28, Stage::rect(stage.item("u-attic")).top()));
        // It is renamed to the end
        consoles().renameComputer(consoles().indexOf("u-den"), "Zoo");
        QVERIFY(same());
        QCOMPARE(part(stage, "u-den", "name")->property("text").toString(), QString("Zoo"));
        QVERIFY(Stage::rect(stage.item("u-den")).top() > Stage::rect(stage.item("u-shed")).top());
        consoles().insert(0, {"u-row", "Aa", Model::Online});
        QVERIFY(same());
        consoles().remove("u-attic");
        QVERIFY(same());

        // Aa, Aardvark, Shed, Zoo: it goes, and it was the last
        consoles().remove("u-den");
        stage.settle();
        QCOMPARE(place(stage), QString("u-shed/card"));
        QCOMPARE(stage.hasRing(stage.focused()), byKeyboard);
        // From the middle: what takes its place
        stage.focus(part(stage, "u-new", "card"));
        consoles().remove("u-new");
        stage.settle();
        QCOMPARE(place(stage), QString("u-shed/card"));
        // By a reset, too
        consoles().reset({{"u-row", "Aa", Model::Online}, {"u-x", "Xerxes", Model::Online}});
        stage.settle();
        QCOMPARE(place(stage), QString("u-x/card"));
        consoles().reset({});
        stage.settle();
        QCOMPARE(place(stage), QString("addConsole"));
        QCOMPARE(stage.takeLog(), QString(byKeyboard ? "" : "chosen u-den;"));
    }

    void severalRemovedAtOnce_data()
    {
        QTest::addColumn<QStringList>("before");
        QTest::addColumn<QString>("focused");
        QTest::addColumn<QStringList>("after");
        QTest::addColumn<QString>("expected");
        const QStringList all = {"u-a", "u-b", "u-c", "u-d", "u-e", "u-f"};
        QTest::newRow("also those above") << all << "u-c" << QStringList(all.mid(3)) << "u-d";
        QTest::newRow("also some above") << all << "u-d" << QStringList{"u-b", "u-e", "u-f"} << "u-e";
        QTest::newRow("also those below") << all << "u-c" << QStringList(all.mid(0, 2)) << "u-b";
        QTest::newRow("and one found above") << QStringList{"u-b", "u-c", "u-d"} << "u-c"
                                             << QStringList{"u-a", "u-b", "u-d"} << "u-d";
    }

    void severalRemovedAtOnce()
    {
        QFETCH(QStringList, before);
        QFETCH(QString, focused);
        QFETCH(QStringList, after);
        QFETCH(QString, expected);
        const auto pcs = [](const QStringList& uuids) {
            QList<FakePc> list;
            for (const QString& uuid : uuids) {
                list += FakePc{uuid, uuid, Model::Online};
            }
            return list;
        };
        consoles().reset(pcs(before));
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(part(stage, focused, "card"));
        consoles().reset(pcs(after));
        stage.settle();
        QCOMPARE(place(stage), expected + "/card");
        QVERIFY(stage.hasRing(stage.focused()));
    }

    // The program is in the background, as during a stream, or the focus is in another part of the screen
    void changesWhileAway_data()
    {
        QTest::addColumn<bool>("background");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("change");
        QTest::addColumn<bool>("byKeyboard");
        for (const bool background : {true, false}) {
            const char* away = background ? "background" : "elsewhere";
            QTest::addRow("%s, online", away) << background << "wake" << "online" << true;
            QTest::addRow("%s, waking", away) << background << "wake" << "waking" << true;
            QTest::addRow("%s, removed", away) << background << "wake" << "removed" << true;
            QTest::addRow("%s, card removed", away) << background << "card" << "removed" << true;
            QTest::addRow("%s, all removed", away) << background << "card" << "all removed" << true;
        }
        QTest::newRow("background, by mouse") << true << "more" << "removed" << false;
    }

    void changesWhileAway()
    {
        QFETCH(bool, background);
        QFETCH(QString, name);
        QFETCH(QString, change);
        QFETCH(bool, byKeyboard);
        consoles().setCard("u-den", Model::Off);
        Stage stage(page(28, R"(
            KitFocusArea {
                y: 500; width: 300; height: 60
                KitButton { objectName: "outside"; text: "Outside" }
            })"));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        if (byKeyboard) {
            stage.focus(part(stage, "u-den", name));
        } else {
            stage.click(part(stage, "u-den", name));
            stage.key(Qt::Key_Escape);
        }
        QCOMPARE(place(stage), "u-den/" + name);
        if (background) {
            setActive(stage, false);
            QVERIFY(!stage.focused());
        } else {
            stage.focus(stage.item("outside"));
        }

        if (change == "online") {
            consoles().setCard("u-den", Model::Online);
        } else if (change == "waking") {
            consoles().change("u-den", [](FakePc& pc) { pc.waking = true; });
        } else if (change == "removed") {
            consoles().remove("u-den");
        } else {
            consoles().reset({});
        }
        stage.settle();
        // Not taken from where it is
        QCOMPARE(place(stage), QString(background ? "" : "outside"));

        if (background) {
            setActive(stage, true);
        } else {
            stage.item("area")->forceActiveFocus(Qt::TabFocusReason);
        }
        stage.settle();
        const QString next = change == "all removed" ? "addConsole" : change == "removed" ? "u-shed/card" : "u-den/card";
        QCOMPARE(place(stage), next);
        QCOMPARE(stage.hasRing(stage.focused()), byKeyboard);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), next == "addConsole" ? QString("add;") : "chosen " + next.section('/', 0, 0) + ";");
    }

    // What has the focus elsewhere keeps it
    void changesDontTakeTheFocus()
    {
        consoles().setCard("u-den", Model::Off);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("addConsole"));
        consoles().setCard("u-den", Model::Online);
        consoles().remove("u-den");
        consoles().reset(sevenPcs());
        stage.settle();
        QCOMPARE(place(stage), QString("addConsole"));
    }

    void longNames_data()
    {
        QTest::addColumn<bool>("italian");
        QTest::addColumn<int>("width");
        for (const bool italian : {false, true}) {
            for (int width : {1280, 756, 386}) {
                QTest::addRow("%s %d", italian ? "Italian" : "English", width) << italian << width;
            }
        }
    }

    void longNames()
    {
        QFETCH(bool, italian);
        QFETCH(int, width);
        CardsInItalian translator;
        if (italian) {
            QCoreApplication::installTranslator(&translator);
        }
        QList<FakePc> pcs = sevenPcs();
        const QString name = "The computer in the living room behind the big green sofa ok";
        QCOMPARE(name.size(), 60);
        for (FakePc& pc : pcs) {
            pc.name = name;
        }
        pcs[0].runningGame = "Star Courier: The Long Way Home, Game of the Year Edition";
        FakePc waking{"u-8", QString(60, 'W'), Model::Off};
        waking.waking = true;
        pcs += waking;
        consoles().reset(pcs);
        Stage stage(page(), QSize(width, 600));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        if (italian) {
            QCOMPARE(part(stage, "u-3", "state")->property("text").toString(), QString("Niente rete: faccio il morto."));
        }
        for (const FakePc& pc : pcs) {
            const QRectF card = Stage::rect(stage.item(pc.uuid));
            // Level with the others in the row, however many lines each has
            for (const char* what : {"name", "dot", "more"}) {
                QCOMPARE(Stage::rect(part(stage, pc.uuid, what)).top() - card.top(),
                         Stage::rect(part(stage, "u-1", what)).top() - Stage::rect(stage.item("u-1")).top());
            }
            QList<QRectF> places;
            for (const char* what : {"name", "dot", "state", "wake", "more"}) {
                QQuickItem* item = part(stage, pc.uuid, what);
                if (!item->isVisible()) {
                    continue;
                }
                const QRectF place = Stage::rect(item);
                QVERIFY2(card.contains(place), what);
                for (const QRectF& other : places) {
                    QVERIFY2(!place.intersects(other), what);
                }
                places += place;
            }
            QQuickItem* words = part(stage, pc.uuid, "name");
            QVERIFY(words->property("truncated").toBool());
            QCOMPARE(words->property("lineCount").toInt(), 1);
            QCOMPARE(QAccessible::queryAccessibleInterface(part(stage, pc.uuid, "card"))->text(QAccessible::Name), pc.name);
            verifyNothingCut(part(stage, pc.uuid, "state"));
            verifyNothingCut(part(stage, pc.uuid, "wake"));
        }
        const auto heading = [](QQuickItem* item) { return item->property("level").toInt() == 1; };
        QVERIFY(!Stage::rect(stage.find(heading)).intersects(Stage::rect(stage.item("addConsole"))));
        verifyNothingCut(stage.find(heading));
        stage.savePicture(QString("consoles-long-%1-%2").arg(italian ? "it" : "en").arg(width));
    }

    void readsAloud()
    {
        consoles().setCard("u-den", Model::Off);
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto reader = [&](const char* uuid, const char* name) {
            return QAccessible::queryAccessibleInterface(part(stage, uuid, name));
        };
        QVERIFY(reader("u-attic", "card")->state().selected);
        QVERIFY(!reader("u-den", "card")->state().selected);
        QCOMPARE(reader("u-den", "more")->text(QAccessible::Name), QString("More actions"));
        QCOMPARE(reader("u-den", "more")->text(QAccessible::Description), QString("Den"));
        QCOMPARE(reader("u-den", "wake")->text(QAccessible::Name), QString("Wake"));
        QCOMPARE(reader("u-den", "wake")->text(QAccessible::Description), QString("Den"));
    }

    void pictures()
    {
        consoles().reset({{"u-1", "Living-room PC", Model::Running, "Star Courier"}, {"u-2", "Game VM", Model::Online},
                          {"u-3", "Office PC", Model::Off}});
        {
            Stage stage(page());
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            stage.host->setProperty("chosenUuid", "u-1");
            stage.savePicture("consoles");
            stage.focus(part(stage, "u-1", "card"));
            stage.savePicture("consoles-focus-selected");
            stage.focus(part(stage, "u-2", "card"));
            stage.savePicture("consoles-focus-other");
            stage.focus(part(stage, "u-1", "more"));
            stage.key(Qt::Key_Return);
            stage.savePicture("consoles-menu");
            stage.key(Qt::Key_Escape);
            stage.focus(part(stage, "u-3", "wake"));
            stage.savePicture("consoles-focus-wake");
            stage.key(Qt::Key_Return);
            stage.savePicture("consoles-waking");
        }
        consoles().reset(sevenPcs());
        Stage stage(page());
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.savePicture("consoles-all-states");
    }
};

SETTINGS_TEST_MAIN(TestConsoles)
#include "tst_consoles.moc"
