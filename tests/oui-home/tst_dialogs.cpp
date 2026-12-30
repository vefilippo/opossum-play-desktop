#include "hometest.h"

#include <QAccessible>
#include <QClipboard>
#include <QDesktopServices>

#include "nothingcut.h"
#include "quietwindow.h"

// ConsoleDialogs.qml: what the home screen asks and says about a console

// Takes the web addresses that the app would open in the browser
class FakeBrowser : public QObject
{
    Q_OBJECT

public:
    FakeBrowser() { QDesktopServices::setUrlHandler("https", this, "open"); }
    ~FakeBrowser() override { QDesktopServices::unsetUrlHandler("https"); }

    QStringList opened;

public slots:
    void open(const QUrl& url) { opened += url.toString(); }
};

// A page with two buttons and the dialogs. "Opener" has the focus.
class DialogStage : public Stage
{
public:
    DialogStage()
        : Stage(Stage::Qml{
              "property alias dialogs: dialogs\n"
              "KitFocusArea {\n"
              "    id: stackView; anchors.fill: parent; focus: true\n"
              "    KitButton { objectName: 'other'; text: 'Other'; onClicked: window.log += 'other ' }\n"
              "    KitButton { objectName: 'opener'; text: 'Opener'; y: 100; onClicked: window.log += 'opener ' }\n"
              "}\n"
              "ConsoleDialogs { id: dialogs; computerModel: testConsoles; onPaired: uuid => window.log += 'paired ' + uuid + ' ' }\n",
              "import \"qrc:/gui/home\"\n"})
    {
        if (ready()) {
            dialogs = host->property("dialogs").value<QObject*>();
            item("opener")->forceActiveFocus(Qt::TabFocusReason);
        }
    }

    void call(const char* function, const QString& uuid)
    {
        QVERIFY(QMetaObject::invokeMethod(dialogs, function, Q_ARG(QVariant, uuid)));
        settle();
    }

    void call(const char* function)
    {
        QVERIFY(QMetaObject::invokeMethod(dialogs, function));
        settle();
    }

    // The names of the open dialogs
    QString open() const
    {
        QStringList names;
        const QList<QObject*> children = dialogs->findChildren<QObject*>();
        for (QObject* child : children) {
            if (child->inherits("QQuickPopup") && child->property("visible").toBool()) {
                names += child->objectName();
            }
        }
        names.sort();
        return names.join(' ');
    }

    QString title(const QString& name) const { return dialogs->findChild<QObject*>(name)->property("title").toString(); }
    QString message(const QString& name) const { return dialogs->findChild<QObject*>(name)->property("message").toString(); }
    int attempt() const { return dialogs->property("attempt").toInt(); }

    void type(const QString& text)
    {
        for (const QChar& c : text) {
            QTest::keyClick(window, c.toLatin1());
        }
    }

    void press(const QString& text)
    {
        settle();
        click(control(text));
        settle();
    }

    void drag(QPoint from, QPoint way)
    {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 4; step++) {
            QTest::mouseMove(window, from + way * step / 4);
        }
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + way);
        settle();
    }

    QObject* dialogs = nullptr;
};

#define READY(stage) QVERIFY2(stage.ready() && stage.dialogs, qPrintable(stage.error()))

class TestDialogs : public HomeTest
{
    Q_OBJECT

    // From Theme.qml
    inline static const QColor s_Text{"#FBF4E9"};
    inline static const QColor s_Muted{"#C4B2BD"};
    inline static const QColor s_Danger{"#FF8F4D"};

    void useApollo(const QString& uuid)
    {
        consoles().change(uuid, [](FakePc& pc) { pc.apolloVersion = "0.4.6"; pc.card = FakeComputerModel::NotPaired; });
    }

