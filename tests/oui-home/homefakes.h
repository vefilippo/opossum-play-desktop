#pragma once

#include <QAbstractListModel>
#include <QDebug>
#include <QPointer>
#include <QSet>
#include <QUrl>
#include <QVariant>
#include <QVector>
#include <QWindow>

#include <algorithm>
#include <functional>

// A false ComputerModel and AppModel for the QML of the home screen: the roles, enum, functions,
// properties and signals of the app's models, and the same order and signals when something changes.
// tst_models compares them with the real ones. hometest.h gives them to a test page.
//
// A test sets what a PC or game is and reads "calls": what the page asked for, by uuid or app id.
// A call with a row or app id that isn't there is a warning, and with that a failed test.

struct FakePc
{
    QString uuid;
    QString name;
    // FakeComputerModel::CardState. online follows from it.
    int card = 5;
    // Shown while the card is Running. Empty for a game that isn't in the PC's list.
    QString runningGame;
    bool wakeable = true;
    // Not empty for a PC with Apollo, which pairs with a one-time password
    QString apolloVersion;
    QString details = "Details of the PC";
    bool waking = false;
    // Whether it was paired when it was last seen, for a card that doesn't say it: Off and Unsupported.
    // A PC that was off from the start was never seen.
    bool paired = false;
};

// For every FakeAppModel: see FakeAppModel::forget()
inline void forgetGames(const QString& uuid);

class FakeComputerModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles
    {
        NameRole = Qt::UserRole,
        OnlineRole,
        PairedRole,
        WakeableRole,
        DetailsRole,
        ApolloVersionRole,
        UuidRole,
        CardStateRole,
        RunningGameRole,
        WakingRole
    };
    Q_ENUM(Roles)

    enum CardState { Checking, Off, Unsupported, NotPaired, Running, Online };
    Q_ENUM(CardState)

    // The PCs a new model has after initialize(), for a page that makes its own: s_Last is that one
    inline static QList<FakePc> s_Start;
    inline static QPointer<FakeComputerModel> s_Last;

    static QList<FakePc> somePcs()
    {
        return {{"u-attic", "Attic", Online}, {"u-den", "Den", Running, "Hades"}, {"u-shed", "Shed", NotPaired}};
    }

    explicit FakeComputerModel(QObject* parent = nullptr) : QAbstractListModel(parent) { s_Last = this; s_All += this; }
    ~FakeComputerModel() override { s_All.removeOne(this); }

    // Whether any model has this PC
    static bool isPc(const QString& uuid)
    {
        return std::any_of(s_All.begin(), s_All.end(), [&](const FakeComputerModel* model) { return model->indexOf(uuid) >= 0; });
    }

    // "wake <uuid>", "delete <uuid>", "rename <uuid> <name>", "pair <uuid> <pin>",
    // "otp <uuid> <pin> <passphrase>", "ports <uuid>"
    QStringList calls;
    QStringList takeCalls() { QStringList taken; taken.swap(calls); return taken; }

    // What generatePinString() answers
    QString pin = "0427";

    // --- What happens to the PCs ---

    // As in the app: one that is found, or renamed to another place, resets the list
    void reset(const QList<FakePc>& pcs) 
    {
        beginResetModel();
        m_Pcs = pcs;
        for (FakePc& pc : m_Pcs) {
            remember(pc);
        }
        endResetModel();
    }

    // By rows, as only a deletion does it in the app
    void insert(int row, const FakePc& pc)
    {
        beginInsertRows(QModelIndex(), row, row);
        m_Pcs.insert(row, pc);
        remember(m_Pcs[row]);
        endInsertRows();
    }
    // A copy of the uuid: it can be the one in the list
    void remove(const QString uuid)
    {
        const int row = indexOf(uuid);
        if (row < 0) {
            qWarning().noquote() << "No PC" << uuid << "to remove";
            return;
        }
        beginRemoveRows(QModelIndex(), row, row);
        m_Pcs.removeAt(row);
        endRemoveRows();
        forgetGames(uuid);
    }

    // Changes this PC in its place, as when it answers or stops answering:
    // change("u-den", [](FakePc& pc) { pc.card = FakeComputerModel::Off; })
    void change(const QString& uuid, const std::function<void(FakePc&)>& edit)
    {
        const int row = indexOf(uuid);
        if (row < 0) {
            qWarning().noquote() << "No PC" << uuid << "to change";
            return;
        }
        const bool wasWaking = m_Pcs[row].waking;
        edit(m_Pcs[row]);
        remember(m_Pcs[row]);
        const bool answered = isOnline(m_Pcs[row]) && wasWaking;
        if (isOnline(m_Pcs[row])) {
            m_Pcs[row].waking = false;
        }
        emit dataChanged(index(row), index(row));
        if (answered) {
            emit dataChanged(index(row), index(row), {WakingRole});
        }
    }
    void setCard(const QString& uuid, CardState card, const QString& runningGame = QString())
    {
        change(uuid, [&](FakePc& pc) { pc.card = card; pc.runningGame = runningGame; });
    }

    // The 60 seconds of wakeComputer() are over
    void wakingEnds(const QString& uuid) { change(uuid, [](FakePc& pc) { pc.waking = false; }); }

    // The answer to a pairing, after the PC's card has changed. Without an error it worked. "attempt" is
    // what pairComputer() returned; 0 is the newest one of this PC.
    // The app says nothing about a PC that was deleted meanwhile, so a test for that has nothing to call.
    void finishPairing(const QString& uuid, const QString& error = QString(), int attempt = 0)
    {
        if (error.isEmpty() && indexOf(uuid) >= 0) {
            setCard(uuid, Online);
        }
        emit pairingCompleted(uuid, error.isEmpty() ? QVariant() : QVariant(error),
                              attempt != 0 ? attempt : m_NewestAttempt.value(uuid));
    }

    const QList<FakePc>& pcs() const { return m_Pcs; }
    FakePc pc(const QString& uuid) const { return m_Pcs.value(indexOf(uuid)); }

    // --- As the app's ComputerModel ---

    int rowCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : m_Pcs.size(); }

    QHash<int, QByteArray> roleNames() const override
    {
        return {{NameRole, "name"}, {OnlineRole, "online"}, {PairedRole, "paired"},
                {WakeableRole, "wakeable"}, {DetailsRole, "details"}, {ApolloVersionRole, "apolloVersion"}, {UuidRole, "uuid"},
                {CardStateRole, "cardState"}, {RunningGameRole, "runningGame"}, {WakingRole, "waking"}};
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_Pcs.size()) {
            return QVariant();
        }
        const FakePc& pc = m_Pcs[index.row()];
        switch (role) {
        case NameRole: return pc.name;
        case OnlineRole: return isOnline(pc);
        case PairedRole: return pc.paired;
        case WakeableRole: return pc.wakeable;
        case DetailsRole: return pc.details;
        case ApolloVersionRole: return pc.apolloVersion;
        case UuidRole: return pc.uuid;
        case CardStateRole: return pc.card;
        case RunningGameRole: return pc.card == Running ? pc.runningGame : QString();
        case WakingRole: return pc.waking;
        default: return QVariant();
        }
    }

    // Without it the list stays empty
    Q_INVOKABLE void initialize(QObject*) { reset(s_Start); }

    Q_INVOKABLE int indexOf(QString uuid) const
    {
        for (int row = 0; row < m_Pcs.size(); row++) {
            if (m_Pcs[row].uuid == uuid) {
                return row;
            }
        }
        return -1;
    }

    Q_INVOKABLE void deleteComputer(int row)
    {
        if (record("delete %1", row)) {
            remove(m_Pcs[row].uuid);
        }
    }

    Q_INVOKABLE QString generatePinString() { return pin; }
    Q_INVOKABLE int pairComputer(int row, QString pin) { return newAttempt("pair %1 " + pin, row); }
    Q_INVOKABLE int pairComputerWithOTP(int row, QString pin, QString passphrase)
    {
        return newAttempt(QString("otp %1 " + pin + " " + passphrase).trimmed(), row);
    }
    // Answer with "emit model.connectionTestCompleted(...)"
    Q_INVOKABLE void testConnectionForComputer(int row) { record("ports %1", row); }

    Q_INVOKABLE void wakeComputer(int row)
    {
        if (record("wake %1", row) && m_Pcs[row].wakeable && !isOnline(m_Pcs[row])) {
            change(m_Pcs[row].uuid, [](FakePc& pc) { pc.waking = true; });
        }
    }

    Q_INVOKABLE void renameComputer(int row, QString name)
    {
        if (!record("rename %1 " + name, row)) {
            return;
        }
        QList<FakePc> pcs = m_Pcs;
        const QString uuid = pcs[row].uuid;
        pcs[row].name = name;
        std::stable_sort(pcs.begin(), pcs.end(), [](const FakePc& a, const FakePc& b) { return a.name.toLower() < b.name.toLower(); });
        if (pcs[row].uuid == uuid) {
            change(uuid, [&](FakePc& pc) { pc.name = name; });
        } else {
            reset(pcs);
        }
    }

