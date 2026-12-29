#include <QtTest>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QMetaMethod>
#include <QMutex>
#include <QSemaphore>
#include <QSettings>
#include <QSignalSpy>
#include <QSslSocket>
#include <QThreadPool>

#include <SDL.h>

#include <memory>
#include <stdexcept>

#include "backend/boxartmanager.h"
#include "backend/identitymanager.h"
#include "detailstext.h"
#include "gui/appmodel.h"
#include "gui/computermodel.h"
#include "gui/selectedpc.h"
#include "homefakes.h"
#include "isolatedsettings.h"
#include "nonetwork.h"
#include "path.h"

// The rules behind the home screen, with the app's own ComputerManager and PCs from a settings file

static QString s_SettingsDir;

struct Game
{
    int id;
    QString name;
    bool hidden = false;
};

struct StoredPc
{
    QString uuid;
    QString name;
    QList<Game> games;
};

static const QByteArray MAC = QByteArray::fromHex("0102030405fe");

// As ComputerManager stores them
static void store(const QList<StoredPc>& pcs)
{
    QSettings settings;
    settings.beginWriteArray("hosts");
    for (int i = 0; i < pcs.size(); i++) {
        settings.setArrayIndex(i);
        settings.setValue("hostname", pcs[i].name);
        settings.setValue("uuid", pcs[i].uuid);
        settings.setValue("mac", MAC);
        settings.setValue("localaddress", "192.0.2.1");
        settings.beginWriteArray("apps");
        for (int j = 0; j < pcs[i].games.size(); j++) {
            settings.setArrayIndex(j);
            settings.setValue("id", pcs[i].games[j].id);
            settings.setValue("name", pcs[i].games[j].name);
            settings.setValue("hidden", pcs[i].games[j].hidden);
        }
        settings.endArray();
    }
    settings.endArray();
}

// The app's objects, wired as in the app
struct Home
{
    ComputerManager manager{StreamingPreferences::get()};
    ComputerModel computers;
    AppModel games;
    SelectedPc selected;

    Home()
    {
        computers.initialize(&manager);
        games.initialize(&manager);
        selected.setModel(&computers);
    }

    ~Home()
    {
        // A PC that is being deleted needs the manager
        QThreadPool::globalInstance()->waitForDone();
    }

    NvComputer* pc(const QString& uuid)
    {
        const QVector<NvComputer*> pcs = manager.getComputers();
        for (NvComputer* pc : pcs) {
            if (pc->uuid == uuid) {
                return pc;
            }
        }
        return nullptr;
    }

    // What a polling thread does: change the PC, then tell the manager
    void change(const QString& uuid, const std::function<void(NvComputer&)>& edit)
    {
        NvComputer* computer = pc(uuid);
        {
            const QWriteLocker lock(&computer->lock);
            edit(*computer);
        }
        manager.clientSideAttributeUpdated(computer);
    }

    void online(const QString& uuid, NvComputer::PairState pairState = NvComputer::PS_PAIRED, int gameId = 0)
    {
        change(uuid, [&](NvComputer& computer) {
            computer.state = NvComputer::CS_ONLINE;
            computer.pairState = pairState;
            computer.currentGameId = gameId;
            // A different PC at each address
            computer.activeAddress = NvAddress(uuid + ".test", 47989);
            computer.activeHttpsPort = 47984;
        });
    }
    void offline(const QString& uuid) { change(uuid, [](NvComputer& computer) { computer.state = NvComputer::CS_OFFLINE; }); }
    void run(const QString& uuid, int gameId) { change(uuid, [&](NvComputer& computer) { computer.currentGameId = gameId; }); }

    QVariant role(const QString& uuid, const char* name) const
    {
        return computers.data(computers.index(computers.indexOf(uuid), 0), computers.roleNames().key(name));
    }
    int card(const QString& uuid) const { return role(uuid, "cardState").toInt(); }

    QStringList names() const
    {
        QStringList names;
        for (int row = 0; row < games.rowCount(QModelIndex()); row++) {
            names += games.data(games.index(row, 0), games.roleNames().key("name")).toString();
        }
        return names;
    }
    QUrl cover(int row) const { return games.data(games.index(row, 0), games.roleNames().key("boxart")).toUrl(); }
};

// Everything a model tells its views
struct ModelSpy
{
    QSignalSpy reset, inserted, removed, moved, changed;

    explicit ModelSpy(QAbstractItemModel* model)
        : reset(model, &QAbstractItemModel::modelReset), inserted(model, &QAbstractItemModel::rowsInserted),
          removed(model, &QAbstractItemModel::rowsRemoved), moved(model, &QAbstractItemModel::rowsMoved),
          changed(model, &QAbstractItemModel::dataChanged)
    {
    }

    // "reset inserted removed moved"
    QString take()
    {
        const QString counts = QString("%1 %2 %3 %4").arg(reset.count()).arg(inserted.count()).arg(removed.count()).arg(moved.count());
        clear();
        return counts;
    }
    void clear() { for (QSignalSpy* spy : {&reset, &inserted, &removed, &moved, &changed}) spy->clear(); }
};

Q_DECLARE_METATYPE(std::function<NvPairingManager::PairState()>)

static const QUrl PLACEHOLDER("qrc:/res/no_app_image.png");

class TestModels : public QObject
{
    Q_OBJECT

    static QList<StoredPc> threePcs()
    {
        return {{"a", "Attic", {{1, "Celeste"}, {2, "hades"}, {3, "Portal"}, {4, "Zelda"}}},
                {"b", "Bath", {{1, "Anno"}, {2, "Braid"}}},
                {"c", "Cellar", {}}};
    }

    static QImage picture(const QColor& color)
    {
        QImage image(30, 40, QImage::Format_RGB32);
        image.fill(color);
        return image;
    }

    // The answers of a PC with a one-time password, up to the end
    static QString otpAnswer(const QString& arguments)
    {
        if (arguments.contains("getservercert")) {
            return QString("<root status_code=\"200\"><paired>1</paired><plaincert>%1</plaincert></root>")
                .arg(QString(IdentityManager::get()->getCertificate().toHex()));
        }
        return "<paired>1</paired><challengeresponse>" + QString("ab").repeated(48) + "</challengeresponse>";
    }

    // As NvHTTP does when the app closes
    [[noreturn]] static void abortRequest() { throw QtNetworkReplyException(QNetworkReply::TimeoutError, "Aborted"); }

    static QStringList storedPcs()
    {
        QSettings settings;
        QStringList uuids;
        const int count = settings.beginReadArray("hosts");
        for (int i = 0; i < count; i++) {
            settings.setArrayIndex(i);
            uuids += settings.value("uuid").toString();
        }
        return uuids;
    }

    // "waitAt" is the step the PC takes its time for
    static void pairingWays()
    {
        QTest::addColumn<QString>("waitAt");
        QTest::newRow("PIN") << QString();
        // Qt 5 has no SSL here, which this pairing needs
        if (QSslSocket::supportsSsl()) {
            QTest::newRow("one-time password, first step") << "getservercert";
            QTest::newRow("one-time password, last step") << "pairchallenge";
        }
    }

    // Where the pairings run
    static QThreadPool* pairingPool(Home& home) { return home.manager.findChild<QThreadPool*>(); }

    static int pair(Home& home, int row, const QString& waitAt)
    {
        return waitAt.isEmpty() ? home.computers.pairComputer(row, "1234") : home.computers.pairComputerWithOTP(row, "1234", "");
    }

private slots:
    void initTestCase()
    {
        Path::initialize(false);
        QVERIFY2(Path::getBoxArtCacheDir().startsWith(s_SettingsDir), qPrintable(Path::getBoxArtCacheDir()));
        qRegisterMetaType<NvComputer*>("NvComputer*");
        qRegisterMetaType<QVector<int>>();
    }

    void init()
    {
        QSettings().clear();
        QDir(Path::getBoxArtCacheDir()).removeRecursively();
        StreamingPreferences::get()->reload();
        FakeNetwork::reset();
        store(threePcs());
    }

    void cardStates_data()
    {
        QTest::addColumn<int>("state");
        QTest::addColumn<bool>("supported");
        QTest::addColumn<int>("pairState");
        QTest::addColumn<int>("gameId");
        QTest::addColumn<int>("card");

        const auto row = [](const char* name, NvComputer::ComputerState state, bool supported,
                            NvComputer::PairState pairState, int gameId, ComputerModel::CardState card) {
            QTest::newRow(name) << int(state) << supported << int(pairState) << gameId << int(card);
        };
        row("checking", NvComputer::CS_UNKNOWN, true, NvComputer::PS_UNKNOWN, 0, ComputerModel::Checking);
        row("checking wins", NvComputer::CS_UNKNOWN, false, NvComputer::PS_NOT_PAIRED, 7, ComputerModel::Checking);
        row("off", NvComputer::CS_OFFLINE, true, NvComputer::PS_PAIRED, 0, ComputerModel::Off);
        row("off wins", NvComputer::CS_OFFLINE, false, NvComputer::PS_NOT_PAIRED, 7, ComputerModel::Off);
        row("unsupported", NvComputer::CS_ONLINE, false, NvComputer::PS_PAIRED, 0, ComputerModel::Unsupported);
        row("unsupported wins", NvComputer::CS_ONLINE, false, NvComputer::PS_NOT_PAIRED, 7, ComputerModel::Unsupported);
        row("not paired", NvComputer::CS_ONLINE, true, NvComputer::PS_NOT_PAIRED, 0, ComputerModel::NotPaired);
        row("not paired wins", NvComputer::CS_ONLINE, true, NvComputer::PS_NOT_PAIRED, 7, ComputerModel::NotPaired);
        row("pairing unknown", NvComputer::CS_ONLINE, true, NvComputer::PS_UNKNOWN, 0, ComputerModel::NotPaired);
        row("running", NvComputer::CS_ONLINE, true, NvComputer::PS_PAIRED, 7, ComputerModel::Running);
        row("online", NvComputer::CS_ONLINE, true, NvComputer::PS_PAIRED, 0, ComputerModel::Online);
    }

    void cardStates()
    {
        QFETCH(int, state);
        QFETCH(bool, supported);
        QFETCH(int, pairState);
        QFETCH(int, gameId);
        QFETCH(int, card);
        QCOMPARE(int(ComputerModel::cardState(NvComputer::ComputerState(state), supported,
                                              NvComputer::PairState(pairState), gameId)), card);
        Home home;
        home.change("a", [&](NvComputer& computer) {
            computer.state = NvComputer::ComputerState(state);
            computer.isSupportedServerVersion = supported;
            computer.pairState = NvComputer::PairState(pairState);
            computer.currentGameId = gameId;
        });
        QCOMPARE(home.card("a"), card);
        QCOMPARE(home.card("b"), int(ComputerModel::Checking));
    }