    // The one-time password form, filled in and sent with the keys
    static void sendOtp(DialogStage& stage, const QString& uuid, const QString& pin)
    {
        stage.call("pairWithOtp", uuid);
        stage.type(pin);
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.open(), QString("otpBusyDialog"));
    }

    static QUrl fakeSpeedTestDialog()
    {
        return QUrl::fromLocalFile(QFINDTESTDATA("../oui-settings/FakeSpeedTestDialog.qml"));
    }

    // The app's own dialog, up to the test that runs
    static void startSpeedTest(DialogStage& stage)
    {
        stage.call("speedTest", "u-den");
        QCOMPARE(stage.open(), QString("speedTestDialog"));
        QCOMPARE(stage.focused(), stage.control("Start"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focused(), stage.control("Cancel"));
        QCOMPARE(FakeSpeedTest::s_Started, QStringList{"u-den"});
    }

    // The text that says exactly this, if it can be seen
    static QQuickItem* shows(const Stage& stage, const QString& text)
    {
        return stage.find([&](QQuickItem* item) {
            return item->isVisible() && item->inherits("QQuickText") && item->property("text").toString() == text;
        });
    }

    static QColor colour(const Stage& stage, const QString& text)
    {
        QQuickItem* item = shows(stage, text);
        return item ? item->property("color").value<QColor>() : QColor();
    }

    static QString fonts() { return QFINDTESTDATA("../../app/res/fonts"); }

    static QQuickItem* scrollerOf(QQuickItem* item)
    {
        while (item && !item->inherits("QQuickFlickable")) {
            item = item->parentItem();
        }
        return item;
    }

    // Without its headings' looks
    static QString plainText(QQuickItem* text)
    {
        QString plain;
        QMetaObject::invokeMethod(text, "getText", Q_RETURN_ARG(QString, plain), Q_ARG(int, 0), Q_ARG(int, text->property("length").toInt()));
        return plain.replace(QChar::LineSeparator, '\n');
    }

    void setLongDetails(const QString& uuid)
    {
        QStringList lines;
        for (int i = 0; i < 60; i++) {
            lines += QString("Line %1 <b>").arg(i);
        }
        consoles().change(uuid, [&](FakePc& pc) { pc.details = lines.join('\n'); });
    }

private slots:
    void pairChoosesTheWay()
    {
        DialogStage stage;
        READY(stage);
        stage.call("pair", "u-shed");
        QCOMPARE(stage.open(), QString("pinDialog"));
        QCOMPARE(consoles().takeCalls(), QStringList{"pair u-shed 0427"});
        QCOMPARE(stage.title("pinDialog"), QString("Pair Shed"));
        stage.savePicture("pin");
        verifyNothingCut(stage.window->contentItem());

        // The figures all have the same room, whatever they are
        QStringList figures;
        QSet<int> widths;
        const QList<QQuickItem*> cells = stage.item("pin")->childItems();
        for (QQuickItem* cell : cells) {
            if (!cell->property("text").toString().isEmpty()) {
                figures += cell->property("text").toString();
                widths += qRound(cell->width());
            }
        }
        QCOMPARE(figures.join(""), QString("0427"));
        QCOMPARE(widths.size(), 1);
        stage.key(Qt::Key_Escape);

        useApollo("u-shed");
        stage.call("pair", "u-shed");
        QCOMPARE(stage.open(), QString("otpDialog"));
        QCOMPARE(consoles().takeCalls(), QStringList());
        stage.savePicture("otp");
        verifyNothingCut(stage.window->contentItem());
        stage.key(Qt::Key_Escape);

        // The menu offers both for each PC
        stage.call("pairWithPin", "u-shed");
        QCOMPARE(stage.open(), QString("pinDialog"));
        stage.key(Qt::Key_Escape);
        consoles().change("u-shed", [](FakePc& pc) { pc.apolloVersion = ""; });
        stage.call("pairWithOtp", "u-shed");
        QCOMPARE(stage.open(), QString("otpDialog"));
    }

    void pinDialogCloses()
    {
        DialogStage stage;
        READY(stage);
        stage.call("pair", "u-shed");
        consoles().finishPairing("u-shed");
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.takeLog(), QString("paired u-shed "));

        consoles().setCard("u-shed", FakeComputerModel::NotPaired);
        stage.call("pair", "u-shed");
        consoles().finishPairing("u-shed", "The PIN entered on the PC didn't match. Try again.");
        QCOMPARE(stage.open(), QString("errorDialog"));
        QCOMPARE(stage.title("errorDialog"), QString("Shed wasn't paired"));
        QCOMPARE(stage.message("errorDialog"), QString("The PIN entered on the PC didn't match. Try again."));
        stage.savePicture("pairingFailed");
        verifyNothingCut(stage.window->contentItem());
    }

    // An error leads back to where the user was
    void triesAgain()
    {
        DialogStage stage;
        READY(stage);
        sendOtp(stage, "u-shed", "1234");
        consoles().finishPairing("u-shed", "No");
        stage.settle();
        QCOMPARE(stage.open(), QString("errorDialog"));
        stage.press("Try again");
        QCOMPARE(stage.open(), QString("otpDialog"));
        QCOMPARE(stage.focusedName(), QString("otpPin"));
        QVERIFY(stage.hasRing(stage.focused()));
        // A one-time password works once
        QCOMPARE(stage.focused()->property("text").toString(), QString());
        stage.key(Qt::Key_Escape);
        consoles().takeCalls();

        stage.call("pairWithPin", "u-shed");
        consoles().finishPairing("u-shed", "No");
        stage.settle();
        consoles().pin = "9999";
        stage.press("Try again");
        QCOMPARE(stage.open(), QString("pinDialog"));
        QCOMPARE(consoles().takeCalls(), (QStringList{"pair u-shed 0427", "pair u-shed 9999"}));
        consoles().finishPairing("u-shed");
        QCOMPARE(stage.takeLog(), QString("paired u-shed "));

        // Not after other errors
        stage.call("explainUnsupported", "u-shed");
        QVERIFY(!stage.control("Try again"));
        QVERIFY(!stage.control("Close"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.open(), QString());
        QCOMPARE(consoles().takeCalls(), QStringList());
    }

    void lateAnswerIgnored()
    {
        consoles().setCard("u-attic", FakeComputerModel::NotPaired);
        DialogStage stage;
        READY(stage);
        stage.call("pair", "u-attic");
        stage.press("Cancel");
        QCOMPARE(stage.open(), QString());

        // Neither answer matters while no dialog is open
        consoles().finishPairing("u-attic", "Late");
        QCOMPARE(stage.open(), QString());
        stage.call("pair", "u-attic");
        stage.key(Qt::Key_Escape);
        consoles().finishPairing("u-attic");
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.takeLog(), QString());

        consoles().setCard("u-attic", FakeComputerModel::NotPaired);
        stage.call("pair", "u-attic");
        stage.key(Qt::Key_Escape);
        stage.call("pair", "u-shed");
        consoles().finishPairing("u-attic", "Late");
        QCOMPARE(stage.open(), QString("pinDialog"));
        QCOMPARE(stage.title("pinDialog"), QString("Pair Shed"));
        consoles().finishPairing("u-attic");
        QCOMPARE(stage.open(), QString("pinDialog"));
        QCOMPARE(stage.takeLog(), QString());
        consoles().finishPairing("u-shed");
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.takeLog(), QString("paired u-shed "));
    }

    // Both attempts are for the same PC, in all orders of their answers
    void lateAnswerOfTheSamePc()
    {
        DialogStage stage;
        READY(stage);
        useApollo("u-shed");
        stage.call("pairWithPin", "u-shed");
        const int first = stage.attempt();
        QVERIFY(first != 0);
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.attempt(), 0);

        // Not in the form of the second one either
        stage.call("pairWithOtp", "u-shed");
        consoles().finishPairing("u-shed", "Late", first);
        QCOMPARE(stage.open(), QString("otpDialog"));
        stage.key(Qt::Key_Escape);

        sendOtp(stage, "u-shed", "1234");
        const int second = stage.attempt();
        QVERIFY(second != first && second != 0);
        consoles().finishPairing("u-shed", "Late", first);
        QCOMPARE(stage.open(), QString("otpBusyDialog"));

        // The running one fails while the first is still out
        const QString message = "No";
        consoles().finishPairing("u-shed", "No", second);
        QCOMPARE(stage.open(), QString("errorDialog"));
        QCOMPARE(stage.message("errorDialog"), message);
        consoles().finishPairing("u-shed", "Late", first);
        QCOMPARE(stage.message("errorDialog"), message);
        stage.key(Qt::Key_Escape);

        // A late success is one
        sendOtp(stage, "u-shed", "1234");
        const int third = stage.attempt();
        consoles().finishPairing("u-shed", QString(), first);
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.takeLog(), QString("paired u-shed "));
        consoles().finishPairing("u-shed", "Already paired", third);
        QCOMPARE(stage.open(), QString());

        // Also while the form is open, or the error of the last one: neither has a use any more
        for (const bool failed : {false, true}) {
            consoles().setCard("u-shed", FakeComputerModel::NotPaired);
            if (failed) {
                sendOtp(stage, "u-shed", "1234");
                consoles().finishPairing("u-shed", "No");
            } else {
                stage.call("pairWithOtp", "u-shed");
            }
            QVERIFY(!stage.open().isEmpty());
            consoles().finishPairing("u-shed", QString(), first);
            QCOMPARE(stage.open(), QString());
            QCOMPARE(stage.takeLog(), QString("paired u-shed "));
        }
    }

    void otpNeedsFourDigits()
    {
        DialogStage stage;
        READY(stage);
        useApollo("u-shed");
        stage.call("pair", "u-shed");
        QCOMPARE(stage.focusedName(), QString("otpPin"));
        QCOMPARE(stage.control("Pair")->isEnabled(), false);
        stage.type("12a");
        QCOMPARE(stage.item("otpPin")->property("text").toString(), QString("12"));
        stage.type("4");
        QCOMPARE(stage.control("Pair")->isEnabled(), false);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedName(), QString("otpPin"));
        // The passphrase can't send it either
        stage.focus(stage.item("otpPassphrase"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.open(), QString("otpDialog"));
        QCOMPARE(consoles().takeCalls(), QStringList());

        stage.focus(stage.item("otpPin"));
        stage.key(Qt::Key_End);
        stage.type("07");
        QCOMPARE(stage.item("otpPin")->property("text").toString(), QString("1240"));
        QCOMPARE(stage.control("Pair")->isEnabled(), true);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedName(), QString("otpPassphrase"));
        stage.type("pass");
        stage.savePicture("otpFilled");
        stage.key(Qt::Key_Return);
        QCOMPARE(consoles().takeCalls(), QStringList{"otp u-shed 1240 pass"});
        stage.settle();
        QCOMPARE(stage.open(), QString("otpBusyDialog"));
        stage.savePicture("otpBusy");
        verifyNothingCut(stage.window->contentItem());
        consoles().finishPairing("u-shed");
        QCOMPARE(stage.takeLog(), QString("paired u-shed "));

        // The next one starts empty
        consoles().setCard("u-shed", FakeComputerModel::NotPaired);
        stage.call("pair", "u-shed");
        QCOMPARE(stage.item("otpPin")->property("text").toString(), QString());
        QCOMPARE(stage.item("otpPassphrase")->property("text").toString(), QString());
    }

    void secondPressDoesNotCancel_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char* kind : {"otpBusyDialog", "pinDialog", "addBusyDialog", "portsDialog"}) {
            QTest::newRow(kind) << kind;
        }
    }

    void secondPressDoesNotCancel()
    {
        QFETCH(QString, kind);
        DialogStage stage;
        READY(stage);
        // Without letting events run after what opens it
        const auto start = [&] {
            if (kind == "otpBusyDialog") {
                stage.call("pairWithOtp", "u-shed");
                stage.type("1234");
                stage.key(Qt::Key_Return);
                stage.key(Qt::Key_Return);
            } else if (kind == "pinDialog") {
                QMetaObject::invokeMethod(stage.dialogs, "pairWithPin", Q_ARG(QVariant, "u-shed"));
            } else if (kind == "addBusyDialog") {
                stage.call("add");
                stage.type("den");
                stage.key(Qt::Key_Return);
            } else {
                QMetaObject::invokeMethod(stage.dialogs, "checkPorts");
            }
        };
        start();
        // At once, and when the focus had time to settle
        for (int i = 0; i < 2; i++) {
            for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
                stage.key(key);
                QCOMPARE(stage.open(), kind);
            }
            stage.settle();
        }
        QCOMPARE(stage.takeLog(), QString());

        // Cancel is one arrow or one Tab away, and shows that it has the focus
        for (Qt::Key key : {Qt::Key_Down, Qt::Key_Tab}) {
            stage.key(key);
            stage.settle();
            QVERIFY(stage.focused() && stage.focused() == stage.control("Cancel"));
            QVERIFY(stage.hasRing(stage.focused()));
            stage.key(Qt::Key_Return);
            stage.settle();
            QCOMPARE(stage.open(), QString());
            start();
            stage.settle();
            QCOMPARE(stage.open(), kind);
        }
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.open(), QString());
    }

    void actsOnItsPc_data()
    {
        QTest::addColumn<QString>("function");
        QTest::addColumn<QString>("change");
        QTest::addColumn<QString>("call");
        const QList<QPair<QString, QString>> functions = {
            {"rename", "rename u-shed New"}, {"remove", "delete u-shed"}, {"pairWithOtp", "otp u-shed 1234"}};
        for (const auto& function : functions) {
            for (const char* change : {"reset", "sorted", "shortened"}) {
                QTest::newRow(qPrintable(function.first + " " + change)) << function.first << change << function.second;
            }
        }
    }

    void actsOnItsPc()
    {
        QFETCH(QString, function);
        QFETCH(QString, change);
        QFETCH(QString, call);
        DialogStage stage;
        READY(stage);
        stage.call(function.toLatin1(), "u-shed");
        QVERIFY(!stage.open().isEmpty());

        if (change == "reset") {
            consoles().reset({{"u-abc", "Abc"}, {"u-shed", "Shed", FakeComputerModel::NotPaired}, {"u-attic", "Attic"}, {"u-zoo", "Zoo"}});
        } else if (change == "sorted") {
            consoles().reset({{"u-shed", "A shed", FakeComputerModel::NotPaired}, {"u-attic", "Attic"}, {"u-den", "Den"}});
        } else {
            consoles().remove("u-attic");
        }
        stage.settle();
        if (function == "rename") {
            stage.key(Qt::Key_A, Qt::ControlModifier);
            stage.type("New");
            stage.press("Rename");
        } else if (function == "remove") {
            QCOMPARE(stage.title("removeDialog"), QString(change == "sorted" ? "Remove A shed?" : "Remove Shed?"));
            stage.press("Remove");
        } else {
            stage.type("1234");
            stage.press("Pair");
        }
        QCOMPARE(consoles().takeCalls(), QStringList{call});
    }

    void goneMeanwhile_data()
    {
        QTest::addColumn<QString>("function");
        QTest::addColumn<bool>("byRow");
        for (const char* function : {"pairWithPin", "pairWithOtp", "sent", "rename", "remove", "details", "speedTest", "explainUnsupported"}) {
            QTest::newRow(function) << function << true;
            QTest::newRow(qPrintable(QString(function) + ", reset")) << function << false;
        }
    }

    void goneMeanwhile()
    {
        QFETCH(QString, function);
        QFETCH(bool, byRow);
        DialogStage stage;
        READY(stage);
        stage.dialogs->setProperty("speedTestDialog", fakeSpeedTestDialog());
        if (function == "sent") {
            sendOtp(stage, "u-shed", "1234");
        } else {
            stage.call(function.toLatin1(), "u-shed");
        }
        QVERIFY(!stage.open().isEmpty());
        consoles().takeCalls();

        // Another PC goes: nothing happens
        consoles().remove("u-den");
        QVERIFY(!stage.open().isEmpty());
        if (byRow) {
            consoles().remove("u-shed");
        } else {
            consoles().reset({{"u-attic", "Attic"}});
        }
        stage.settle();
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.focusedName(), QString("opener"));
        QCOMPARE(consoles().takeCalls(), QStringList());
        QVERIFY(fakeGamepads().uiNavMode != 1);

        // Asked for when it is gone already
        for (const char* late : {"pair", "pairWithPin", "pairWithOtp", "rename", "remove", "details", "speedTest", "explainUnsupported"}) {
            stage.call(late, "u-shed");
            QCOMPARE(stage.open(), QString());
        }
        QCOMPARE(consoles().takeCalls(), QStringList());
    }

    void renames()
    {
        DialogStage stage;
        READY(stage);
        stage.call("rename", "u-shed");
        QCOMPARE(stage.focusedName(), QString("newName"));
        QCOMPARE(stage.item("newName")->property("text").toString(), QString("Shed"));
        stage.savePicture("rename");
        verifyNothingCut(stage.window->contentItem());
        // Typing replaces it
        stage.type(" Big shed ");
        stage.key(Qt::Key_Return);
        QCOMPARE(consoles().takeCalls(), QStringList{"rename u-shed Big shed"});
        QCOMPARE(stage.open(), QString());

        stage.call("rename", "u-shed");
        QCOMPARE(stage.item("newName")->property("text").toString(), QString("Big shed"));
        stage.type("x");
        stage.press("Cancel");
        QCOMPARE(consoles().takeCalls(), QStringList());
    }

    void renameWritesNothing_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("empty") << "";
        QTest::newRow("spaces") << "   ";
        QTest::newRow("same") << "Shed";
        QTest::newRow("same with spaces") << " Shed ";
    }

    void renameWritesNothing()
    {
        QFETCH(QString, name);
        DialogStage stage;
        READY(stage);
        stage.call("rename", "u-shed");
        stage.key(Qt::Key_Delete);
        QCOMPARE(stage.item("newName")->property("text").toString(), QString());
        stage.type(name);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.open(), QString());
        QCOMPARE(consoles().takeCalls(), QStringList());
    }

    void removes()
    {
        DialogStage stage;
        READY(stage);
        stage.call("remove", "u-shed");
        stage.savePicture("remove");
        verifyNothingCut(stage.window->contentItem());
        QCOMPARE(stage.title("removeDialog"), QString("Remove Shed?"));
        QVERIFY(stage.message("removeDialog").contains("pair it again"));
        // A hurried Return doesn't
        QVERIFY(stage.focused() == stage.control("Cancel"));
        stage.key(Qt::Key_Return);
        QCOMPARE(consoles().takeCalls(), QStringList());

        stage.call("remove", "u-shed");
        stage.press("Remove");
        QCOMPARE(consoles().takeCalls(), QStringList{"delete u-shed"});
        QCOMPARE(stage.open(), QString());
    }

    void addAnswers_data()
    {
        QTest::addColumn<bool>("success");
        QTest::addColumn<bool>("blocked");
        QTest::addColumn<QString>("message");
        const QString notReached = "Can't reach a console at \"192.168.1.20:47989\". Check that the PC is on and the address is right, then try again.";
        QTest::newRow("reached") << true << false << "";
        QTest::newRow("not reached") << false << false << notReached;
        QTest::newRow("blocked") << false << true << notReached + "\n\nThis network seems to be blocking Opossum Play. Streaming over the Internet may not work while you use it.";
    }

    void addAnswers()
    {
        QFETCH(bool, success);
        QFETCH(bool, blocked);
        QFETCH(QString, message);
        DialogStage stage;
        READY(stage);
        stage.call("add");
        QCOMPARE(stage.focusedName(), QString("address"));
        QCOMPARE(stage.control("Add")->isEnabled(), false);
        stage.savePicture("add");
        verifyNothingCut(stage.window->contentItem());
        stage.type("  ");
        stage.key(Qt::Key_Return);
        QCOMPARE(fakeComputers().calls, QStringList());
        QCOMPARE(stage.open(), QString("addDialog"));
        stage.type("192.168.1.20:47989 ");
        stage.key(Qt::Key_Return);
        QCOMPARE(fakeComputers().calls, QStringList{"add 192.168.1.20:47989"});
        QCOMPARE(stage.open(), QString("addBusyDialog"));
        stage.savePicture("addBusy");
        verifyNothingCut(stage.window->contentItem());

        emit fakeComputers().computerAddCompleted(success, blocked);
        stage.settle();
        QCOMPARE(stage.open(), QString(success ? "" : "errorDialog"));
        if (!success) {
            QCOMPARE(stage.title("errorDialog"), QString("The console wasn't added"));
            QCOMPARE(stage.message("errorDialog"), message);
            stage.savePicture(blocked ? "addBlocked" : "addFailed");
            verifyNothingCut(stage.window->contentItem());
            // A wrong figure is corrected, not typed anew
            stage.press("Try again");
            QCOMPARE(stage.open(), QString("addDialog"));
            QCOMPARE(stage.focusedName(), QString("address"));
            QCOMPARE(stage.focused()->property("text").toString(), QString("192.168.1.20:47989"));
            stage.key(Qt::Key_Backspace);
            stage.key(Qt::Key_Return);
            QCOMPARE(fakeComputers().calls.last(), QString("add 192.168.1.20:4798"));
            emit fakeComputers().computerAddCompleted(true, false);
            stage.call("add");
            QCOMPARE(stage.item("address")->property("text").toString(), QString());
            stage.key(Qt::Key_Escape);
        }
        // An answer nobody waits for
        emit fakeComputers().computerAddCompleted(false, false);
        QCOMPARE(stage.open(), QString());
    }

    // The answers don't say which address they are for
    void addAfterCancel()
    {
        DialogStage stage;
        READY(stage);
        const auto ask = [&](const QString& address) {
            stage.call("add");
            QCOMPARE(stage.item("address")->property("text").toString(), QString());
            stage.type(address);
            stage.key(Qt::Key_Return);
        };
        ask("one");
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.open(), QString());
        ask("two");
        stage.key(Qt::Key_Escape);
        ask("three");
        QCOMPARE(fakeComputers().calls, QStringList{"add one"});
        emit fakeComputers().computerAddCompleted(false, true);
        QCOMPARE(stage.open(), QString("addBusyDialog"));
        QCOMPARE(fakeComputers().calls, (QStringList{"add one", "add three"}));
        emit fakeComputers().computerAddCompleted(false, false);
        QCOMPARE(stage.open(), QString("errorDialog"));
        QVERIFY(stage.message("errorDialog").contains("\"three\""));
        stage.key(Qt::Key_Escape);

        // Cancelled and left at that
        ask("four");
        stage.key(Qt::Key_Escape);
        emit fakeComputers().computerAddCompleted(false, false);
        QCOMPARE(stage.open(), QString());
        ask("five");
        QCOMPARE(fakeComputers().calls.mid(2), (QStringList{"add four", "add five"}));
        emit fakeComputers().computerAddCompleted(true, false);
        QCOMPARE(stage.open(), QString());
    }

    void addsIpv6_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("asked");
        QTest::newRow("short") << "fe80::1" << "[fe80::1]";
        QTest::newRow("loopback") << "::1" << "[::1]";
        QTest::newRow("long") << "2001:DB8:0:1:2:3:4:5" << "[2001:DB8:0:1:2:3:4:5]";
        QTest::newRow("with IPv4") << "::ffff:192.168.1.20" << "[::ffff:192.168.1.20]";
        QTest::newRow("with a zone") << "fe80::1%12" << "[fe80::1%2512]";
        QTest::newRow("in brackets") << "[2001:db8::1]:47989" << "[2001:db8::1]:47989";
        QTest::newRow("IPv4 and port") << "192.168.1.20:47989" << "192.168.1.20:47989";
        QTest::newRow("name and port") << "den:47989" << "den:47989";
        QTest::newRow("name like figures") << "cafe:80" << "cafe:80";
    }

    void addsIpv6()
    {
        QFETCH(QString, typed);
        QFETCH(QString, asked);
        DialogStage stage;
        READY(stage);
        stage.call("add");
        stage.type(typed);
        stage.key(Qt::Key_Return);
        QCOMPARE(fakeComputers().calls, QStringList{"add " + asked});
        // As ComputerManager reads it
        const QUrl url = QUrl::fromUserInput("art://" + asked);
        QVERIFY(url.isValid());
        QCOMPARE(url.scheme(), QString("art"));
        if (typed.count(':') > 1 && !typed.startsWith('[')) {
            QCOMPARE(url.host(), typed.toLower());
            QCOMPARE(url.port(47989), 47989);
        }
        // The message has what was typed
        emit fakeComputers().computerAddCompleted(false, false);
        QVERIFY(stage.message("errorDialog").contains('"' + typed + '"'));
    }

    void portsResults_data()
    {
        QTest::addColumn<int>("result");
        QTest::addColumn<QString>("ports");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("message");
        QTest::newRow("unknown") << -1 << "" << "The network couldn't be tested"
            << "None of Opossum Play's test servers can be reached from this computer. Check your Internet connection or try again later.";
        QTest::newRow("free") << 0 << "" << "No blocked ports found"
            << "This network does not appear to be blocking Opossum Play. If you still have trouble connecting, check your PC's firewall settings.\n\n"
               "If you are trying to stream over the Internet, install the Moonlight Internet Hosting Tool on your gaming PC and run the included "
               "Internet Streaming Tester to check your gaming PC's Internet connection.";
        QTest::newRow("blocked") << 3 << "TCP 47984\nTCP 47989" << "Some ports are blocked"
            << "This network seems to be blocking Opossum Play. Streaming over the Internet may not work while you use it.\n\nThe following network ports were blocked:\nTCP 47984\nTCP 47989";
    }

    void portsResults()
    {
        QFETCH(int, result);
        QFETCH(QString, ports);
        QFETCH(QString, title);
        QFETCH(QString, message);
        DialogStage stage;
        READY(stage);
        stage.call("checkPorts");
        QCOMPARE(consoles().takeCalls().size(), 1);
        QCOMPARE(stage.open(), QString("portsDialog"));
        QCOMPARE(stage.message("portsDialog"), QStringLiteral("Opossum Play is checking whether your network blocks any of the ports it "
                                                             "needs.\n\nThis may take a few seconds…"));
        stage.savePicture("ports");
        verifyNothingCut(stage.window->contentItem());
        emit consoles().connectionTestCompleted(result, ports);
        stage.settle();
        QCOMPARE(stage.open(), QString("portsResultDialog"));
        QCOMPARE(stage.title("portsResultDialog"), title);
        QCOMPARE(stage.message("portsResultDialog"), message);
        stage.savePicture(QString("ports-") + QTest::currentDataTag());
        verifyNothingCut(stage.window->contentItem());
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.open(), QString());

        // Cancelled: the answer isn't shown
        stage.call("checkPorts");
        stage.key(Qt::Key_Escape);
        emit consoles().connectionTestCompleted(result, ports);
        QCOMPARE(stage.open(), QString());
    }

    // The network may be another one by now
    void portsAfterCancel()
    {
        DialogStage stage;
        READY(stage);
        stage.call("checkPorts");
        stage.key(Qt::Key_Escape);
        stage.call("checkPorts");
        stage.key(Qt::Key_Escape);
        stage.call("checkPorts");
        QCOMPARE(consoles().takeCalls().size(), 1);
        emit consoles().connectionTestCompleted(3, "TCP 47984");
        QCOMPARE(stage.open(), QString("portsDialog"));
        QCOMPARE(consoles().takeCalls().size(), 1);
        emit consoles().connectionTestCompleted(0, "");
        QCOMPARE(stage.open(), QString("portsResultDialog"));
        QCOMPARE(stage.title("portsResultDialog"), QString("No blocked ports found"));
        stage.key(Qt::Key_Escape);

        // Cancelled and left at that
        stage.call("checkPorts");
        stage.key(Qt::Key_Escape);
        emit consoles().connectionTestCompleted(0, "");
        QCOMPARE(consoles().takeCalls().size(), 1);
        stage.call("checkPorts");
        QCOMPARE(consoles().takeCalls().size(), 1);
        emit consoles().connectionTestCompleted(0, "");
        QCOMPARE(stage.open(), QString("portsResultDialog"));
    }

    // While the user types the PIN in the browser, this program is in the background, and nothing in its
    // window has the active focus
    void answeredInTheBackground_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<bool>("again");
        for (const char* kind : {"pin", "otp", "add"}) {
            QTest::newRow(kind) << kind << false;
            QTest::newRow(qPrintable(QString(kind) + ", try again")) << kind << true;
        }
        QTest::newRow("ports") << "ports" << false;
    }

    void answeredInTheBackground()
    {
        QFETCH(QString, kind);
        QFETCH(bool, again);
        if (!isWithoutScreen(fonts())) {
            return;
        }
        for (const bool byMouse : {false, true}) {
            DialogStage stage;
            READY(stage);
            if (byMouse) {
                stage.focus(stage.item("other"));
                stage.click(stage.item("opener"));
                stage.takeLog();
            }
            if (kind == "pin") {
                stage.call("pairWithPin", "u-shed");
            } else if (kind == "otp") {
                sendOtp(stage, "u-shed", "1234");
            } else if (kind == "add") {
                stage.call("add");
                stage.type("x");
                stage.key(Qt::Key_Return);
            } else {
                stage.call("checkPorts");
            }
            stage.settle();

            OtherProgram browser(stage.window);
            QVERIFY(browser.isActive());
            QVERIFY(!stage.focused());
            if (kind == "add") {
                emit fakeComputers().computerAddCompleted(false, false);
            } else if (kind == "ports") {
                emit consoles().connectionTestCompleted(0, "");
            } else {
                consoles().finishPairing("u-shed", "No");
            }
            stage.settle();
            QCOMPARE(stage.open(), QString(kind == "ports" ? "portsResultDialog" : "errorDialog"));
            QVERIFY(browser.goBack());
            stage.settle();

            QVERIFY(stage.focused() == stage.control(kind == "ports" ? "OK" : "Try again"));
            if (again) {
                stage.key(Qt::Key_Return);
                stage.settle();
                QCOMPARE(stage.open(), QString(kind == "pin" ? "pinDialog" : kind == "otp" ? "otpDialog" : "addDialog"));
            }
            stage.key(Qt::Key_Escape);
            stage.settle();
            QCOMPARE(stage.open(), QString());
            QCOMPARE(stage.focusedName(), QString("opener"));
            QCOMPARE(stage.hasRing(stage.focused()), !byMouse);
            stage.key(Qt::Key_Up);
            QCOMPARE(stage.focusedName(), QString("other"));
        }
    }

    // Whoever listens to a screen reader needs the PIN too
    void pinIsSpoken()
    {
        DialogStage stage;
        READY(stage);
        stage.call("pairWithPin", "u-shed");
        QCOMPARE(stage.focusedName(), QString("restingPlace"));
        QAccessibleInterface* spoken = QAccessible::queryAccessibleInterface(stage.focused());
        QVERIFY(spoken);
        QCOMPARE(spoken->text(QAccessible::Name), stage.message("pinDialog") + " 0 4 2 7");
        stage.key(Qt::Key_Escape);
        stage.call("checkPorts");
        spoken = QAccessible::queryAccessibleInterface(stage.focused());
        QVERIFY(spoken);
        QCOMPARE(spoken->text(QAccessible::Name), stage.message("portsDialog"));
    }

    void detailsAreRead()
    {
        setLongDetails("u-shed");
        DialogStage stage;
        READY(stage);
        stage.call("details", "u-shed");
        QCOMPARE(stage.open(), QString("detailsDialog"));
        QQuickItem* text = stage.item("detailsText");
        QVERIFY(text);
        QCOMPARE(plainText(text), consoles().pc("u-shed").details);
        stage.savePicture("details");
        QQuickItem* scroller = scrollerOf(text);
        QVERIFY(scroller);
        const auto position = [&] { return scroller->property("contentY").toReal(); };
        const auto end = [&] { return scroller->property("contentHeight").toReal() - scroller->height(); };
        QVERIFY(stage.rect(stage.control("Close")).bottom() <= 600);

        // It opens at the top, and arrows go to the text, all the way down and up again
        QCOMPARE(position(), 0.0);
        QVERIFY(stage.focused() == stage.control("Close"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focused(), text);
        for (int i = 0; i < 20 && position() < end() - 1; i++) {
            const qreal before = position();
            stage.key(Qt::Key_Down);
            QVERIFY(position() > before);
        }
        QVERIFY(position() >= end() - 1);
        // The button is next then
        stage.key(Qt::Key_Down);
        QVERIFY(stage.focused() == stage.control("Close"));
        for (int i = 0; i < 20 && position() > 0; i++) {
            stage.key(Qt::Key_Up);
        }
        QCOMPARE(position(), 0.0);

        // What is selected stays, also when the PC tells something new
        stage.drag(stage.rect(scroller).topLeft().toPoint() + QPoint(30, 120), QPoint(40, 40));
        const QString selection = text->property("selectedText").toString();
        QVERIFY(selection.contains("Line"));
        consoles().change("u-shed", [](FakePc& pc) { pc.details = "New"; });
        stage.settle();
        QCOMPARE(text->property("selectedText").toString(), selection);
        QCOMPARE(stage.focused(), text);
        stage.savePicture("detailsSelected");

        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.focusedName(), QString("opener"));
        stage.call("details", "u-shed");
        QCOMPARE(plainText(stage.item("detailsText")), QString("New"));
    }

    // Not in the clipboard of whoever uses this computer: another run of this program, without a screen,
    // has one of its own
    void detailsAreCopied()
    {
        if (!isWithoutScreen(fonts())) {
            return;
        }

        setLongDetails("u-shed");
        DialogStage stage;
        READY(stage);
        stage.call("details", "u-shed");
        QQuickItem* text = stage.item("detailsText");
        QVERIFY(text);
        QClipboard* clipboard = QGuiApplication::clipboard();

        // By mouse
        stage.drag(stage.rect(scrollerOf(text)).topLeft().toPoint() + QPoint(30, 120), QPoint(40, 40));
        const QString selection = text->property("selectedText").toString();
        QVERIFY(selection.contains("Line"));
        stage.key(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), QString(selection).replace(QChar::ParagraphSeparator, '\n').replace(QChar::LineSeparator, '\n'));
        stage.key(Qt::Key_Escape);

        // By keyboard
        stage.call("details", "u-shed");
        QVERIFY(stage.focused() == stage.control("Close"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focused(), text);
        QVERIFY(stage.hasRing(text));
        stage.key(Qt::Key_A, Qt::ControlModifier);
        stage.key(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), consoles().pc("u-shed").details);
        stage.settle();
        QCOMPARE(stage.focused(), text);
    }

    void speedTest()
    {
        DialogStage stage;
        READY(stage);
        QCOMPARE(stage.dialogs->property("speedTestDialog").toUrl(), QUrl("qrc:/gui/SpeedTestDialog.qml"));
        stage.dialogs->setProperty("speedTestDialog", fakeSpeedTestDialog());
        fakeGamepads().setUiNavMode(false);
        stage.call("speedTest", "u-den");
        QCOMPARE(stage.takeLog(), QString("open Den 1 true "));
        QCOMPARE(stage.focusedName(), QString("speedTestContent"));
        QCOMPARE(fakeGamepads().uiNavMode, 0);
        const auto target = [&] { return stage.item("speedTestContent")->property("text").toString(); };
        consoles().remove("u-attic");
        QCOMPARE(target(), QString("Den 0"));
        consoles().reset({{"u-a", "A"}, {"u-b", "B"}, {"u-den", "Lair"}});
        QCOMPARE(target(), QString("Lair 2"));
        // It closes itself with this key
        stage.key(Qt::Key_U);
        QTRY_COMPARE(stage.focusedName(), QString("opener"));
        QVERIFY(stage.hasRing(stage.focused()));
        QCOMPARE(fakeGamepads().uiNavMode, 0);
        QTRY_COMPARE(stage.host->property("log").toString(), QString("gone "));

        // Opened by mouse, it leaves no ring
        stage.focus(stage.item("other"));
        stage.click(stage.item("opener"));
        stage.takeLog();
        stage.call("speedTest", "u-den");
        stage.key(Qt::Key_U);
        QTRY_COMPARE(stage.focusedName(), QString("opener"));
        QVERIFY(!stage.hasRing(stage.focused()));

        // Closing the app with it open must not complain
        stage.call("speedTest", "u-den");
        QCOMPARE(stage.focusedName(), QString("speedTestContent"));
    }

    // From here on the app's own SpeedTestDialog
    void closesWhileRunning_data()
    {
        QTest::addColumn<bool>("byKey");
        QTest::newRow("Escape") << true;
        QTest::newRow("PC removed") << false;
    }

    void closesWhileRunning()
    {
        QFETCH(bool, byKey);
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        emit FakeSpeedTest::s_Last->stepStarted(5000);
        QCOMPARE(FakeSpeedTest::s_Cancelled, 0);
        if (byKey) {
            stage.key(Qt::Key_Escape);
        } else {
            consoles().remove("u-den");
        }
        stage.settle();
        QCOMPARE(FakeSpeedTest::s_Cancelled, 1);
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.focusedName(), QString("opener"));
        QVERIFY(stage.hasRing(stage.focused()));
        QCOMPARE(stage.takeLog(), QString());
    }

    void cancelKeepsOpen()
    {
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        emit FakeSpeedTest::s_Last->stepStarted(5000);
        QVERIFY(shows(stage, "Testing 5 Mbps…"));
        QVERIFY(!shows(stage, "Start") && !shows(stage, "Test again"));
        emit FakeSpeedTest::s_Last->stepFinished(5000, 4900, 0.2, 1.5);
        emit FakeSpeedTest::s_Last->stepStarted(10000);
        const QString result = "5 Mbps → 4.9 Mbps received, 0.2% lost, 1.5 ms jitter";
        QVERIFY(shows(stage, result));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(FakeSpeedTest::s_Cancelled, 1);
        QCOMPARE(stage.open(), QString("speedTestDialog"));
        QVERIFY(shows(stage, "Cancelled."));
        QVERIFY(shows(stage, result));
        QVERIFY(!shows(stage, "Testing 10 Mbps…"));
        QCOMPARE(stage.focused(), stage.control("Test again"));

        // Once more, from nothing
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(FakeSpeedTest::s_Started, (QStringList{"u-den", "u-den"}));
        QVERIFY(!shows(stage, "Cancelled."));
        QVERIFY(!shows(stage, result));
        QCOMPARE(stage.focused(), stage.control("Cancel"));

        // It can end by itself, too
        FakeSpeedTest::s_Last->fail("The host stopped the speed test.");
        stage.settle();
        QVERIFY(shows(stage, "The host stopped the speed test."));
        QCOMPARE(stage.focused(), stage.control("Test again"));
        stage.press("Close");
        QCOMPARE(stage.open(), QString());
        QCOMPARE(FakeSpeedTest::s_Cancelled, 1);
    }

    void lossyRowSaysSo()
    {
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        FakeSpeedTest* test = FakeSpeedTest::s_Last;
        emit test->stepFinished(5000, 5000, 0, 0.4);
        emit test->stepFinished(10000, 9900, 1, 2);
        emit test->stepFinished(20000, 19780, 1.1, 2);
        test->finish(12, 10000);
        stage.settle();
        QCOMPARE(colour(stage, "5 Mbps → 5 Mbps received, 0.0% lost, 0.4 ms jitter"), s_Muted);
        QCOMPARE(colour(stage, "10 Mbps → 9.9 Mbps received, 1.0% lost, 2.0 ms jitter"), s_Muted);
        QCOMPARE(colour(stage, "20 Mbps → 19.8 Mbps received, 1.1% lost, 2.0 ms jitter · too much lost"), s_Danger);
    }

    void outcomeColours()
    {
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        FakeSpeedTest::s_Last->fail("The host stopped the speed test.");
        stage.settle();
        QCOMPARE(colour(stage, "The host stopped the speed test."), s_Danger);

        stage.press("Test again");
        stage.press("Cancel");
        QCOMPARE(colour(stage, "Cancelled."), s_Muted);

        // It can't even start
        FakeSpeedTest::s_StartError = "This host isn't reachable right now.";
        stage.press("Test again");
        QCOMPARE(colour(stage, "This host isn't reachable right now."), s_Danger);
        QVERIFY(stage.control("Test again"));
        FakeSpeedTest::s_StartError.clear();

        for (const int recommended : {10000, 0}) {
            stage.press("Test again");
            FakeSpeedTest::s_Last->finish(12, recommended);
            stage.settle();
            QCOMPARE(colour(stage, recommended ? "Round trip: 12 ms · Recommended bitrate: 10 Mbps"
                                               : "Round trip: 12 ms · This connection loses too much even at 5 Mbps: streaming will stutter."), s_Text);
        }
    }

    void useWaitsAMoment_data()
    {
        QTest::addColumn<bool>("byKey");
        QTest::newRow("key") << true;
        QTest::newRow("mouse") << false;
    }

    // Whoever wanted to cancel just as the test ended
    void useWaitsAMoment()
    {
        QFETCH(bool, byKey);
        prefs()->autoAdjustBitrate = true;
        prefs()->bitrateKbps = 10000;
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        QObject* tooEarly = stage.dialogs->findChild<QObject*>("tooEarly");
        QVERIFY(tooEarly);
        QCOMPARE(tooEarly->property("interval").toInt(), 400);
        // However slow this computer is
        tooEarly->setProperty("interval", 60000);
        const auto press = [&] {
            if (byKey) {
                stage.key(Qt::Key_Return);
            } else {
                stage.click(stage.control("Use 40 Mbps"));
            }
            stage.settle();
        };
        FakeSpeedTest::s_Last->finish(12, 40000);
        if (!byKey) {
            stage.settle();
        }
        press();
        QCOMPARE(stage.open(), QString("speedTestDialog"));
        QCOMPARE(stage.focused(), stage.control("Use 40 Mbps"));
        QCOMPARE(prefs()->bitrateKbps, 10000);
        QCOMPARE(prefs()->autoAdjustBitrate, true);

        tooEarly->setProperty("interval", 1);
        QTRY_VERIFY(!tooEarly->property("running").toBool());
        press();
        QCOMPARE(stage.open(), QString());
        QCOMPARE(prefs()->bitrateKbps, 40000);
        QCOMPARE(prefs()->autoAdjustBitrate, false);
    }

    void focusWhenTheTestEnds_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<int>("recommended");
        QTest::addColumn<bool>("inBackground");
        QTest::addColumn<QString>("to");
        QTest::newRow("result") << "Cancel" << 20000 << false << "Use 20 Mbps";
        QTest::newRow("result, in the background") << "Cancel" << 20000 << true << "Use 20 Mbps";
        QTest::newRow("too much lost") << "Cancel" << 0 << false << "Test again";
        QTest::newRow("on Close") << "Close" << 20000 << false << "Close";
        QTest::newRow("on Close, in the background") << "Close" << 20000 << true << "Close";
    }

    void focusWhenTheTestEnds()
    {
        QFETCH(QString, from);
        QFETCH(int, recommended);
        QFETCH(bool, inBackground);
        QFETCH(QString, to);
        if (inBackground && !isWithoutScreen(fonts())) {
            return;
        }
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        stage.focus(stage.control(from));
        if (inBackground) {
            OtherProgram other(stage.window);
            QVERIFY(other.isActive());
            FakeSpeedTest::s_Last->finish(12, recommended);
            stage.settle();
            QVERIFY(other.goBack());
        } else {
            FakeSpeedTest::s_Last->finish(12, recommended);
        }
        stage.settle();
        QCOMPARE(stage.focused(), stage.control(to));
        QVERIFY(stage.hasRing(stage.focused()));
        QCOMPARE(stage.control("Use 20 Mbps") != nullptr, recommended > 0);
    }

    void useSavesBitrate()
    {
        prefs()->autoAdjustBitrate = true;
        prefs()->bitrateKbps = 10000;
        prefs()->save();
        DialogStage stage;
        READY(stage);
        startSpeedTest(stage);
        // From Close: then "Use" can be pressed at once
        stage.focus(stage.control("Close"));
        FakeSpeedTest::s_Last->finish(12, 40000);
        stage.press("Use 40 Mbps");
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.focusedName(), QString("opener"));
        // As stored
        prefs()->reload();
        QCOMPARE(prefs()->autoAdjustBitrate, false);
        QCOMPARE(prefs()->bitrateKbps, 40000);
    }

    void unsupported()
    {
        DialogStage stage;
        READY(stage);
        stage.call("explainUnsupported", "u-den");
        QCOMPARE(stage.open(), QString("errorDialog"));
        QCOMPARE(stage.title("errorDialog"), QString("Den isn't supported"));
        QCOMPARE(stage.message("errorDialog"), QString("This version of Opossum Play doesn't support the PC's streaming software. "
                                                       "Update Opossum Play, or install Apollo on the PC."));
        stage.savePicture("unsupported");
        verifyNothingCut(stage.window->contentItem());
    }

    void helpOpensTheBrowser_data()
    {
        QTest::addColumn<bool>("hasBrowser");
        QTest::newRow("browser") << true;
        QTest::newRow("no browser") << false;
    }

    void helpOpensTheBrowser()
    {
        QFETCH(bool, hasBrowser);
        fakeSystem().hasBrowser = hasBrowser;
        FakeBrowser browser;
        DialogStage stage;
        READY(stage);
        stage.call("explainUnsupported", "u-den");
        // Neither Return nor Escape opens it
        QVERIFY(stage.focused() == stage.control("OK"));
        stage.key(Qt::Key_Return);
        stage.call("explainUnsupported", "u-den");
        stage.key(Qt::Key_Escape);
        QCOMPARE(browser.opened, QStringList());
        QCOMPARE(stage.open(), QString());

        stage.call("explainUnsupported", "u-den");
        QCOMPARE(stage.control("Help") != nullptr, hasBrowser);
        if (hasBrowser) {
            stage.press("Help");
            QCOMPARE(browser.opened, QStringList{"https://github.com/vefilippo/opossum-play-desktop/blob/publish/docs/help.md#setting-up-a-host"});
            QCOMPARE(stage.open(), QString());
            QCOMPARE(stage.focusedName(), QString("opener"));
        }
    }

    void eachReturnsFocus_data()
    {
        QTest::addColumn<QString>("function");
        QTest::addColumn<bool>("ring");
        for (const char* function : {"add", "checkPorts", "pairWithPin", "pairWithOtp", "rename", "remove", "details", "explainUnsupported",
                                     "addFailed", "portsResult", "pairingFailed", "removed"}) {
            QTest::newRow(function) << function << true;
            QTest::newRow(qPrintable(QString(function) + ", by mouse")) << function << false;
        }
    }

    void eachReturnsFocus()
    {
        QFETCH(QString, function);
        QFETCH(bool, ring);
        DialogStage stage;
        READY(stage);
        if (!ring) {
            stage.focus(stage.item("other"));
            stage.click(stage.item("opener"));
            stage.takeLog();
        }
        QCOMPARE(stage.hasRing(stage.item("opener")), ring);

        if (function == "add" || function == "checkPorts") {
            stage.call(function.toLatin1());
        } else if (function == "addFailed") {
            stage.call("add");
            stage.type("x");
            stage.key(Qt::Key_Return);
            emit fakeComputers().computerAddCompleted(false, false);
        } else if (function == "portsResult") {
            stage.call("checkPorts");
            emit consoles().connectionTestCompleted(0, "");
        } else if (function == "pairingFailed") {
            sendOtp(stage, "u-shed", "1234");
            consoles().finishPairing("u-shed", "No");
        } else if (function == "removed") {
            stage.call("remove", "u-shed");
            stage.press("Remove");
        } else {
            stage.call(function.toLatin1(), "u-shed");
        }
        stage.settle();
        if (function != "removed") {
            QVERIFY(!stage.open().isEmpty());
            QVERIFY(stage.focusedName() != "opener");
            stage.key(Qt::Key_Escape);
        }
        stage.settle();
        QCOMPARE(stage.open(), QString());
        QCOMPARE(stage.focusedName(), QString("opener"));
        QCOMPARE(stage.hasRing(stage.item("opener")), ring);
        // Nothing went on to the page behind
        QCOMPARE(stage.takeLog(), QString());
    }
};

SETTINGS_TEST_MAIN(TestDialogs)
#include "tst_dialogs.moc"