signals:
    // error: undefined when it worked. attempt: what pairComputer() returned.
    void pairingCompleted(QString uuid, QVariant error, int attempt);
    // -1: no answer, 0: nothing is blocked, else blockedPorts has a line for each
    void connectionTestCompleted(int result, QString blockedPorts);

private:
    static bool isOnline(const FakePc& pc) { return pc.card != Checking && pc.card != Off; }

    // What stays known when the PC goes off
    static void remember(FakePc& pc)
    {
        if (pc.card == Online || pc.card == Running) {
            pc.paired = true;
        } else if (pc.card == NotPaired) {
            pc.paired = false;
        }
    }

    inline static QList<const FakeComputerModel*> s_All;

    int newAttempt(const QString& call, int row)
    {
        m_Attempts++;
        if (record(call, row)) {
            m_NewestAttempt[m_Pcs[row].uuid] = m_Attempts;
        }
        return m_Attempts;
    }

    bool record(const QString& call, int row)
    {
        if (row < 0 || row >= m_Pcs.size()) {
            qWarning().noquote() << "No PC in row" << row << "for" << call;
            return false;
        }
        QString named = call;
        calls += named.replace("%1", m_Pcs[row].uuid);
        return true;
    }

    QList<FakePc> m_Pcs;
    int m_Attempts = 0;
    QHash<QString, int> m_NewestAttempt;
};

struct FakeGame
{
    int id = 0;
    QString name;
    bool hidden = false;
    bool directLaunch = false;
    // A local file, see HomeTest::coverFile(). The app's placeholder while there is none.
    QUrl cover = QUrl("qrc:/res/no_app_image.png");
    bool appCollectorGame = false;
};

// A stream that never starts: the test says what happens to it by emitting its signals
class FakeSession : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hasStreamMenu MEMBER hasStreamMenu CONSTANT)

public:
    explicit FakeSession(int appId = 0) : appId(appId) {}

    const int appId;
    int started = 0;
    bool hasStreamMenu = true;

    Q_INVOKABLE void exec(QWindow*) { started++; }

signals:
    void stageStarting(QString stage);
    void stageFailed(QString stage, int errorCode, QString failingPorts);
    void connectionStarted();
    void displayLaunchError(QString text);
    void displayLaunchWarning(QString text);
    void quitStarting();
    void sessionFinished(int portTestResult);
    void readyForDeletion();
};

class FakeAppModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int runningAppId READ runningAppId NOTIFY runningAppChanged)
    Q_PROPERTY(QString runningAppName READ runningAppName NOTIFY runningAppChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool hasList READ hasList NOTIFY hasListChanged)

