#pragma once

#include <QDir>
#include <QImage>
#include <QQmlContext>

#include <memory>

#include "gui/selectedpc.h"
#include "homefakes.h"
#include "settingstest.h"

// For the tests of the home screen's QML. settingstest.h describes the window (Stage), the other fakes
// and what fails a test. A test file looks like this:
//
//     #include "hometest.h"
//     class TestConsoles : public HomeTest
//     {
//         Q_OBJECT
//     private slots:
//         void wakes()
//         {
//             consoles().setCard("u-den", FakeComputerModel::Off);
//             Stage stage(homeQml("ConsoleList { anchors.fill: parent; model: testConsoles }"));
//             QVERIFY2(stage.ready(), qPrintable(stage.error()));
//             ...
//             QCOMPARE(consoles().takeCalls(), QStringList{"wake u-den"});
//         }
//     };
//     SETTINGS_TEST_MAIN(TestConsoles)
//     #include "tst_consoles.moc"
//
// Before each test there are three PCs, FakeComputerModel::somePcs(), and FakeAppModel::someGames().
// In QML they are "testConsoles", "testGames" (which shows no PC yet) and "testSelected", a real
// SelectedPc of testConsoles. A page can also make its own: "ComputerModel {}", "AppModel {}",
// "SelectedPc {}", "SpeedTest {}". After "initialize(ComputerManager)" they have the same PCs and games.
class HomeTest : public SettingsTest
{
    Q_OBJECT

protected:
    FakeComputerModel& consoles() { return *m_Consoles; }
    FakeAppModel& games() { return *m_Games; }
    SelectedPc& selected() { return *m_Selected; }

    // QML that uses files of gui/home
    static Stage::Qml homeQml(const QByteArray& body) { return {body, "import \"qrc:/gui/home\"\n"}; }

    // A picture of one colour in a local file. 130x180, 628x888 and 200x266 are sizes of placeholders.
    static QUrl coverFile(const QString& name, QSize size = {600, 800}, const QColor& color = Qt::darkCyan)
    {
        const QDir folder(QCoreApplication::applicationDirPath() + "/covers-" + QString::number(QCoreApplication::applicationPid()));
        folder.mkpath(".");
        QImage picture(size, QImage::Format_RGB32);
        picture.fill(color);
        const QString file = folder.filePath(name + ".png");
        return picture.save(file) ? QUrl::fromLocalFile(file) : QUrl();
    }

protected slots:
    void initTestCase()
    {
        SettingsTest::initTestCase();
        qmlRegisterType<FakeComputerModel>("ComputerModel", 1, 0, "ComputerModel");
        qmlRegisterType<FakeAppModel>("AppModel", 1, 0, "AppModel");
        qmlRegisterType<FakeSpeedTest>("SpeedTest", 1, 0, "SpeedTest");
        qmlRegisterType<SelectedPc>("SelectedPc", 1, 0, "SelectedPc");
        qmlRegisterUncreatableType<FakeSession>("Session", 1, 0, "Session", "As in the app");
    }

    void init()
    {
        SettingsTest::init();
        FakeComputerModel::s_Start = FakeComputerModel::somePcs();
        FakeAppModel::s_Start = FakeAppModel::someGames();
        FakeAppModel::s_StartRunning = {{"u-den", 2}};
        FakeSpeedTest::s_Started.clear();
        FakeSpeedTest::s_Cancelled = 0;
        FakeSpeedTest::s_StartError.clear();
        m_Selected = std::make_unique<SelectedPc>();
        m_Consoles = std::make_unique<FakeComputerModel>();
        m_Games = std::make_unique<FakeAppModel>();
        m_Consoles->initialize(nullptr);
        m_Games->initialize(nullptr);
        m_Selected->setModel(m_Consoles.get());
        QQmlContext* context = sharedEngine()->rootContext();
        context->setContextProperty("testConsoles", m_Consoles.get());
        context->setContextProperty("testGames", m_Games.get());
        context->setContextProperty("testSelected", m_Selected.get());
    }

    void cleanupTestCase()
    {
        QDir(QCoreApplication::applicationDirPath() + "/covers-" + QString::number(QCoreApplication::applicationPid())).removeRecursively();
    }

private:
    std::unique_ptr<SelectedPc> m_Selected;
    std::unique_ptr<FakeComputerModel> m_Consoles;
    std::unique_ptr<FakeAppModel> m_Games;
};