    void runningGameOnTheCard()
    {
        Home home;
        home.online("a", NvComputer::PS_PAIRED, 2);
        QCOMPARE(home.role("a", "runningGame").toString(), QString("hades"));
        QCOMPARE(home.selected.pc().toMap().value("runningGame").toString(), QString("hades"));
        home.run("a", 0);
        QCOMPARE(home.role("a", "runningGame").toString(), QString());
        // What it ran when it was last seen says nothing about now
        home.run("a", 2);
        home.offline("a");
        QCOMPARE(home.role("a", "runningGame").toString(), QString());
    }

    void unknownRunningGame()
    {
        Home home;
        home.games.showPc("a", false);
        QSignalSpy running(&home.games, &AppModel::runningAppChanged);
        home.online("a", NvComputer::PS_PAIRED, 99);
        QCOMPARE(home.card("a"), int(ComputerModel::Running));
        QCOMPARE(home.role("a", "runningGame").toString(), QString(""));
        QCOMPARE(home.games.property("runningAppId").toInt(), 99);
        QCOMPARE(home.games.property("runningAppName").toString(), QString(""));
        QCOMPARE(running.count(), 1);
        QCOMPARE(home.names(), (QStringList{"Celeste", "hades", "Portal", "Zelda"}));

        // Its name comes with the next list, and it moves to the front
        home.change("a", [](NvComputer& computer) {
            NvApp app;
            app.id = 99;
            app.name = "New";
            computer.appList.insert(2, app);
        });
        QCOMPARE(home.games.property("runningAppName").toString(), QString("New"));
        QCOMPARE(running.count(), 2);
        QCOMPARE(home.names(), (QStringList{"New", "Celeste", "hades", "Portal", "Zelda"}));
        QCOMPARE(home.games.property("count").toInt(), 5);
    }

    void selectsLastThenOnline()
    {
        Home home;
        // None is online
        QCOMPARE(home.selected.uuid(), QString());
        QVERIFY(home.selected.pc().value<std::nullptr_t>() == nullptr);
        QVERIFY(home.selected.pc().toMap().isEmpty());

        // The first online one, although it isn't paired
        home.online("b", NvComputer::PS_NOT_PAIRED);
        QCOMPARE(home.selected.uuid(), QString("b"));
        QCOMPARE(home.selected.pc().toMap().value("cardState").toInt(), int(ComputerModel::NotPaired));

        // One that is also paired comes before it, wherever it is in the list
        home.online("c");
        SelectedPc second;
        second.setModel(&home.computers);
        QCOMPARE(second.uuid(), QString("c"));

        // The last one comes before both, also when it is off
        SelectedPc third;
        third.setLastUuid("a");
        third.setModel(&home.computers);
        QCOMPARE(third.uuid(), QString("a"));
        QCOMPARE(third.pc().toMap().value("cardState").toInt(), int(ComputerModel::Checking));

        // One that the list doesn't have doesn't count
        SelectedPc fourth;
        fourth.setLastUuid("gone");
        fourth.setModel(&home.computers);
        QCOMPARE(fourth.uuid(), QString("c"));

        // The selected PC is deleted: from the start again
        third.choose("b");
        third.setLastUuid("a");
        home.computers.deleteComputer(home.computers.indexOf("b"));
        QCOMPARE(third.uuid(), QString("a"));
        QCOMPARE(third.pc().toMap().value("uuid").toString(), QString("a"));
        home.computers.deleteComputer(home.computers.indexOf("a"));
        QCOMPARE(third.uuid(), QString("c"));
        home.computers.deleteComputer(home.computers.indexOf("c"));
        QCOMPARE(third.uuid(), QString());
        QVERIFY(third.pc().toMap().isEmpty());
    }

    // A page can wire its parts before it initializes the models
    void initializedLast()
    {
        ComputerManager manager(StreamingPreferences::get());
        ComputerModel computers;
        AppModel games;
        SelectedPc selected;
        selected.setLastUuid("b");
        selected.setModel(&computers);
        ModelSpy spy(&computers);
        games.showPc("a", false);
        games.showPc("b", true);
        QCOMPARE(games.rowCount(QModelIndex()), 0);

        computers.initialize(&manager);
        QCOMPARE(spy.take(), QString("1 0 0 0"));
        QCOMPARE(selected.uuid(), QString("b"));
        // It shows what was asked for last
        games.initialize(&manager);
        QCOMPARE(games.property("count").toInt(), 2);
        games.showPc("a", false);
        QCOMPARE(games.property("count").toInt(), 4);

        AppModel nothing;
        nothing.showPc("b", false);
        nothing.showPc("", false);
        nothing.initialize(&manager);
        QCOMPARE(nothing.property("count").toInt(), 0);
    }

    // A PC chosen by the app stays, also when the last one of the user is found again
    void lastAppearsLater()
    {
        Home home;
        home.selected.setLastUuid("a");
        FakeComputerModel list;
        list.reset({{"b", "Bath", FakeComputerModel::Online}});
        home.selected.setModel(&list);
        QCOMPARE(home.selected.uuid(), QString("b"));
        list.insert(0, {"a", "Attic", FakeComputerModel::Online});
        QCOMPARE(home.selected.uuid(), QString("b"));
        QCOMPARE(home.selected.pc().toMap().value("index").toInt(), 1);
        QCOMPARE(home.selected.lastUuid(), QString("a"));
        list.remove("b");
        QCOMPARE(home.selected.uuid(), QString("a"));
    }

    void selectionStays()
    {
        Home home;
        home.online("b");
        QCOMPARE(home.selected.uuid(), QString("b"));
        QSignalSpy uuid(&home.selected, &SelectedPc::uuidChanged);
        home.online("a");
        home.offline("b");
        home.selected.setLastUuid("a");
        // Renamed, which moves it
        home.computers.renameComputer(home.computers.indexOf("b"), "Zoo");
        QCOMPARE(home.selected.uuid(), QString("b"));
        QCOMPARE(home.selected.pc().toMap().value("index").toInt(), 2);
        QCOMPARE(home.selected.pc().toMap().value("name").toString(), QString("Zoo"));
        QCOMPARE(home.selected.pc().toMap().value("cardState").toInt(), int(ComputerModel::Off));
        QCOMPARE(home.selected.pc().toMap().value("wakeable").toBool(), true);
        QCOMPARE(uuid.count(), 0);
    }

    void choosingIsRemembered()
    {
        Home home;
        QSignalSpy last(&home.selected, &SelectedPc::lastUuidChanged);
        home.online("b");
        QCOMPARE(home.selected.uuid(), QString("b"));
        home.selected.setUuid("a");
        QCOMPARE(home.selected.uuid(), QString("a"));
        QCOMPARE(home.selected.lastUuid(), QString());
        QCOMPARE(last.count(), 0);

        home.selected.choose("c");
        QCOMPARE(home.selected.uuid(), QString("c"));
        QCOMPARE(home.selected.lastUuid(), QString("c"));
        QCOMPARE(last.count(), 1);
        // The selected one too, when the app selected it
        home.selected.setUuid("a");
        home.selected.choose("a");
        QCOMPARE(home.selected.lastUuid(), QString("a"));

        // Deleted: the app selects another, and still knows the last one
        home.computers.deleteComputer(home.computers.indexOf("a"));
        QCOMPARE(home.selected.uuid(), QString("b"));
        QCOMPARE(home.selected.lastUuid(), QString("a"));
        // One that was deleted while its menu was open
        home.selected.choose("a");
        QCOMPARE(home.selected.uuid(), QString("b"));
    }

    // In QML the model can come before the last uuid
    void waitsForItsProperties()
    {
        Home home;
        home.online("b");
        SelectedPc pc;
        pc.classBegin();
        pc.setModel(&home.computers);
        QCOMPARE(pc.uuid(), QString());
        pc.setLastUuid("a");
        pc.componentComplete();
        QCOMPARE(pc.uuid(), QString("a"));
    }

    void runningGameFirst()
    {
        Home home;
        home.online("a");
        home.games.showPc("a", false);
        QCOMPARE(home.names(), (QStringList{"Celeste", "hades", "Portal", "Zelda"}));
        ModelSpy spy(&home.games);
        QPersistentModelIndex portal = home.games.index(2, 0);

        home.run("a", 3);
        QCOMPARE(home.names(), (QStringList{"Portal", "Celeste", "hades", "Zelda"}));
        QCOMPARE(portal.row(), 0);
        QCOMPARE(home.games.property("runningAppId").toInt(), 3);
        QCOMPARE(home.games.property("runningAppName").toString(), QString("Portal"));
        QCOMPARE(home.games.data(portal, home.games.roleNames().key("running")).toBool(), true);
        QCOMPARE(spy.changed.count(), 1);
        QCOMPARE(spy.take(), QString("0 0 0 1"));

        // Another one instead: both move
        home.run("a", 4);
        QCOMPARE(home.names(), (QStringList{"Zelda", "Celeste", "hades", "Portal"}));
        QCOMPARE(portal.row(), 3);
        QCOMPARE(home.games.data(portal, home.games.roleNames().key("running")).toBool(), false);
        QCOMPARE(spy.changed.count(), 2);
        QCOMPARE(spy.take(), QString("0 0 0 2"));

        home.run("a", 0);
        QCOMPARE(home.names(), (QStringList{"Celeste", "hades", "Portal", "Zelda"}));
        QCOMPARE(home.games.property("runningAppId").toInt(), 0);
        QCOMPARE(home.games.property("runningAppName").toString(), QString());
        QCOMPARE(spy.take(), QString("0 0 0 1"));

        // Nothing new, nothing told
        home.change("a", [](NvComputer&) {});
        QCOMPARE(spy.changed.count(), 0);
        QCOMPARE(spy.take(), QString("0 0 0 0"));
    }

    void gamesComeAndGo()
    {
        Home home;
        home.online("a", NvComputer::PS_PAIRED, 3);
        home.games.showPc("a", false);
        ModelSpy spy(&home.games);
        QSignalSpy count(&home.games, &AppModel::countChanged);
        home.change("a", [](NvComputer& computer) {
            QVector<NvApp>& apps = computer.appList;
            apps.removeAt(0);              // Celeste
            apps[0].name = "Yoshi";        // hades
            NvApp app;
            app.id = 9;
            app.name = "abzu";
            apps.append(app);
        });
        QCOMPARE(home.names(), (QStringList{"Portal", "abzu", "Yoshi", "Zelda"}));
        QCOMPARE(spy.take(), QString("0 1 1 0"));
        QCOMPARE(count.count(), 0);
        home.change("a", [](NvComputer& computer) { computer.appList.clear(); });
        QCOMPARE(home.names(), QStringList());
        QCOMPARE(count.count(), 1);
        QCOMPARE(home.games.property("count").toInt(), 0);
    }