public:
    enum Roles
    {
        NameRole = Qt::UserRole,
        RunningRole,
        BoxArtRole,
        HiddenRole,
        AppIdRole,
        DirectLaunchRole,
        AppCollectorGameRole
    };

    // The games of each PC and the one that runs there, for new models: s_Last is the newest
    inline static QHash<QString, QList<FakeGame>> s_Start;
    inline static QHash<QString, int> s_StartRunning;
    inline static QPointer<FakeAppModel> s_Last;

    // For FakeComputerModel::somePcs(): Hades (2) runs on the Den, and Attic hides one
    static QHash<QString, QList<FakeGame>> someGames()
    {
        return {{"u-attic", {{1, "Celeste"}, {2, "Hades"}, {3, "Portal 2"}, {4, "Zelda", true}}},
                {"u-den", {{1, "Desktop"}, {2, "Hades"}, {5, "Stardew Valley"}}}};
    }

    explicit FakeAppModel(QObject* parent = nullptr)
        : QAbstractListModel(parent), m_Games(s_Start), m_Running(s_StartRunning) { s_Last = this; s_All += this; }
    ~FakeAppModel() override { s_All.removeOne(this); }

    // "show <uuid>" or "show <uuid> hidden" (only when it changes something), "session <id>",
    // "hide <id>", "unhide <id>", "direct <id>", "notdirect <id>", "quit"
    QStringList calls;
    QStringList takeCalls() { QStringList taken; taken.swap(calls); return taken; }

    // The last one that createSessionForApp() made. QML owns it.
    QPointer<FakeSession> session;

    // The games whose cover was read
    mutable QSet<int> coversRead;

    // --- What happens to the games ---

    // The games of a PC, in any order. The PC that is shown changes as in the app: rows go, come and move.
    void setGames(const QString& uuid, const QList<FakeGame>& games) { m_Games[uuid] = games; refresh(uuid); }

    // A game starts (or with 0 ends): it moves. An id that isn't in the list is an unknown game.
    void setRunning(const QString& uuid, int appId) { m_Running[uuid] = appId; refresh(uuid); }

    // The PC was deleted, which FakeComputerModel::remove() tells. If it is shown, its games go.
    void forget(const QString& uuid)
    {
        m_Games.remove(uuid);
        m_Running.remove(uuid);
        if (!uuid.isEmpty() && uuid == m_Uuid) {
            show(QString(), m_WithHidden);
        }
    }

    // Of the PC that is shown
    void setRunning(int appId) { setRunning(m_Uuid, appId); }
    void insert(const FakeGame& game) { m_Games[m_Uuid].append(game); refresh(m_Uuid); }
    void remove(int appId)
    {
        QList<FakeGame>& games = m_Games[m_Uuid];
        games.erase(std::remove_if(games.begin(), games.end(), [&](const FakeGame& game) { return game.id == appId; }), games.end());
        refresh(m_Uuid);
    }
    void change(int appId, const std::function<void(FakeGame&)>& edit)
    {
        for (FakeGame& game : m_Games[m_Uuid]) {
            if (game.id == appId) {
                edit(game);
            }
        }
        refresh(m_Uuid);
    }

    // The picture has come from the PC: only "boxart" changes
    void coverArrives(int appId, const QUrl& file)
    {
        for (FakeGame& game : m_Games[m_Uuid]) {
            if (game.id == appId) {
                game.cover = file;
            }
        }
        const int row = rowOf(appId);
        if (row >= 0) {
            m_Shown[row].cover = file;
            emit dataChanged(index(row), index(row), {BoxArtRole});
        }
    }

    QString shownPc() const { return m_Uuid; }
    bool withHidden() const { return m_WithHidden; }
    // In the order of the rows
    QList<int> appIds() const
    {
        QList<int> ids;
        for (const FakeGame& game : m_Shown) {
            ids += game.id;
        }
        return ids;
    }

    // --- As the app's AppModel ---

    int rowCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : m_Shown.size(); }

    QHash<int, QByteArray> roleNames() const override
    {
        return {{NameRole, "name"}, {RunningRole, "running"}, {BoxArtRole, "boxart"}, {HiddenRole, "hidden"},
                {AppIdRole, "appid"}, {DirectLaunchRole, "directLaunch"}, {AppCollectorGameRole, "appCollectorGame"}};
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_Shown.size()) {
            return QVariant();
        }
        const FakeGame& game = m_Shown[index.row()];
        switch (role) {
        case NameRole: return game.name;
        case RunningRole: return game.id == m_RunningId;
        case BoxArtRole: coversRead += game.id; return game.cover;
        case HiddenRole: return game.hidden;
        case AppIdRole: return game.id;
        case DirectLaunchRole: return game.directLaunch;
        case AppCollectorGameRole: return game.appCollectorGame;
        default: return QVariant();
        }
    }

    int count() const { return m_Shown.size(); }
    // False for a PC whose list comes later: one without games, until setGames()
    bool hasList() const { return !m_Games.value(m_Uuid).isEmpty(); }
    int runningAppId() const { return m_RunningId; }
    QString runningAppName() const { return m_RunningName; }

    Q_INVOKABLE void initialize(QObject*)
    {
        m_Initialized = true;
        if (!m_Wanted.isEmpty()) {
            showPc(m_Wanted, m_WithHidden);
        }
    }

    // Knows the PCs of every FakeComputerModel, and those that have games here
    Q_INVOKABLE void showPc(QString uuid, bool withHidden)
    {
        if (!m_Initialized) {
            // The app remembers it, but the page can't have meant it
            qWarning().noquote() << "showPc() before initialize():" << uuid;
            m_Wanted = uuid;
            m_WithHidden = withHidden;
            return;
        }
        const QString known = m_Games.contains(uuid) || FakeComputerModel::isPc(uuid) ? uuid : QString();
        if (known == m_Uuid && (known.isEmpty() || withHidden == m_WithHidden)) {
            return;
        }
        calls += QString("show %1%2").arg(uuid, withHidden ? " hidden" : "").trimmed();
        show(known, withHidden);
    }

    Q_INVOKABLE FakeSession* createSessionForApp(int appId)
    {
        if (!known(appId, "session")) {
            return nullptr;
        }
        calls += QString("session %1").arg(appId);
        session = new FakeSession(appId);
        return session;
    }

    Q_INVOKABLE int directLaunchAppId() const
    {
        for (const FakeGame& game : m_Shown) {
            if (game.directLaunch) {
                return game.id;
            }
        }
        return 0;
    }

    Q_INVOKABLE void quitRunningApp() { calls += "quit"; }

    Q_INVOKABLE void setAppHidden(int appId, bool hidden)
    {
        if (known(appId, "hide")) {
            calls += QString(hidden ? "hide %1" : "unhide %1").arg(appId);
            change(appId, [&](FakeGame& game) { game.hidden = hidden; });
        }
    }

    // One game at most has it
    Q_INVOKABLE void setAppDirectLaunch(int appId, bool directLaunch)
    {
        if (!known(appId, "direct")) {
            return;
        }
        calls += QString(directLaunch ? "direct %1" : "notdirect %1").arg(appId);
        for (FakeGame& game : m_Games[m_Uuid]) {
            if (game.id == appId) {
                game.directLaunch = directLaunch;
            } else if (directLaunch) {
                game.directLaunch = false;
            }
        }
        refresh(m_Uuid);
    }

