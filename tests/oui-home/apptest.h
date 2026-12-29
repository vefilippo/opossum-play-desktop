#pragma once

#include <QQmlExpression>

#include "hometest.h"

// For the tests of the app's own window: the real main.qml with false PCs, games, streams and updates.
// That window shows itself, so these programs run without any screen, and draw in software.
// Qt 5 can't grab a window then. Both runs of Qt 6 draw the same, so only one of them saves pictures: at
// the same time they would write the same files.
static const bool s_SavesPictures = QT_VERSION_MAJOR >= 6 && qgetenv("QT_QUICK_BACKEND") == "software";
static const bool s_NoScreen = qputenv("QT_QPA_PLATFORM", "offscreen") && qputenv("QT_QUICK_BACKEND", "software")
                               && qputenv("QT_QUICK_CONTROLS_STYLE", "Material");

class FakeUpdateChecker : public QObject
{
    Q_OBJECT

public:
    inline static QPointer<FakeUpdateChecker> s_Last;

    FakeUpdateChecker() { s_Last = this; }
    Q_INVOKABLE void start() {}

signals:
    void onUpdateAvailable(QString version, QString url);
};

// What these tests let go wrong; the pages write it to the log
static const char* const s_Error = "It went wrong";
static const char* const s_Warnings[] = {"It may be slow", "It may be silent"};

// Qt looks for fonts where there are none when it runs without a screen; the app's own are loaded
static QtMessageHandler s_NextHandler;

static void dropKnownNoise(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    if (!text.startsWith("QFontDatabase: Cannot find font directory") && text != s_Error
        && text != s_Warnings[0] && text != s_Warnings[1]) {
        s_NextHandler(type, context, text);
    }
}

class AppTest : public HomeTest
{
    Q_OBJECT

protected:
    static QUrl mainQml() { return QUrl("qrc:/gui/main.qml"); }

    // The models of the page itself, not those of a page made by a test
    static FakeComputerModel& pcs() { return *FakeComputerModel::s_Last; }
    static FakeAppModel& pcGames() { return *FakeAppModel::s_Last; }

    // In main.qml, with its ids
    static QVariant evaluate(const Stage& stage, const QString& expression)
    {
        QQmlExpression code(qmlContext(stage.host), stage.host, expression);
        bool undefined = false;
        const QVariant value = code.evaluate(&undefined);
        if (code.hasError()) {
            qWarning() << code.error().toString();
        }
        return value.userType() == qMetaTypeId<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
    }

    static int depth(const Stage& stage) { return evaluate(stage, "stackView.depth").toInt(); }

    // The open page by the name of its file
    static bool isOpen(const Stage& stage, const char* page)
    {
        return evaluate(stage, QString("qmltypeof(stackView.currentItem, '%1')").arg(page)).toBool();
    }

    // Until a page has slid in or out
    static void rest(Stage& stage)
    {
        QTRY_VERIFY(!evaluate(stage, "stackView.busy").toBool());
        stage.settle();
    }

    static void savePicture(Stage& stage, const QString& name)
    {
        if (s_SavesPictures) {
            stage.savePicture(name);
        }
    }

    static void press(Stage& stage, int key)
    {
        // Not QTest: it knows no Key_Hangup
        for (QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease}) {
            QKeyEvent event(type, key, Qt::NoModifier);
            QCoreApplication::sendEvent(stage.window, &event);
        }
        stage.settle();
    }

    static QQuickItem* card(const Stage& stage, const QString& uuid) { return stage.item("card", stage.item(uuid)); }
    static QQuickItem* tile(const Stage& stage, int appId) { return stage.item(QString("tile%1").arg(appId)); }
    static QString selectedUuid(const Stage& stage) { return stage.item("consoles")->property("selectedUuid").toString(); }

    // The uuid of the card that has the focus, or ""
    static QString focusedCard(const Stage& stage)
    {
        return stage.focusedName() == "card" ? stage.focused()->parentItem()->objectName() : QString();
    }

    static void chooseCard(Stage& stage, const QString& uuid)
    {
        stage.click(card(stage, uuid));
        stage.settle();
        QCOMPARE(selectedUuid(stage), uuid);
    }

protected slots:
    void initTestCase()
    {
        QVERIFY(s_NoScreen);
        HomeTest::initTestCase();
        s_NextHandler = qInstallMessageHandler(dropKnownNoise);
        QCOMPARE(QGuiApplication::platformName(), QString("offscreen"));
        qmlRegisterSingletonType<FakeUpdateChecker>("AutoUpdateChecker", 1, 0, "AutoUpdateChecker",
            [](QQmlEngine*, QJSEngine*) -> QObject* { return new FakeUpdateChecker; });
        sharedEngine()->rootContext()->setContextProperty("initialView", "qrc:/gui/home/HomePage.qml");
    }
};