    void showPcTwice()
    {
        Home home;
        home.online("a", NvComputer::PS_PAIRED, 2);
        home.online("b", NvComputer::PS_PAIRED, 2);
        ModelSpy spy(&home.games);
        const QStringList a{"hades", "Celeste", "Portal", "Zelda"};

        home.games.showPc("a", false);
        QCOMPARE(home.names(), a);
        QCOMPARE(home.games.property("runningAppName").toString(), QString("hades"));
        QCOMPARE(spy.take(), QString("1 0 0 0"));
        home.games.showPc("b", false);
        QCOMPARE(home.names(), (QStringList{"Braid", "Anno"}));
        QCOMPARE(home.games.property("runningAppName").toString(), QString("Braid"));
        QCOMPARE(home.games.property("count").toInt(), 2);
        QCOMPARE(spy.take(), QString("1 0 0 0"));
        home.games.showPc("a", false);
        QCOMPARE(home.names(), a);
        QCOMPARE(spy.take(), QString("1 0 0 0"));

        // The same again: nothing. The other PC: not this list's.
        home.games.showPc("a", false);
        home.run("b", 0);
        QCOMPARE(spy.take(), QString("0 0 0 0"));

        home.games.showPc("", false);
        QCOMPARE(home.names(), QStringList());
        QCOMPARE(home.games.property("runningAppId").toInt(), 0);
        QCOMPARE(home.games.property("count").toInt(), 0);
        QCOMPARE(spy.take(), QString("1 0 0 0"));
        // Nothing to do for no PC
        home.games.quitRunningApp();
        home.games.setAppHidden(1, true);
        QVERIFY(!home.games.createSessionForApp(1));
        home.games.showPc("nobody", false);
        QCOMPARE(home.names(), QStringList());
    }

    // Paired, but its list is fetched seconds later: that isn't "no games"
    void listComesLater()
    {
        Home home;
        QSignalSpy spy(&home.games, SIGNAL(hasListChanged()));
        const auto has = [&] { return home.games.property("hasList"); };
        QCOMPARE(has(), QVariant(false));
        home.online("c");
        home.games.showPc("c", false);
        QCOMPARE(has(), QVariant(false));
        QCOMPARE(spy.count(), 0);

        // Only hidden games: the count says nothing about it
        QSignalSpy count(&home.games, &AppModel::countChanged);
        home.change("c", [](NvComputer& pc) { NvApp dig; dig.id = 8; dig.name = "Dig"; dig.hidden = true; pc.appList.append(dig); });
        QCOMPARE(has(), QVariant(true));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(count.count(), 0);

        home.games.showPc("a", false);
        QCOMPARE(spy.count(), 1);
        home.computers.deleteComputer(0);
        QCOMPARE(has(), QVariant(false));
        QCOMPARE(spy.count(), 2);
    }

    // It isn't in the list, but the page can say what runs
    void hiddenGameRuns()
    {
        QList<StoredPc> pcs = threePcs();
        pcs[0].games[1].hidden = true;
        store(pcs);
        Home home;
        FakeAppModel fake;
        fake.initialize(nullptr);
        fake.setGames("a", {{1, "Celeste"}, {2, "hades", true}, {3, "Portal"}, {4, "Zelda"}});
        fake.setRunning("a", 2);
        home.online("a", NvComputer::PS_PAIRED, 2);
        for (bool withHidden : {false, true}) {
            home.games.showPc("a", withHidden);
            fake.showPc("a", withHidden);
            QCOMPARE(home.names(), withHidden ? (QStringList{"hades", "Celeste", "Portal", "Zelda"}) : (QStringList{"Celeste", "Portal", "Zelda"}));
            QCOMPARE(home.games.property("count").toInt(), withHidden ? 4 : 3);
            QCOMPARE(home.games.property("runningAppId").toInt(), 2);
            QCOMPARE(home.games.property("runningAppName").toString(), QString("hades"));
            QCOMPARE(fake.count(), home.games.rowCount(QModelIndex()));
            QCOMPARE(fake.runningAppId(), 2);
            QCOMPARE(fake.runningAppName(), QString("hades"));
        }
        QCOMPARE(home.role("a", "runningGame").toString(), QString("hades"));
    }

    // Rows are found by app id, so a PC that sends one twice shows the first
    void repeatedAppId()
    {
        QList<StoredPc> pcs = threePcs();
        pcs[0].games = {{1, "Celeste"}, {2, "hades"}, {1, "Zeta"}};
        store(pcs);
        Home home;
        FakeAppModel fake;
        fake.initialize(nullptr);
        fake.setGames("a", {{1, "Celeste"}, {2, "hades"}, {1, "Zeta"}});
        home.games.showPc("a", false);
        fake.showPc("a", false);
        QCOMPARE(home.names(), (QStringList{"Celeste", "hades"}));
        QCOMPARE(fake.appIds(), (QList<int>{1, 2}));
        home.change("a", [](NvComputer& pc) { pc.appList.insert(0, pc.appList[1]); });
        home.run("a", 2);
        fake.setRunning("a", 2);
        QCOMPARE(home.names(), (QStringList{"hades", "Celeste"}));
        QCOMPARE(fake.appIds(), (QList<int>{2, 1}));
    }

    void hiddenGames()
    {
        QList<StoredPc> pcs = threePcs();
        pcs[0].games[0].hidden = true;
        store(pcs);
        Home home;
        home.games.showPc("a", false);
        QCOMPARE(home.names(), (QStringList{"hades", "Portal", "Zelda"}));
        home.games.showPc("a", true);
        QCOMPARE(home.names(), (QStringList{"Celeste", "hades", "Portal", "Zelda"}));
        home.games.showPc("a", false);
        QCOMPARE(home.names(), (QStringList{"hades", "Portal", "Zelda"}));

        // Just hidden: it can still be shown again
        ModelSpy spy(&home.games);
        home.games.setAppHidden(3, true);
        QCOMPARE(home.names(), (QStringList{"hades", "Portal", "Zelda"}));
        QCOMPARE(home.games.data(home.games.index(1, 0), home.games.roleNames().key("hidden")).toBool(), true);
        QCOMPARE(spy.changed.count(), 1);
        home.games.showPc("b", false);
        home.games.showPc("a", false);
        QCOMPARE(home.names(), (QStringList{"hades", "Zelda"}));
    }

    void gamesById()
    {
        Home home;
        home.online("a", NvComputer::PS_PAIRED, 4);
        home.games.showPc("a", false);
        QCOMPARE(home.games.directLaunchAppId(), 0);
        home.games.setAppDirectLaunch(3, true);
        QCOMPARE(home.games.directLaunchAppId(), 3);
        home.games.setAppDirectLaunch(1, true);
        QCOMPARE(home.games.directLaunchAppId(), 1);
        home.games.setAppDirectLaunch(3, false);
        home.games.setAppDirectLaunch(77, true);
        QCOMPARE(home.games.directLaunchAppId(), 1);
        home.games.setAppDirectLaunch(1, false);
        QCOMPARE(home.games.directLaunchAppId(), 0);

        const std::unique_ptr<Session> session(home.games.createSessionForApp(3));
        QVERIFY(session != nullptr);
        QCOMPARE(session->appId, 3);
        QCOMPARE(session->computer, home.pc("a"));
        QVERIFY(!home.games.createSessionForApp(77));
    }

    void coversArrive()
    {
        FakeNetwork::CoverRequest asked;
        QAtomicInt requests;
        FakeNetwork::cover = [&](const FakeNetwork::CoverRequest& request) {
            requests.ref();
            asked = request;
            return picture(Qt::red);
        };
        QSslCertificate certificate;
        if (QSslSocket::supportsSsl()) {
            certificate = QSslCertificate(IdentityManager::get()->getCertificate());
            QVERIFY(!certificate.isNull());
        }
        Home home;
        home.change("b", [&](NvComputer& computer) { computer.serverCert = certificate; });
        home.games.showPc("b", false);
        ModelSpy spy(&home.games);

        // Not asked for while the PC doesn't answer
        QCOMPARE(home.cover(0), PLACEHOLDER);
        QThreadPool::globalInstance()->waitForDone();
        QCOMPARE(requests.loadAcquire(), 0);

        // When it does, the views look again
        home.online("b");
        QCOMPARE(spy.changed.count(), 1);
        QCOMPARE(spy.changed[0][0].toModelIndex().row(), 0);
        QCOMPARE(spy.changed[0][1].toModelIndex().row(), 1);
        spy.clear();

        // One request, however often they look
        QCOMPARE(home.cover(0), PLACEHOLDER);
        QCOMPARE(home.cover(0), PLACEHOLDER);
        QTRY_COMPARE(spy.changed.count(), 1);
        QCOMPARE(spy.changed[0][0].toModelIndex().row(), 0);
        QCOMPARE(spy.changed[0][2].value<QVector<int>>(), QVector<int>{home.games.roleNames().key("boxart")});
        QCOMPARE(requests.loadAcquire(), 1);
        QCOMPARE(asked.address, QString("b.test"));
        QCOMPARE(asked.httpsPort, 47984);
        QCOMPARE(asked.appId, 1);
        QCOMPARE(asked.certificate, certificate);
        QVERIFY(home.cover(0).isLocalFile());
        QCOMPARE(QImage(home.cover(0).toLocalFile()).pixelColor(5, 5), QColor(Qt::red));
        QCOMPARE(home.names()[0], QString("Anno"));
    }

    void coverFailsThenWorks()
    {
        QAtomicInt requests;
        QAtomicInt works;
        FakeNetwork::cover = [&](const FakeNetwork::CoverRequest&) {
            requests.ref();
            return works.loadAcquire() ? picture(Qt::red) : QImage();
        };
        Home home;
        home.online("b");
        home.games.showPc("b", false);
        ModelSpy spy(&home.games);
        QCOMPARE(home.cover(0), PLACEHOLDER);
        // It tries twice
        QTRY_COMPARE(requests.loadAcquire(), 2);
        // Asked again once the failure is known: a new request
        works.storeRelease(1);
        QTRY_VERIFY(home.cover(0).isLocalFile());
        QTRY_VERIFY(spy.changed.count() > 0);
    }