signals:
    void runningAppChanged();
    void countChanged();
    void hasListChanged();

private:
    static bool same(const FakeGame& a, const FakeGame& b)
    {
        return a.name == b.name && a.hidden == b.hidden && a.directLaunch == b.directLaunch && a.cover == b.cover
               && a.appCollectorGame == b.appCollectorGame;
    }

    void show(const QString& uuid, bool withHidden)
    {
        beginResetModel();
        m_Uuid = uuid;
        m_WithHidden = withHidden;
        m_Shown.clear();
        m_RunningId = m_Running.value(uuid);
        m_Shown = wanted();
        endResetModel();
        tellProperties();
    }

    bool known(int appId, const char* call) const
    {
        const QList<FakeGame> games = m_Games.value(m_Uuid);
        const bool found = std::any_of(games.begin(), games.end(), [&](const FakeGame& game) { return game.id == appId; });
        if (!found) {
            qWarning() << "No game" << appId << "for" << call;
        }
        return found;
    }

    int rowOf(int appId, int from = 0) const
    {
        for (int row = from; row < m_Shown.size(); row++) {
            if (m_Shown[row].id == appId) {
                return row;
            }
        }
        return -1;
    }

    // The running game first, the rest by name. A game that was just hidden stays until the PC changes.
    QList<FakeGame> wanted() const
    {
        QList<FakeGame> games;
        QSet<int> seen;
        for (const FakeGame& game : m_Games.value(m_Uuid)) {
            if (seen.contains(game.id)) {
                continue;
            }
            seen.insert(game.id);
            if (m_WithHidden || !game.hidden || rowOf(game.id) >= 0) {
                games += game;
            }
        }
        std::stable_sort(games.begin(), games.end(), [this](const FakeGame& a, const FakeGame& b) {
            const bool aRuns = a.id == m_RunningId;
            const bool bRuns = b.id == m_RunningId;
            return aRuns != bRuns ? aRuns : a.name.toLower() < b.name.toLower();
        });
        return games;
    }

    void move(int from, int to)
    {
        beginMoveRows(QModelIndex(), from, from, QModelIndex(), to > from ? to + 1 : to);
        m_Shown.move(from, to);
        endMoveRows();
    }

    void refresh(const QString& uuid)
    {
        if (uuid != m_Uuid || uuid.isEmpty()) {
            return;
        }
        const int before = m_RunningId;
        m_RunningId = m_Running.value(uuid);
        const QList<FakeGame> games = wanted();
        const auto place = [&](int appId) {
            for (int i = 0; i < games.size(); i++) {
                if (games[i].id == appId) {
                    return i;
                }
            }
            return -1;
        };

        for (int row = m_Shown.size() - 1; row >= 0; row--) {
            if (place(m_Shown[row].id) < 0) {
                beginRemoveRows(QModelIndex(), row, row);
                m_Shown.removeAt(row);
                endRemoveRows();
            }
        }
        for (int row = 0; row < games.size(); row++) {
            const int now = rowOf(games[row].id, row);
            if (now < 0) {
                beginInsertRows(QModelIndex(), row, row);
                m_Shown.insert(row, games[row]);
                endInsertRows();
            } else if (now == row + 1) {
                // The one here goes down, instead of the others up
                move(row, qMin(place(m_Shown[row].id), int(m_Shown.size()) - 1));
            } else if (now > row) {
                move(now, row);
            }
            if (!same(m_Shown[row], games[row])) {
                m_Shown[row] = games[row];
                emit dataChanged(index(row), index(row));
            }
        }
        if (before != m_RunningId) {
            for (int appId : {before, m_RunningId}) {
                const int row = rowOf(appId);
                if (row >= 0) {
                    emit dataChanged(index(row), index(row), {RunningRole});
                }
            }
        }
        tellProperties();
    }

    void tellProperties()
    {
        QString name;
        for (const FakeGame& game : m_Games.value(m_Uuid)) {
            if (game.id == m_RunningId) {
                name = game.name;
            }
        }
        if (m_ToldCount != m_Shown.size()) {
            m_ToldCount = m_Shown.size();
            emit countChanged();
        }
        if (m_ToldHasList != hasList()) {
            m_ToldHasList = hasList();
            emit hasListChanged();
        }
        if (m_ToldRunningId != m_RunningId || m_RunningName != name) {
            m_ToldRunningId = m_RunningId;
            m_RunningName = name;
            emit runningAppChanged();
        }
    }

    QHash<QString, QList<FakeGame>> m_Games;
    QHash<QString, int> m_Running;
    QString m_Uuid;
    bool m_Initialized = false;
    QString m_Wanted;
    bool m_WithHidden = false;
    QList<FakeGame> m_Shown;
    int m_RunningId = 0;
    QString m_RunningName;
    int m_ToldCount = 0;
    bool m_ToldHasList = false;
    int m_ToldRunningId = 0;

    inline static QList<FakeAppModel*> s_All;
    friend void forgetGames(const QString& uuid);
};

inline void forgetGames(const QString& uuid)
{
    for (FakeAppModel* games : FakeAppModel::s_All) {
        games->forget(uuid);
    }
}

// For gui/SpeedTestDialog.qml: never measures anything, the test emits the signals. It runs from start() to
// cancel(), finish() or fail().
class FakeSpeedTest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running MEMBER m_Running NOTIFY runningChanged)

public:
    // The one of the last dialog
    inline static QPointer<FakeSpeedTest> s_Last;
    // The uuid of the PC of each start()
    inline static QStringList s_Started;
    // How often a running one was cancelled
    inline static int s_Cancelled = 0;
    // What start() answers instead of running, if anything: the app says so when it has no address
    inline static QString s_StartError;

    FakeSpeedTest() { s_Last = this; }

    Q_INVOKABLE void start(QObject* model, int row)
    {
        const FakeComputerModel* computers = qobject_cast<FakeComputerModel*>(model);
        s_Started += computers ? computers->pcs().value(row).uuid : QString();
        if (!s_StartError.isEmpty()) {
            emit failed(s_StartError);
            return;
        }
        setRunning(true);
    }
    Q_INVOKABLE void cancel()
    {
        s_Cancelled += m_Running;
        setRunning(false);
    }

    // As in the app, it has stopped when it tells
    void finish(int rttMs, int recommendedKbps)
    {
        setRunning(false);
        emit finished(rttMs, recommendedKbps);
    }
    void fail(const QString& message)
    {
        setRunning(false);
        emit failed(message);
    }

signals:
    void runningChanged();
    void stepStarted(int bitrateKbps);
    void stepFinished(int bitrateKbps, double receivedKbps, double lossPercent, double jitterMs);
    void finished(int rttMs, int recommendedKbps);
    void failed(QString message);

private:
    void setRunning(bool running)
    {
        if (m_Running != running) {
            m_Running = running;
            emit runningChanged();
        }
    }

    bool m_Running = false;
};