    // A PC that hangs lets the next one have threads of its own, but it gets no more when that ends
    void coverThreadsGoBack()
    {
        QSemaphore waitingA, waitingC, answersA, answersC;
        FakeNetwork::cover = [&](const FakeNetwork::CoverRequest& request) {
            const bool isA = request.address == "a.test";
            (isA ? waitingA : waitingC).release();
            (isA ? answersA : answersC).acquire();
            return picture(Qt::red);
        };
        QList<StoredPc> pcs = threePcs();
        for (int id = 1; id <= 20; id++) {
            pcs[2].games += {id, QString("Game %1").arg(id)};
        }
        store(pcs);
        Home home;
        const auto letGo = qScopeGuard([&] { answersA.release(1000); answersC.release(1000); });
        home.online("a");
        home.online("c");
        for (const char* uuid : {"a", "c"}) {
            home.games.showPc(uuid, false);
            for (int row = 0; row < home.games.rowCount(QModelIndex()); row++) {
                home.cover(row);
            }
        }
        QVERIFY(waitingA.tryAcquire(4, 5000));
        QVERIFY(waitingC.tryAcquire(4, 5000));
        answersA.release(4);
        QVERIFY2(!waitingC.tryAcquire(1, 300), "More than 4 requests at once");
        answersC.release(1);
        QVERIFY(waitingC.tryAcquire(1, 5000));
    }

    void coversOfAnotherPc()
    {
        // The answers of A wait until the test lets them go
        QSemaphore waiting, answers;
        FakeNetwork::cover = [&](const FakeNetwork::CoverRequest& request) {
            if (request.address == "a.test") {
                waiting.release();
                answers.acquire();
                return picture(Qt::red);
            }
            return picture(Qt::green);
        };
        Home home;
        // Before home goes, which waits for them
        const auto letGo = qScopeGuard([&] { answers.release(1000); });
        home.online("a");
        home.online("b");
        home.games.showPc("a", false);
        for (int row = 0; row < 4; row++) {
            QCOMPARE(home.cover(row), PLACEHOLDER);
        }
        // All threads are busy
        QVERIFY(waiting.tryAcquire(4, 5000));

        QElapsedTimer timer;
        timer.start();
        home.games.showPc("b", false);
        QVERIFY2(timer.elapsed() < 50, QByteArray::number(timer.elapsed()));

        // B's cover doesn't wait behind them. Its games have the same ids as A's.
        ModelSpy spy(&home.games);
        QCOMPARE(home.cover(0), PLACEHOLDER);
        QTRY_COMPARE(spy.changed.count(), 1);
        QCOMPARE(QImage(home.cover(0).toLocalFile()).pixelColor(5, 5), QColor(Qt::green));
        spy.clear();

        // A's answers change nothing here; the pictures are kept for later
        const QString folder = Path::getBoxArtCacheDir();
        answers.release(4);
        QTRY_VERIFY(QFile::exists(folder + "/a/4.png") && QFile::exists(folder + "/a/2.png"));
        QTest::qWait(50);
        QCOMPARE(spy.changed.count(), 0);
        QCOMPARE(home.cover(1), PLACEHOLDER);
        QTRY_COMPARE(spy.changed.count(), 1);
        QCOMPARE(QImage(home.cover(1).toLocalFile()).pixelColor(5, 5), QColor(Qt::green));
        home.games.showPc("a", false);
        QCOMPARE(QImage(home.cover(1).toLocalFile()).pixelColor(5, 5), QColor(Qt::red));
    }

    void coversOfADeletedPc()
    {
        QSemaphore waiting, answers;
        QAtomicInt answered;
        FakeNetwork::cover = [&](const FakeNetwork::CoverRequest&) {
            waiting.release();
            answers.acquire();
            answered.ref();
            return picture(Qt::red);
        };
        Home home;
        // Before home goes, which waits for them
        const auto letGo = qScopeGuard([&] { answers.release(1000); });
        home.online("a");
        home.games.showPc("a", false);
        for (int row = 0; row < 4; row++) {
            home.cover(row);
        }
        QVERIFY(waiting.tryAcquire(4, 5000));
        ModelSpy spy(&home.games);

        QElapsedTimer timer;
        timer.start();
        home.computers.deleteComputer(0);
        QVERIFY2(timer.elapsed() < 50, QByteArray::number(timer.elapsed()));
        QCOMPARE(home.names(), QStringList());
        QCOMPARE(spy.take(), QString("1 0 0 0"));
        // Now the PC itself is gone too
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        answers.release(4);
        QTRY_COMPARE(answered.loadAcquire(), 4);
        QTest::qWait(50);
        QCOMPARE(spy.changed.count(), 0);
        QVERIFY2(!QFile::exists(Path::getBoxArtCacheDir() + "/a"), "The covers of a deleted PC came back");
    }

    void coverFolders_data()
    {
        QTest::addColumn<QString>("uuid");
        QTest::addColumn<bool>("asItIs");
        QTest::newRow("uuid") << "1F3c-00aB-9" << true;
        // What another one could be replaced by
        QTest::newRow("a hash") << QString(QCryptographicHash::hash("..", QCryptographicHash::Sha256).toHex()) << true;
        QTest::newRow("too long") << QString(65, 'a') << false;
        QTest::newRow("two up") << "../.." << false;
        QTest::newRow("up") << ".." << false;
        QTest::newRow("the cache") << "." << false;
        QTest::newRow("empty") << "" << false;
        QTest::newRow("slash") << "a/b" << false;
        QTest::newRow("backslash") << "a\\b" << false;
        QTest::newRow("drive") << "C:" << false;
        QTest::newRow("absolute") << QFileInfo(Path::getBoxArtCacheDir()).path() + "/beside" << false;
        QTest::newRow("line end") << "1F3c\n" << false;
        QTest::newRow("not ASCII") << QString::fromUtf8("\xc3\xa8") << false;
    }

    // The uuid is what a PC or a file says: its covers stay in one folder of the cache, whatever it is
    void coverFolders()
    {
        QFETCH(QString, uuid);
        QFETCH(bool, asItIs);
        const QString cache = Path::getBoxArtCacheDir();
        const QString around = QFileInfo(cache).path();

        // Should this ever fail, it writes and deletes only in the temporary folder
        QVERIFY(QFileInfo(around).path().startsWith(s_SettingsDir + '/'));
        const QString before = QDir::currentPath();
        QVERIFY(QDir().mkpath(s_SettingsDir + "/current"));
        QVERIFY(QDir::setCurrent(s_SettingsDir + "/current"));
        const auto back = qScopeGuard([&] { QDir::setCurrent(before); });

        const QStringList others = {cache + "/b/1.png", cache + "/a/b/1.png", cache + "/loose.txt",
                                    around + "/beside/keep.txt", around + "/keep.txt",
                                    QFileInfo(around).path() + "/keep.txt", s_SettingsDir + "/current/keep.txt"};
        for (const QString& other : others) {
            QVERIFY(QDir().mkpath(QFileInfo(other).path()));
            QFile file(other);
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write("x") == 1);
        }

        FakeNetwork::cover = [](const FakeNetwork::CoverRequest&) { return picture(Qt::red); };
        store({{uuid, "Attic", {{1, "Celeste"}}}, {"b", "Bath", {}}});
        Home home;
        home.online(uuid);
        BoxArtManager covers;
        QSignalSpy spy(&covers, &BoxArtManager::boxArtLoadComplete);
        covers.loadBoxArt(home.pc(uuid), home.pc(uuid)->appList[0]);
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy[0][0].toString(), uuid);
        const QFileInfo picture(spy[0][2].toUrl().toLocalFile());
        const QFileInfo folder(picture.path());
        QCOMPARE(picture.fileName(), QString("1.png"));
        QCOMPARE(folder.canonicalPath(), QFileInfo(cache).canonicalFilePath());
        QCOMPARE(folder.fileName() == uuid, asItIs);
        // No uuid that stays as it is can be the name of a replaced one
        QCOMPARE(folder.fileName().startsWith('_'), !asItIs);
        QVERIFY(folder.fileName() != "a" && folder.fileName() != "b");
        QCOMPARE(covers.loadBoxArt(home.pc(uuid), home.pc(uuid)->appList[0]), spy[0][2].toUrl());

        // A deletion that takes this uuid as it is would empty the real drive, so never try it. Loading and
        // deleting find the folder in the same way, which the other rows show.
        if (uuid == "C:") {
            return;
        }
        home.manager.deleteHost(home.pc(uuid));
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QVERIFY(!QFileInfo::exists(folder.filePath()));
        for (const QString& other : others) {
            QVERIFY2(QFile::exists(other), qPrintable(other));
        }
    }

    // Closing the app doesn't ask for the covers that still wait
    void coversWhenTheModelGoes()
    {
        QSemaphore waiting, answers;
        QAtomicInt requests;
        FakeNetwork::cover = [&](const FakeNetwork::CoverRequest&) {
            requests.ref();
            waiting.release();
            answers.acquire();
            return picture(Qt::red);
        };
        QList<StoredPc> pcs = threePcs();
        for (int i = 10; i < 40; i++) {
            pcs[0].games += {i, QString::number(i)};
        }
        store(pcs);
        Home home;
        home.online("a");
        auto games = std::make_unique<AppModel>();
        games->initialize(&home.manager);
        games->showPc("a", false);
        for (int row = 0; row < 30; row++) {
            games->data(games->index(row, 0), games->roleNames().key("boxart"));
        }
        QVERIFY(waiting.tryAcquire(4, 5000));
        const std::unique_ptr<QThread> release(QThread::create([&] { QThread::msleep(100); answers.release(1000); }));
        release->start();
        games.reset();
        release->wait();
        QCOMPARE(requests.loadAcquire(), 4);
    }

    // The deletion runs on another thread, which may be late
    void deletedPcStaysAway()
    {
        Home home;
        home.online("a");
        home.games.showPc("a", false);
        QCOMPARE(home.selected.uuid(), QString("a"));
        QThreadPool* pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        const auto restore = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
        QSemaphore blocked, go;
        pool->setMaxThreadCount(1);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        pool->start([&] { blocked.release(); go.acquire(); });
#else
        pool->start(QRunnable::create([&] { blocked.release(); go.acquire(); }));
#endif
        const auto letGo = qScopeGuard([&] { go.release(); pool->waitForDone(); });
        blocked.acquire();

        ModelSpy spy(&home.computers);
        home.computers.deleteComputer(0);
        QCOMPARE(spy.take(), QString("0 0 1 0"));
        QCOMPARE(home.computers.indexOf("a"), -1);
        home.online("b");
        QCOMPARE(home.computers.rowCount(QModelIndex()), 2);
        QCOMPARE(home.computers.indexOf("a"), -1);
        QCOMPARE(spy.take(), QString("0 0 0 0"));
        home.games.showPc("a", false);
        QCOMPARE(home.names(), QStringList());
    }

    void indexOfAPc()
    {
        Home home;
        QCOMPARE(home.computers.indexOf("a"), 0);
        QCOMPARE(home.computers.indexOf("c"), 2);
        QCOMPARE(home.computers.indexOf("x"), -1);
        QCOMPARE(home.computers.indexOf(""), -1);
    }

    void pairingNamesThePc()
    {
        Home home;
        home.online("b", NvComputer::PS_NOT_PAIRED);
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        int cardThen = -1;
        connect(&home.computers, &ComputerModel::pairingCompleted, &home.computers, [&] {
            cardThen = home.selected.pc().toMap().value("cardState").toInt();
        });

        FakeNetwork::pairing = [](const QString& pin) { return pin == "1234" ? NvPairingManager::PAIRED : NvPairingManager::PIN_WRONG; };
        home.computers.pairComputer(home.computers.indexOf("b"), "0000");
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy[0][0].toString(), QString("b"));
        QVERIFY(!spy[0][1].value<QVariant>().toString().isEmpty());
        QCOMPARE(cardThen, int(ComputerModel::NotPaired));

        home.computers.pairComputer(home.computers.indexOf("b"), "1234");
        QTRY_COMPARE(spy.count(), 2);
        QCOMPARE(spy[1][0].toString(), QString("b"));
        // In QML: undefined
        QVERIFY(!spy[1][1].value<QVariant>().isValid());
        // Its card already says so
        QCOMPARE(cardThen, int(ComputerModel::Online));
    }

    // An attempt that was given up answers late: only its number tells it from the next one
    void pairingAttempts()
    {
        QSemaphore first;
        FakeNetwork::pairing = [&](const QString& pin) {
            if (pin == "0000") {
                first.acquire();
            }
            return NvPairingManager::PIN_WRONG;
        };
        Home home;
        const auto letGo = qScopeGuard([&] { first.release(10); });
        FakeComputerModel fake;
        fake.reset({{"a", "Attic"}, {"b", "Bath"}});
        for (const char* uuid : {"a", "b"}) {
            home.online(uuid, NvComputer::PS_NOT_PAIRED);
        }
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        QSignalSpy fakeSpy(&fake, &FakeComputerModel::pairingCompleted);
        // The uuid and attempt of each answer
        const auto answers = [](const QSignalSpy& spy) {
            QStringList answers;
            for (const QList<QVariant>& answer : spy) {
                answers += answer[0].toString() + answer[2].toString();
            }
            return answers;
        };

        const int one = home.computers.pairComputer(1, "0000");
        const int two = home.computers.pairComputer(1, "1111");
        QVERIFY(one != 0 && two != 0 && one != two);
        QTRY_COMPARE(answers(spy), (QStringList{"b" + QString::number(two)}));
        const int three = home.computers.pairComputer(0, "2222");
        QVERIFY(three != 0 && three != one && three != two);
        QTRY_COMPARE(spy.count(), 2);
        first.release();
        QTRY_COMPARE(answers(spy), (QStringList{"b" + QString::number(two), "a" + QString::number(three), "b" + QString::number(one)}));

        const int fakeOne = fake.pairComputer(1, "0000");
        const int fakeTwo = fake.pairComputerWithOTP(1, "1111", "");
        const int fakeThree = fake.pairComputer(0, "2222");
        QCOMPARE((QSet<int>{0, fakeOne, fakeTwo, fakeThree}).size(), 4);
        fake.finishPairing("b", "No");
        fake.finishPairing("a", "No");
        fake.finishPairing("b", "No", fakeOne);
        QCOMPARE(answers(fakeSpy), (QStringList{"b" + QString::number(fakeTwo), "a" + QString::number(fakeThree), "b" + QString::number(fakeOne)}));

        // A one-time password counts with the PINs
        const int four = home.computers.pairComputerWithOTP(1, "3333", "");
        QVERIFY(four != 0 && four != one && four != two && four != three);
        QTRY_COMPARE(answers(spy).mid(3), (QStringList{"b" + QString::number(four)}));
    }

    // Its covers couldn't be asked for before
    void pairingAsksForCovers()
    {
        FakeNetwork::pairing = [](const QString& pin) { return pin == "1234" ? NvPairingManager::PAIRED : NvPairingManager::PIN_WRONG; };
        FakeNetwork::cover = [](const FakeNetwork::CoverRequest&) { return picture(Qt::red); };
        Home home;
        home.online("b", NvComputer::PS_NOT_PAIRED);
        home.games.showPc("b", false);
        QCOMPARE(home.cover(0), PLACEHOLDER);
        ModelSpy spy(&home.games);
        QSignalSpy paired(&home.computers, &ComputerModel::pairingCompleted);
        home.computers.pairComputer(1, "0000");
        QTRY_COMPARE(paired.count(), 1);
        QCOMPARE(spy.changed.count(), 0);
        home.computers.pairComputer(1, "1234");
        QTRY_COMPARE(paired.count(), 2);
        QCOMPARE(spy.changed.count(), 1);
        QCOMPARE(spy.changed[0][2].value<QVector<int>>(), QVector<int>{home.games.roleNames().key("boxart")});
        QCOMPARE(home.cover(0), PLACEHOLDER);
        QTRY_VERIFY(home.cover(0).isLocalFile());
    }

    // A polling thread told of a change, and the PC is deleted before the GUI thread hears it. Shows a use
    // after free with AddressSanitizer.
    void changeOfADeletedPc()
    {
        Home home;
        home.online("b", NvComputer::PS_PAIRED, 0);
        home.games.showPc("b", false);
        QSignalSpy told(&home.manager, &ComputerManager::computerStateChanged);
        QVERIFY(QMetaObject::invokeMethod(&home.manager, "handleComputerStateChanged", Qt::QueuedConnection, Q_ARG(NvComputer*, home.pc("a"))));
        QVERIFY(QMetaObject::invokeMethod(&home.manager, "handleComputerStateChanged", Qt::QueuedConnection, Q_ARG(NvComputer*, home.pc("b"))));
        home.computers.deleteComputer(1);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        ModelSpy computers(&home.computers), games(&home.games);
        QCoreApplication::processEvents();
        QCOMPARE(told.count(), 1);
        QCOMPARE(computers.changed.count(), 1);
        QCOMPARE(games.changed.count(), 0);
        QCOMPARE(home.computers.rowCount(QModelIndex()), 2);
    }

    void pairingIsStored_data() { pairingWays(); }

    void pairingIsStored()
    {
        QFETCH(QString, waitAt);
        QSslCertificate certificate;
        if (QSslSocket::supportsSsl()) {
            FakeNetwork::pairedCertificate = IdentityManager::get()->getCertificate();
            certificate = QSslCertificate(FakeNetwork::pairedCertificate);
            QVERIFY(!certificate.isNull());
        }
        FakeNetwork::pairing = [](const QString&) { return NvPairingManager::PAIRED; };
        FakeNetwork::request = [](const QString&, const QString& arguments) { return otpAnswer(arguments); };
        {
            Home home;
            home.online("b", NvComputer::PS_NOT_PAIRED);
            QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
            pair(home, 1, waitAt);
            QTRY_COMPARE(spy.count(), 1);
            QVERIFY2(!spy[0][1].value<QVariant>().isValid(), qPrintable(spy[0][1].value<QVariant>().toString()));
            QCOMPARE(home.card("b"), int(ComputerModel::Online));
            QCOMPARE(home.pc("b")->serverCert, certificate);
        }
        Home again;
        QCOMPARE(again.pc("b")->serverCert, certificate);
        QCOMPARE(storedPcs(), (QStringList{"a", "b", "c"}));
    }

    void lateAnswerAfterPairing_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::newRow("never paired") << QByteArray();
        QTest::newRow("had another certificate") << QByteArray(OLD_CERTIFICATE);
    }

    // The PC was asked how it is before it was paired, and says so after: "not paired"
    void lateAnswerAfterPairing()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which certificates need");
        }
        QFETCH(QByteArray, before);
        FakeNetwork::pairedCertificate = IdentityManager::get()->getCertificate();
        const QSslCertificate certificate(FakeNetwork::pairedCertificate);
        FakeNetwork::pairing = [](const QString&) { return NvPairingManager::PAIRED; };
        QSemaphore asked, answer;
        FakeNetwork::serverInfo = [&](const QString&, const QSslCertificate& known) {
            asked.release();
            answer.acquire();
            return QString("<uniqueid>b</uniqueid><hostname>Bath</hostname><PairStatus>%1</PairStatus>").arg(known == certificate);
        };
        store({{"b", "Bath", {{1, "Anno"}}}});
        QSettings settings;
        settings.beginWriteArray("hosts", 1);
        settings.setArrayIndex(0);
        settings.setValue("srvcert", before);
        settings.endArray();
        settings.sync();
        StreamingPreferences::get()->enableMdns = false;

        Home home;
        const auto letGo = qScopeGuard([&] { answer.release(100); });
        QCOMPARE(home.pc("b")->serverCert, QSslCertificate(before));
        QTest::ignoreMessage(QtWarningMsg, "mDNS is disabled by user preference");
        home.manager.startPolling();
        QVERIFY(asked.tryAcquire(1, 5000));
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        home.computers.pairComputer(0, "1234");
        QTRY_COMPARE(spy.count(), 1);
        answer.release();
        // The next time it asks, with the new certificate
        QVERIFY(asked.tryAcquire(1, 10000));
        QCoreApplication::processEvents();
        QCOMPARE(home.card("b"), int(ComputerModel::Online));
        QCOMPARE(home.pc("b")->serverCert, certificate);
        home.manager.stopPollingAsync();
    }

    // One that fails at its last step leaves the PC as it was
    void failedPairingChangesNothing()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which a one-time password needs");
        }
        FakeNetwork::request = [](const QString&, const QString& arguments) {
            return arguments.contains("pairchallenge") ? QString("<paired>0</paired>") : otpAnswer(arguments);
        };
        Home home;
        home.online("b", NvComputer::PS_NOT_PAIRED);
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        home.computers.pairComputerWithOTP(1, "1234", "");
        QTRY_COMPARE(spy.count(), 1);
        QVERIFY(spy[0][1].value<QVariant>().isValid());
        QCOMPARE(home.card("b"), int(ComputerModel::NotPaired));
        QVERIFY(home.pc("b")->serverCert.isNull());
    }

    void otpErrors_data()
    {
        QTest::addColumn<int>("state");
        QTest::addColumn<QString>("error");
        QTest::newRow("refused") << int(NvPairingManager::PIN_WRONG) << "The PC didn't accept the PIN or passphrase. Get a new one-time password from Apollo and try again.";
        QTest::newRow("not active") << int(NvPairingManager::OTP_NOT_ACTIVE) << "No one-time password is active on the PC. Get a new one from Apollo and try again.";
        QTest::newRow("not available") << int(NvPairingManager::OTP_NOT_AVAILABLE) << "The PC can't pair with a one-time password right now. Check that Apollo is running on it, then try again.";
        QTest::newRow("failed") << int(NvPairingManager::FAILED) << "Pairing didn't work. Try again.";
        QTest::newRow("already pairing") << int(NvPairingManager::ALREADY_IN_PROGRESS) << "Pairing didn't work. Try again.";
    }

    // What each end of a pairing with a one-time password says. How they come about is in tst_pairinglog.
    void otpErrors()
    {
        QFETCH(int, state);
        FakeNetwork::pairing = [=](const QString&) { return NvPairingManager::PairState(state); };
        Home home;
        home.online("b", NvComputer::PS_NOT_PAIRED);
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        home.computers.pairComputerWithOTP(1, "1234", "");
        QTRY_COMPARE(spy.count(), 1);
        QTEST(spy[0][1].value<QVariant>().toString(), "error");
        QCOMPARE(home.card("b"), int(ComputerModel::NotPaired));
    }

    void pinErrors_data()
    {
        // Throws, or says how it ended
        QTest::addColumn<std::function<NvPairingManager::PairState()>>("end");
        QTest::addColumn<int>("gameId");
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("logged");
        using State = NvPairingManager::PairState;
        const auto row = [](const char* name, const std::function<State()>& end, const char* error, const char* logged = "", int gameId = 0) {
            QTest::newRow(name) << end << gameId << error << logged;
        };
        const auto network = [](QNetworkReply::NetworkError code) {
            return [code]() -> State { throw QtNetworkReplyException(code, "private http://pc/"); };
        };
        const char* noNetwork = "The PC didn't answer. Check that it's on and connected to the network, then try again.";
        const char* other = "Pairing didn't work. Try again.";
        row("wrong PIN", [] { return NvPairingManager::PIN_WRONG; }, "The PIN entered on the PC didn't match. Try again.");
        row("failed", [] { return NvPairingManager::FAILED; }, "Pairing didn't work. Try again.");
        row("failed while a game runs", [] { return NvPairingManager::FAILED; }, "Pairing doesn't work while a game is still running on the PC. Quit it or restart the PC, then try again.", "", 7);
        row("already pairing", [] { return NvPairingManager::ALREADY_IN_PROGRESS; }, "The PC is busy with another pairing. Wait a moment, then try again.");
        row("no answer", network(QNetworkReply::TimeoutError), noNetwork, "Network error: 4");
        row("not running", network(QNetworkReply::ConnectionRefusedError), noNetwork, "Network error: 1");
        row("404", network(QNetworkReply::ContentNotFoundError), other, "Network error: 203");
        row("refused", []() -> State { throw GfeHttpResponseException(503, "private"); }, other, "HTTP error: 503");
        // As when our own certificate can't be read
        row("anything else", []() -> State { throw std::runtime_error("no certificate"); }, other, "General error: no certificate");
    }

    void pinErrors()
    {
        QFETCH(std::function<NvPairingManager::PairState()>, end);
        QFETCH(int, gameId);
        QFETCH(QString, logged);
        FakeNetwork::pairing = [=](const QString&) { return end(); };
        Home home;
        home.online("b", NvComputer::PS_NOT_PAIRED, gameId);
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        // The whole line, so nothing of what the PC said
        if (!logged.isEmpty()) {
            QTest::ignoreMessage(QtWarningMsg, qPrintable("PendingPairingTask: " + logged));
        }
        home.computers.pairComputer(1, "1234");
        QTRY_COMPARE(spy.count(), 1);
        QTEST(spy[0][1].value<QVariant>().toString(), "error");
    }

    // The PC keeps the request of a PIN open until somebody types it there, also when the user gave up
    void givenUpPinsHoldNothingUp()
    {
        QThreadPool* pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        const auto back = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
        // As on the oldest Mac
        pool->setMaxThreadCount(4);
        QSemaphore waiting, answer;
        FakeNetwork::pairing = [&](const QString& pin) {
            if (pin == "0000") {
                waiting.release();
                answer.acquire();
            }
            return NvPairingManager::PIN_WRONG;
        };
        Home home;
        const auto letGo = qScopeGuard([&] { answer.release(100); });
        home.online("b", NvComputer::PS_NOT_PAIRED);
        home.offline("a");
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        for (int i = 0; i < 20; i++) {
            home.computers.pairComputer(1, "0000");
        }
        QVERIFY(waiting.tryAcquire(20, 5000));

        // Another attempt, waking a PC, and deleting one
        const int attempt = home.computers.pairComputer(1, "1111");
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy[0][2].toInt(), attempt);
        home.computers.wakeComputer(0);
        QVERIFY(pool->waitForDone(5000));
        QVERIFY(!FakeNetwork::takeWakePackets().isEmpty());
        home.computers.deleteComputer(1);
        QVERIFY(pool->waitForDone(5000));
    }

    void deletedWhilePairing_data() { pairingWays(); }

    // Shows a use after free with AddressSanitizer
    void deletedWhilePairing()
    {
        QFETCH(QString, waitAt);
        QSemaphore waiting, answer;
        FakeNetwork::pairing = [&](const QString&) {
            waiting.release();
            answer.acquire();
            return NvPairingManager::PAIRED;
        };
        FakeNetwork::request = [&](const QString&, const QString& arguments) {
            if (arguments.contains(waitAt)) {
                waiting.release();
                answer.acquire();
            }
            return otpAnswer(arguments);
        };
        {
            Home home;
            const auto letGo = qScopeGuard([&] { answer.release(100); });
            home.online("b", NvComputer::PS_NOT_PAIRED);
            QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
            pair(home, 1, waitAt);
            QVERIFY(waiting.tryAcquire(1, 5000));

            QElapsedTimer timer;
            timer.start();
            home.computers.deleteComputer(1);
            QVERIFY2(timer.elapsed() < 50, QByteArray::number(timer.elapsed()));
            // The deletion doesn't wait for the pairing
            QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
            QCOMPARE(pairingPool(home)->activeThreadCount(), 1);

            ModelSpy changes(&home.computers);
            QSignalSpy told(&home.manager, &ComputerManager::computerStateChanged);
            QSignalSpy paired(&home.manager, &ComputerManager::pairingCompleted);
            answer.release(100);
            QVERIFY(pairingPool(home)->waitForDone(5000));
            // What the task told is in the queue now
            QCoreApplication::processEvents();
            QCOMPARE(spy.count(), 0);
            QCOMPARE(paired.count(), 0);
            QCOMPARE(told.count(), 0);
            QCOMPARE(changes.changed.count(), 0);
            QCOMPARE(changes.take(), QString("0 0 0 0"));
            QCOMPARE(home.computers.indexOf("b"), -1);
        }
        QCOMPARE(storedPcs(), (QStringList{"a", "c"}));
    }

    void closingWhilePairing_data() { pairingWays(); }

    // As main() does it: the requests are aborted, then it waits for the pool and deletes the manager
    void closingWhilePairing()
    {
        QFETCH(QString, waitAt);
        QSemaphore waiting, aborted;
        FakeNetwork::pairing = [&](const QString&) -> NvPairingManager::PairState {
            waiting.release();
            aborted.acquire();
            abortRequest();
        };
        FakeNetwork::request = [&](const QString&, const QString& arguments) {
            if (arguments.contains(waitAt)) {
                waiting.release();
                aborted.acquire();
                abortRequest();
            }
            return otpAnswer(arguments);
        };
        QElapsedTimer timer;
        {
            Home home;
            const auto letGo = qScopeGuard([&] { aborted.release(100); });
            home.online("a", NvComputer::PS_NOT_PAIRED);
            home.online("b", NvComputer::PS_NOT_PAIRED);
            pair(home, 1, waitAt);
            pair(home, 0, waitAt);
            QVERIFY(waiting.tryAcquire(2, 5000));
            // One of them deleted, too
            home.computers.deleteComputer(1);
            const char* warning = waitAt.isEmpty() ? "PendingPairingTask: Network error: 4" : "PendingOTPPairingTask: Network error: 4";
            QTest::ignoreMessage(QtWarningMsg, warning);
            QTest::ignoreMessage(QtWarningMsg, warning);
            timer.start();
            // One after the other: ignoreMessage() of Qt 5 isn't for two threads at once
            aborted.release();
            QTRY_COMPARE(pairingPool(home)->activeThreadCount(), 1);
            aborted.release(100);
            QVERIFY(QThreadPool::globalInstance()->waitForDone(30000));
        }
        QVERIFY2(timer.elapsed() < 500, QByteArray::number(timer.elapsed()));
        QCOMPARE(storedPcs(), (QStringList{"a", "c"}));
    }

    void quittingAGame()
    {
        QSemaphore waiting, answer;
        FakeNetwork::request = [&](const QString&, const QString&) -> QString {
            waiting.release();
            answer.acquire();
            abortRequest();
        };
        Home home;
        const auto letGo = qScopeGuard([&] { answer.release(100); });
        home.online("a", NvComputer::PS_PAIRED, 2);
        home.online("b", NvComputer::PS_PAIRED, 2);
        QSignalSpy done(&home.manager, &ComputerManager::quitAppCompleted);

        // It fails. When the game ends by itself later, that isn't the answer.
        home.games.showPc("a", false);
        home.games.quitRunningApp();
        answer.release();
        QTRY_COMPARE(done.count(), 1);
        home.run("a", 0);
        QCOMPARE(done.count(), 1);
        QVERIFY(waiting.tryAcquire(1, 5000));

        // Deleted while it runs: shows a use after free with AddressSanitizer
        home.games.showPc("b", false);
        home.games.quitRunningApp();
        QVERIFY(waiting.tryAcquire(1, 5000));
        home.computers.deleteComputer(1);
        QTRY_COMPARE(QThreadPool::globalInstance()->activeThreadCount(), 1);
        answer.release();
        QTRY_COMPARE(done.count(), 2);
    }

    // It ended by itself before the user's "Quit" came: the page that waits for the answer goes on
    void quittingWhatHasEnded()
    {
        Home home;
        home.online("a", NvComputer::PS_PAIRED, 0);
        home.games.showPc("a", false);
        QSignalSpy done(&home.manager, &ComputerManager::quitAppCompleted);
        home.games.quitRunningApp();
        // Not before the call is over
        QCOMPARE(done.count(), 0);
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(!done[0][0].value<QVariant>().isValid());
        // Once
        home.run("a", 2);
        home.run("a", 0);
        QCOMPARE(done.count(), 1);
    }

    // A stored PC is known by nothing else yet, whatever was in the memory before
    void storedPcHasAllItsMembers()
    {
        alignas(NvComputer) uchar memory[2][sizeof(NvComputer)];
        memset(memory, 0xa5, sizeof(memory));
        QSettings settings;
        settings.beginReadArray("hosts");
        settings.setArrayIndex(0);
        NvComputer* const pcs[] = {new (memory[0]) NvComputer(settings), new (memory[1]) NvComputer};
        settings.endArray();
        for (NvComputer* pc : pcs) {
            QCOMPARE(pc->serverPermissions, 0u);
            QCOMPARE(int(pc->state), int(NvComputer::CS_UNKNOWN));
            QCOMPARE(int(pc->pairState), int(NvComputer::PS_UNKNOWN));
            QCOMPARE(int(pc->activeHttpsPort), 0);
            QCOMPARE(pc->currentGameId, 0);
            QCOMPARE(pc->maxLumaPixelsHEVC, 0);
            QCOMPARE(pc->serverCodecModeSupport, 0);
            QCOMPARE(pc->isSupportedServerVersion, true);
            QCOMPARE(pc->hasCustomName, false);
            QCOMPARE(pc->isNvidiaServerSoftware, false);
        }
        for (NvComputer* pc : pcs) {
            pc->~NvComputer();
        }
    }

    void addedByAddress_data()
    {
        QTest::addColumn<bool>("deleted");
        QTest::newRow("stays") << false;
        // Shows a use after free with AddressSanitizer
        QTest::newRow("deleted meanwhile") << true;
    }

    // The app asks for the address on the Internet when the PC is in the list already, and that takes a while
    void addedByAddress()
    {
        QFETCH(bool, deleted);
        FakeNetwork::serverInfo = [](const QString&, const QSslCertificate&) {
            return QString("<uniqueid>n</uniqueid><hostname>New</hostname><PairStatus>0</PairStatus>");
        };
        QSemaphore asked, answer;
        FakeNetwork::externalAddress = [&] {
            asked.release();
            answer.acquire();
            return QHostAddress("203.0.113.9");
        };
        Home home;
        const auto letGo = qScopeGuard([&] { answer.release(100); });
        QSignalSpy added(&home.manager, &ComputerManager::computerAddCompleted);
        QTest::ignoreMessage(QtWarningMsg, "Unable to check for reachability within 3 seconds");
        home.manager.addNewHostManually("192.168.77.5");
        QVERIFY(asked.tryAcquire(1, 5000));
        // Another PC changes, so the page sees the new one, too
        home.online("a");
        QVERIFY(home.computers.indexOf("n") >= 0);
        if (deleted) {
            home.computers.deleteComputer(home.computers.indexOf("n"));
            // The only one left is the one that adds it
            QTRY_COMPARE(QThreadPool::globalInstance()->activeThreadCount(), 1);
        }
        answer.release();
        QTRY_COMPARE(added.count(), 1);
        QCOMPARE(added[0][0].value<QVariant>().toBool(), true);
        QThreadPool::globalInstance()->waitForDone();
        QCoreApplication::processEvents();
        QCOMPARE(home.computers.indexOf("n") < 0, deleted);
        if (!deleted) {
            QCOMPARE(home.pc("n")->remoteAddress.address(), QString("203.0.113.9"));
            QCOMPARE(home.pc("n")->manualAddress.address(), QString("192.168.77.5"));
        }
    }

    void pairingOfADeletedPc()
    {
        Home home;
        home.online("b", NvComputer::PS_NOT_PAIRED);
        NvComputer* gone = home.pc("b");
        QSignalSpy spy(&home.computers, &ComputerModel::pairingCompleted);
        home.computers.deleteComputer(home.computers.indexOf("b"));
        QThreadPool::globalInstance()->waitForDone();
        emit home.manager.pairingCompleted(gone, "Too late", 1);
        QCOMPARE(spy.count(), 0);
    }

    void waking()
    {
        Home home;
        home.computers.setWakingTime(60000);
        home.offline("a");
        home.selected.choose("a");
        ModelSpy spy(&home.computers);
        const auto inPc = [&] { return home.selected.pc().toMap().value("waking").toBool(); };
        QCOMPARE(home.role("a", "waking").toBool(), false);
        QVERIFY(!inPc());

        home.computers.wakeComputer(0);
        QCOMPARE(home.role("a", "waking").toBool(), true);
        QCOMPARE(home.role("b", "waking").toBool(), false);
        QVERIFY(inPc());
        QCOMPARE(spy.changed.count(), 1);
        QThreadPool::globalInstance()->waitForDone();
        const QByteArrayList packets = FakeNetwork::takeWakePackets();
        QVERIFY(!packets.isEmpty());
        QCOMPARE(packets[0], QByteArray::fromHex("ffffffffffff") + MAC.repeated(16));

        // Still off
        home.change("a", [](NvComputer&) {});
        QVERIFY(inPc());
        // It answers; and going off again later is no waking
        home.online("a");
        QVERIFY(!inPc());
        home.offline("a");
        QVERIFY(!inPc());
    }

    void wakingEnds()
    {
        Home home;
        home.offline("a");
        home.selected.choose("a");
        home.computers.setWakingTime(200);
        home.computers.wakeComputer(0);
        QSignalSpy pc(&home.selected, &SelectedPc::pcChanged);
        QCOMPARE(home.role("a", "waking").toBool(), true);
        QTRY_COMPARE(pc.count(), 1);
        QCOMPARE(home.role("a", "waking").toBool(), false);
        QCOMPARE(home.selected.pc().toMap().value("waking").toBool(), false);
    }

    void wakesOnlyWhatCanWake()
    {
        Home home;
        home.online("a");
        home.computers.wakeComputer(0);
        QCOMPARE(home.role("a", "waking").toBool(), false);
        home.change("b", [](NvComputer& computer) { computer.state = NvComputer::CS_OFFLINE; computer.macAddress.clear(); });
        home.computers.wakeComputer(1);
        QCOMPARE(home.role("b", "waking").toBool(), false);
        QThreadPool::globalInstance()->waitForDone();
        QVERIFY(FakeNetwork::takeWakePackets().isEmpty());
    }

    void deletedWhileWaking()
    {
        Home home;
        home.offline("a");
        home.computers.setWakingTime(100);
        // As late as it can be: the PC is gone before the packets are made
        QThreadPool* pool = QThreadPool::globalInstance();
        for (int i = 0; i < 20 && home.computers.rowCount(QModelIndex()) > 0; i++) {
            home.computers.wakeComputer(0);
            home.computers.deleteComputer(0);
        }
        ModelSpy spy(&home.computers);
        QVERIFY(pool->waitForDone(10000));
        QTest::qWait(200);
        QCOMPARE(spy.changed.count(), 0);
    }

    void lastPcIsStored()
    {
        StreamingPreferences* prefs = StreamingPreferences::get();
        prefs->save();
        QSettings settings;
        QMap<QString, QVariant> before;
        for (const QString& key : settings.allKeys()) {
            before[key] = settings.value(key);
        }
        QSignalSpy spy(prefs, SIGNAL(lastPcChanged()));
        QVERIFY(prefs->setProperty("lastPc", "u-1"));
        QCOMPARE(spy.count(), 1);
        prefs->save();
        prefs->setProperty("lastPc", "other");
        prefs->reload();
        QCOMPARE(prefs->property("lastPc").toString(), QString("u-1"));
        settings.sync();
        QCOMPARE(settings.value("lastpc").toString(), QString("u-1"));

        QMap<QString, QVariant> after;
        for (const QString& key : settings.allKeys()) {
            after[key] = settings.value(key);
        }
        before["lastpc"] = "u-1";
        QCOMPARE(after.keys(), before.keys());
        for (const QString& key : before.keys()) {
            QVERIFY2(after[key].toString() == before[key].toString(), qPrintable(key));
        }
    }

    // homefakes.h must not fall behind the app's models
    void fakesHaveTheSameFace_data()
    {
        QTest::addColumn<bool>("isAppModel");
        QTest::newRow("ComputerModel") << false;
        QTest::newRow("AppModel") << true;
    }

    void fakesHaveTheSameFace()
    {
        QFETCH(bool, isAppModel);
        const QMetaObject* real = isAppModel ? &AppModel::staticMetaObject : &ComputerModel::staticMetaObject;
        const QMetaObject* fake = isAppModel ? &FakeAppModel::staticMetaObject : &FakeComputerModel::staticMetaObject;
        const auto methods = [](const QMetaObject* type) {
            QStringList list;
            for (int i = type->methodOffset(); i < type->methodCount(); i++) {
                const QMetaMethod method = type->method(i);
                if (method.access() == QMetaMethod::Public) {
                    list += QString("%1 %2 %3 %4").arg(QString::fromLatin1(method.name())).arg(method.parameterCount())
                                .arg(method.methodType() == QMetaMethod::Signal).arg(method.returnType() != QMetaType::Void);
                }
            }
            return list;
        };
        const QStringList has = methods(fake);
        QVERIFY(methods(real).size() > 5);
        for (const QString& method : methods(real)) {
            QVERIFY2(has.contains(method), qPrintable(method));
        }
        for (int i = real->propertyOffset(); i < real->propertyCount(); i++) {
            const int same = fake->indexOfProperty(real->property(i).name());
            QVERIFY2(same >= 0, real->property(i).name());
            QCOMPARE(fake->property(same).userType(), real->property(i).userType());
            QCOMPARE(QByteArray(fake->property(same).notifySignal().name()), QByteArray(real->property(i).notifySignal().name()));
        }
        for (int i = real->enumeratorOffset(); i < real->enumeratorCount(); i++) {
            const QMetaEnum want = real->enumerator(i);
            const QMetaEnum got = fake->enumerator(fake->indexOfEnumerator(want.name()));
            QCOMPARE(got.keyCount(), want.keyCount());
            for (int k = 0; k < want.keyCount(); k++) {
                QCOMPARE(QByteArray(got.key(k)), QByteArray(want.key(k)));
                QCOMPARE(got.value(k), want.value(k));
            }
        }
        QCOMPARE(FakeComputerModel().roleNames(), ComputerModel().roleNames());
        QCOMPARE(FakeAppModel().roleNames(), AppModel().roleNames());
    }

    // The same story told to both: the same rows, and the same signals on the way
    void fakesActTheSame()
    {
        Home home;
        home.online("a");
        FakeComputerModel::s_Start = {{"a", "Attic"}, {"b", "Bath"}, {"c", "Cellar"}};
        FakeComputerModel pcs;
        pcs.initialize(nullptr);
        FakeAppModel fake;
        fake.initialize(nullptr);
        fake.setGames("a", {{4, "Zelda"}, {1, "Celeste"}, {2, "hades"}, {3, "Portal"}});
        ModelSpy realSpy(&home.games), fakeSpy(&fake);
        QSignalSpy realCount(&home.games, &AppModel::countChanged), fakeCount(&fake, &FakeAppModel::countChanged);
        QSignalSpy realRunning(&home.games, &AppModel::runningAppChanged), fakeRunning(&fake, &FakeAppModel::runningAppChanged);
        QSignalSpy realList(&home.games, SIGNAL(hasListChanged())), fakeList(&fake, SIGNAL(hasListChanged()));
        const auto run = [&](int id) { home.run("a", id); fake.setRunning("a", id); };
        const QList<std::function<void()>> steps{
            [&] { home.games.showPc("a", false); fake.showPc("a", false); },
            [&] { run(3); },
            [&] { run(4); },
            [&] { run(99); },
            [&] { run(1); },
            [&] { run(0); },
            [&] { home.games.setAppHidden(2, true); fake.setAppHidden(2, true); },
            [&] { home.games.setAppDirectLaunch(3, true); fake.setAppDirectLaunch(3, true); },
            [&] { home.games.setAppDirectLaunch(4, true); fake.setAppDirectLaunch(4, true); },
            [&] {
                home.change("a", [](NvComputer& pc) { NvApp app; app.id = 8; app.name = "Dig"; pc.appList.insert(1, app); });
                fake.insert({8, "Dig"});
            },
            [&] { home.change("a", [](NvComputer& pc) { pc.appList.removeAt(0); }); fake.remove(1); },
            [&] { home.games.showPc("", false); fake.showPc("", false); },
            // A PC that was just paired: its games come later
            [&] { home.games.showPc("c", false); fake.showPc("c", false); },
            [&] {
                home.change("c", [](NvComputer& pc) { NvApp dig; dig.id = 8; dig.name = "Dig"; dig.hidden = true; pc.appList.append(dig); });
                fake.setGames("c", {{8, "Dig", true}});
            },
            [&] { home.games.setAppHidden(8, false); fake.setAppHidden(8, false); },
            [&] { home.games.showPc("gone", false); fake.showPc("gone", false); },
            [&] { home.games.showPc("a", false); fake.showPc("a", false); },
            [&] { home.games.showPc("a", true); fake.showPc("a", true); },
            // Another PC is deleted, then the one that is shown
            [&] { home.computers.deleteComputer(1); pcs.deleteComputer(1); },
            [&] { home.computers.deleteComputer(0); pcs.deleteComputer(0); },
            [&] { home.games.showPc("a", false); fake.showPc("a", false); },
        };
        for (int step = 0; step < steps.size(); step++) {
            steps[step]();
            const QByteArray where = "step " + QByteArray::number(step);
            QCOMPARE(fake.rowCount(), home.games.rowCount(QModelIndex()));
            for (int row = 0; row < fake.rowCount(); row++) {
                for (const char* role : {"name", "appid", "running", "hidden", "directLaunch"}) {
                    const int key = fake.roleNames().key(role);
                    QVERIFY2(fake.data(fake.index(row), key) == home.games.data(home.games.index(row, 0), key), where + role);
                }
            }
            QCOMPARE(fake.directLaunchAppId(), home.games.directLaunchAppId());
            QCOMPARE(fake.runningAppName(), home.games.property("runningAppName").toString());
            QVERIFY2(fakeSpy.changed.count() == realSpy.changed.count(), where);
            QVERIFY2(fakeCount.count() == realCount.count(), where);
            QCOMPARE(fake.property("hasList"), home.games.property("hasList"));
            QVERIFY2(fakeList.count() == realList.count(), where);
            QVERIFY2(fakeRunning.count() == realRunning.count(), where);
            const QString real = realSpy.take();
            const QString faked = fakeSpy.take();
            QVERIFY2(faked == real, where + ": " + faked.toUtf8() + " instead of " + real.toUtf8());
        }
    }

    void fakePcsActTheSame()
    {
        Home home;
        FakeComputerModel::s_Start = {{"a", "Attic"}, {"b", "Bath"}, {"c", "Cellar"}};
        for (FakePc& pc : FakeComputerModel::s_Start) {
            pc.card = FakeComputerModel::Checking;
        }
        FakeComputerModel fake;
        QCOMPARE(fake.rowCount(), 0);
        fake.initialize(nullptr);
        FakeNetwork::pairing = [](const QString& pin) { return pin == "1234" ? NvPairingManager::PAIRED : NvPairingManager::PIN_WRONG; };
        ModelSpy realSpy(&home.computers), fakeSpy(&fake);
        QSignalSpy realPaired(&home.computers, &ComputerModel::pairingCompleted), fakePaired(&fake, &FakeComputerModel::pairingCompleted);
        const auto pair = [&](const char* pin, const char* error) {
            const int before = realPaired.count();
            home.computers.pairComputer(home.computers.indexOf("a"), pin);
            fake.pairComputer(fake.indexOf("a"), pin);
            fake.finishPairing("a", error);
            QTRY_COMPARE(realPaired.count(), before + 1);
        };
        const QList<std::function<void()>> steps = {
            [] {},
            // Off from the start: nobody knows whether it is paired
            [&] { home.offline("a"); fake.setCard("a", FakeComputerModel::Off); },
            [&] { home.computers.wakeComputer(0); fake.wakeComputer(0); },
            [&] { home.online("a", NvComputer::PS_NOT_PAIRED); fake.setCard("a", FakeComputerModel::NotPaired); },
            [&] { home.computers.wakeComputer(0); fake.wakeComputer(0); },
            [&] { pair("0000", "No"); },
            [&] { pair("1234", ""); },
            [&] { home.offline("a"); fake.setCard("a", FakeComputerModel::Off); },
            [&] { home.online("a", NvComputer::PS_PAIRED, 2); fake.setCard("a", FakeComputerModel::Running, "hades"); },
            [&] { home.offline("a"); fake.setCard("a", FakeComputerModel::Off); },
            [&] { home.online("a"); fake.setCard("a", FakeComputerModel::Online); },
            [&] { home.online("b", NvComputer::PS_NOT_PAIRED); fake.setCard("b", FakeComputerModel::NotPaired); },
            [&] {
                // With a numeric address: waking looks up the name of a PC
                home.change("b", [](NvComputer& pc) { pc.state = NvComputer::CS_OFFLINE; pc.activeAddress = NvAddress("192.0.2.2", 47989); });
                fake.setCard("b", FakeComputerModel::Off);
            },
            [&] { home.computers.wakeComputer(1); fake.wakeComputer(1); },
            // In its place, then to another one
            [&] { home.computers.renameComputer(1, "bathroom"); fake.renameComputer(1, "bathroom"); },
            [&] { home.computers.renameComputer(1, "Yard"); fake.renameComputer(1, "Yard"); },
            [&] { home.computers.deleteComputer(1); fake.deleteComputer(1); },
            [&] { home.computers.deleteComputer(0); fake.deleteComputer(0); },
            [&] { home.computers.deleteComputer(0); fake.deleteComputer(0); },
        };
        for (int step = 0; step < steps.size(); step++) {
            steps[step]();
            const QByteArray where = "step " + QByteArray::number(step) + " ";
            QCOMPARE(fake.rowCount(), home.computers.rowCount(QModelIndex()));
            for (int row = 0; row < fake.rowCount(); row++) {
                for (const QByteArray& role : fake.roleNames()) {
                    if (role != "details") {
                        const QVariant faked = fake.data(fake.index(row), fake.roleNames().key(role));
                        const QVariant real = home.computers.data(home.computers.index(row, 0), home.computers.roleNames().key(role));
                        QVERIFY2(faked == real, where + "row " + QByteArray::number(row) + " " + role + ": " + faked.toByteArray() + " instead of " + real.toByteArray());
                    }
                }
            }
            QVERIFY2(fakePaired.count() == realPaired.count(), where);
            const QByteArray changes = QByteArray::number(fakeSpy.changed.count()) + " instead of " + QByteArray::number(realSpy.changed.count());
            QVERIFY2(fakeSpy.changed.count() == realSpy.changed.count(), where + "changes: " + changes);
            const QString real = realSpy.take();
            const QString faked = fakeSpy.take();
            QVERIFY2(faked == real, where + faked.toUtf8() + " instead of " + real.toUtf8());
        }
    }

    // The text that tst_texts shows in the dialog
    void details()
    {
        store({{DetailsText::Uuid, "Attic", {}}});
        Home home;
        home.online(DetailsText::Uuid, NvComputer::PS_PAIRED, 1093255277);
        home.change(DetailsText::Uuid, [](NvComputer& pc) {
            pc.activeAddress = pc.localAddress = NvAddress("192.0.2.120", 47989);
            pc.remoteAddress = NvAddress("203.0.113.120", 47989);
            pc.ipv6Address = NvAddress("2001:db8:85a3:8d3:1319:8a2e:370:7348", 47989);
            pc.manualAddress = NvAddress("gaming-pc.example.net", 47989);
            pc.serverPermissions = DetailsText::Permissions;
            pc.serverCommands = DetailsText::commands();
            NvApp game;
            game.id = 1093255277;
            game.name = DetailsText::Game;
            pc.appList = {game};
        });
        QCOMPARE(home.role(DetailsText::Uuid, "details").toString(), DetailsText::details("Attic"));
        // A sentence in two lines, whatever the PC allows
        QCOMPARE(ServerPermissions::describe(ServerPermissions::MOUSE_INPUT).count('\n'), 1);
        QCOMPARE(ServerPermissions::describe(~0u).count('\n'), 0);
        // What it doesn't have isn't there
        home.change(DetailsText::Uuid, [](NvComputer& pc) {
            pc.state = NvComputer::CS_OFFLINE;
            pc.remoteAddress = pc.ipv6Address = pc.manualAddress = NvAddress();
            pc.macAddress.clear();
            pc.serverPermissions = 0;
            pc.serverCommands.clear();
        });
        const QString off = home.role(DetailsText::Uuid, "details").toString();
        for (const char* gone : {"NULL", "Running game", "internet", "IPv6", "MAC", "may do", "PC commands"}) {
            QVERIFY2(!off.contains(gone), qPrintable(off));
        }
        QVERIFY(off.contains("Status: Offline"));
    }

    // What a test of a page does wrong is a warning
    void fakesWarn()
    {
        FakeComputerModel pcs;
        pcs.reset({{"a", "Attic"}});
        QTest::ignoreMessage(QtWarningMsg, "No PC gone to remove");
        pcs.remove("gone");
        QTest::ignoreMessage(QtWarningMsg, "No PC gone to change");
        pcs.setCard("gone", FakeComputerModel::Off);
        QCOMPARE(pcs.rowCount(), 1);

        FakeAppModel games;
        QTest::ignoreMessage(QtWarningMsg, "showPc() before initialize(): a");
        games.showPc("a", false);
        QCOMPARE(games.count(), 0);
        QCOMPARE(games.shownPc(), QString());
        games.initialize(nullptr);
        QCOMPARE(games.shownPc(), QString("a"));
    }
};

int main(int argc, char* argv[])
{
    const IsolatedSettings isolated(argv[0], "tst_models");
    if (!isolated.isValid()) {
        return 1;
    }
    s_SettingsDir = isolated.path();
    // SDL's dummy driver knows no real microphone
    qputenv("SDL_AUDIODRIVER", "dummy");
    SDL_SetMainReady();
    QCoreApplication app(argc, argv);
    TestModels test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_models.moc"
