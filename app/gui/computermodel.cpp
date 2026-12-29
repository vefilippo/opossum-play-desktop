#include "computermodel.h"
#include "backend/serverpermissions.h"
#include "settings/artemissettings.h"

#include <QThreadPool>

ComputerModel::ComputerModel(QObject* object)
    : QAbstractListModel(object) {}

void ComputerModel::initialize(ComputerManager* computerManager)
{
    // A view or a SelectedPc can be there already
    beginResetModel();
    m_ComputerManager = computerManager;
    connect(m_ComputerManager, &ComputerManager::computerStateChanged,
            this, &ComputerModel::handleComputerStateChanged);
    connect(m_ComputerManager, &ComputerManager::computerRemoved,
            this, &ComputerModel::handleComputerRemoved);
    connect(m_ComputerManager, &ComputerManager::pairingCompleted,
            this, &ComputerModel::handlePairingCompleted);

    m_Computers = m_ComputerManager->getComputers();
    endResetModel();
}

// Parts with an empty line between them. The first line of a part is its heading: ConsoleDialogs.qml shows it so.
QString ComputerModel::details(const NvComputer* computer)
{
    const bool online = computer->state == NvComputer::CS_ONLINE;
    QStringList lines;

    lines << tr("This PC");
    lines << tr("Name: %1").arg(computer->name);
    lines << tr("Status: %1").arg(online ? tr("Online") : computer->state == NvComputer::CS_OFFLINE ? tr("Offline") : tr("Unknown"));
    lines << tr("Paired: %1").arg(computer->pairState == NvComputer::PS_PAIRED ? tr("Yes") :
                                  computer->pairState == NvComputer::PS_NOT_PAIRED ? tr("No") : tr("Unknown"));
    if (online) {
        QString game = computer->currentGameId == 0 ? tr("None") : tr("Yes");
        for (const NvApp& app : computer->appList) {
            if (computer->currentGameId != 0 && app.id == computer->currentGameId) {
                game = app.name;
            }
        }
        lines << tr("Running game: %1").arg(game);
    }

    // Only those it has
    QStringList addresses;
    const auto address = [&addresses](const QString& text, const NvAddress& value) {
        if (!value.isNull()) {
            addresses << text.arg(value.toString());
        }
    };
    address(tr("In use: %1"), computer->activeAddress);
    address(tr("On this network: %1"), computer->localAddress);
    address(tr("From the internet: %1"), computer->remoteAddress);
    address(tr("IPv6: %1"), computer->ipv6Address);
    address(tr("Added by you: %1"), computer->manualAddress);
    if (online) {
        addresses << tr("HTTPS port: %1").arg(computer->activeHttpsPort);
    }
    if (!addresses.isEmpty()) {
        lines << "" << tr("Addresses") << addresses;
    }

    // Apollo tells these
    if (computer->serverPermissions != 0) {
        lines << "" << tr("What this device may do") << ServerPermissions::describe(computer->serverPermissions);
    }
    if (!computer->serverCommands.isEmpty()) {
        lines << "" << tr("PC commands") << computer->serverCommands.join(", ");
    }

    lines << "" << tr("For troubleshooting");
    lines << tr("ID: %1").arg(computer->uuid);
    if (!computer->macAddress.isEmpty()) {
        lines << tr("MAC address: %1").arg(QString(computer->macAddress.toHex(':')));
    }
    return lines.join('\n');
}

QVariant ComputerModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }

    Q_ASSERT(index.row() < m_Computers.count());

    NvComputer* computer = m_Computers[index.row()];
    QReadLocker lock(&computer->lock);

    switch (role) {
    case NameRole:
        return computer->name;
    case OnlineRole:
        return computer->state == NvComputer::CS_ONLINE;
    case PairedRole:
        return computer->pairState == NvComputer::PS_PAIRED;
    case WakeableRole:
        return !computer->macAddress.isEmpty();
    case ApolloVersionRole:
        return computer->apolloVersion;
    case UuidRole:
        return computer->uuid;
    case CardStateRole:
    case RunningGameRole: {
        const CardState card = cardState(computer->state, computer->isSupportedServerVersion,
                                         computer->pairState, computer->currentGameId);
        if (role == CardStateRole) {
            return static_cast<int>(card);
        }
        if (card == Running) {
            for (const NvApp& app : computer->appList) {
                if (app.id == computer->currentGameId) {
                    return app.name;
                }
            }
        }
        return QString();
    }
    case WakingRole:
        return computer->state != NvComputer::CS_ONLINE && m_Waking.contains(computer->uuid);
    case DetailsRole:
        return details(computer);
    default:
        return QVariant();
    }
}

int ComputerModel::rowCount(const QModelIndex& parent) const
{
    // We should not return a count for valid index values,
    // only the parent (which will not have a "valid" index).
    if (parent.isValid()) {
        return 0;
    }

    return m_Computers.count();
}

QHash<int, QByteArray> ComputerModel::roleNames() const
{
    QHash<int, QByteArray> names;

    names[NameRole] = "name";
    names[OnlineRole] = "online";
    names[PairedRole] = "paired";
    names[WakeableRole] = "wakeable";
    names[DetailsRole] = "details";
    names[ApolloVersionRole] = "apolloVersion";
    names[UuidRole] = "uuid";
    names[CardStateRole] = "cardState";
    names[RunningGameRole] = "runningGame";
    names[WakingRole] = "waking";

    return names;
}

ComputerModel::CardState ComputerModel::cardState(NvComputer::ComputerState state, bool supported,
                                                  NvComputer::PairState pairState, int gameId)
{
    if (state == NvComputer::CS_UNKNOWN) {
        return Checking;
    }
    if (state == NvComputer::CS_OFFLINE) {
        return Off;
    }
    if (!supported) {
        return Unsupported;
    }
    if (pairState != NvComputer::PS_PAIRED) {
        return NotPaired;
    }
    return gameId != 0 ? Running : Online;
}

int ComputerModel::indexOf(QString uuid) const
{
    for (int i = 0; i < m_Computers.count(); i++) {
        // Never changes, so it needs no lock
        if (m_Computers[i]->uuid == uuid) {
            return i;
        }
    }

    return -1;
}

void ComputerModel::deleteComputer(int computerIndex)
{
    Q_ASSERT(computerIndex < m_Computers.count());

    // Calls handleComputerRemoved()
    m_ComputerManager->deleteHost(m_Computers[computerIndex]);
}

void ComputerModel::handleComputerRemoved(NvComputer* computer)
{
    int index = m_Computers.indexOf(computer);
    if (index < 0) {
        return;
    }

    delete m_Waking.take(computer->uuid);

    beginRemoveRows(QModelIndex(), index, index);
    m_Computers.removeAt(index);
    endRemoveRows();
}

class DeferredWakeHostTask : public QRunnable
{
public:
    // Keeps a copy: the PC can be deleted before this runs
    DeferredWakeHostTask(const NvComputer& computer)
        : m_Computer(computer) {}

    void run()
    {
        m_Computer.wake();
    }

private:
    const NvComputer m_Computer;
};

void ComputerModel::wakeComputer(int computerIndex)
{
    Q_ASSERT(computerIndex < m_Computers.count());

    NvComputer* computer = m_Computers[computerIndex];
    DeferredWakeHostTask* wakeTask;
    {
        QReadLocker lock(&computer->lock);

        if (computer->state == NvComputer::CS_ONLINE || computer->macAddress.isEmpty()) {
            return;
        }

        wakeTask = new DeferredWakeHostTask(*computer);
    }
    QThreadPool::globalInstance()->start(wakeTask);

    const QString uuid = computer->uuid;
    QTimer*& timer = m_Waking[uuid];
    if (timer == nullptr) {
        timer = new QTimer(this);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, [this, uuid] { stopWaking(uuid); });
    }
    timer->start(m_WakingTime);
    emit dataChanged(createIndex(computerIndex, 0), createIndex(computerIndex, 0), { WakingRole });
}

void ComputerModel::stopWaking(const QString& uuid)
{
    QTimer* timer = m_Waking.take(uuid);
    if (timer == nullptr) {
        return;
    }

    // This can be the timer's own signal
    timer->deleteLater();

    int index = indexOf(uuid);
    if (index >= 0) {
        emit dataChanged(createIndex(index, 0), createIndex(index, 0), { WakingRole });
    }
}

void ComputerModel::renameComputer(int computerIndex, QString name)
{
    Q_ASSERT(computerIndex < m_Computers.count());

    m_ComputerManager->renameHost(m_Computers[computerIndex], name);
}

QString ComputerModel::generatePinString()
{
    return m_ComputerManager->generatePinString();
}

class DeferredTestConnectionTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    void run()
    {
        unsigned int portTestResult = LiTestClientConnectivity("qt.conntest.moonlight-stream.org", 443, ML_PORT_FLAG_ALL);
        if (portTestResult == ML_TEST_RESULT_INCONCLUSIVE) {
            emit connectionTestCompleted(-1, QString());
        }
        else {
            char blockedPorts[512];
            LiStringifyPortFlags(portTestResult, "\n", blockedPorts, sizeof(blockedPorts));
            emit connectionTestCompleted(portTestResult, QString(blockedPorts));
        }
    }

signals:
    void connectionTestCompleted(int result, QString blockedPorts);
};

NvComputer* ComputerModel::computerAt(int computerIndex) const
{
    return computerIndex >= 0 && computerIndex < m_Computers.count() ? m_Computers[computerIndex] : nullptr;
}

void ComputerModel::testConnectionForComputer(int)
{
    DeferredTestConnectionTask* testConnectionTask = new DeferredTestConnectionTask();
    QObject::connect(testConnectionTask, &DeferredTestConnectionTask::connectionTestCompleted,
                     this, &ComputerModel::connectionTestCompleted);
    QThreadPool::globalInstance()->start(testConnectionTask);
}

int ComputerModel::pairComputer(int computerIndex, QString pin)
{
    Q_ASSERT(computerIndex < m_Computers.count());

    return m_ComputerManager->pairHost(m_Computers[computerIndex], pin);
}

int ComputerModel::pairComputerWithOTP(int computerIndex, QString pin, QString passphrase)
{
    Q_ASSERT(computerIndex < m_Computers.count());

    return m_ComputerManager->pairHostWithOTP(m_Computers[computerIndex], pin, passphrase);
}

void ComputerModel::handlePairingCompleted(NvComputer* computer, QString error, int attempt)
{
    // The answer comes from another thread. A PC that was deleted meanwhile must not be touched.
    if (!m_Computers.contains(computer)) {
        return;
    }

    emit pairingCompleted(computer->uuid, error.isEmpty() ? QVariant() : error, attempt);
}

void ComputerModel::handleComputerStateChanged(NvComputer* computer)
{
    QVector<NvComputer*> newComputerList = m_ComputerManager->getComputers();

    // Reset the model if the structural layout of the list has changed
    if (m_Computers != newComputerList) {
        beginResetModel();
        m_Computers = newComputerList;
        endResetModel();
    }
    else {
        // Let the view know that this specific computer changed
        int index = m_Computers.indexOf(computer);
        if (index >= 0) {
            emit dataChanged(createIndex(index, 0), createIndex(index, 0));
        }
    }

    if (m_Computers.contains(computer)) {
        QReadLocker lock(&computer->lock);
        const bool online = computer->state == NvComputer::CS_ONLINE;
        lock.unlock();

        if (online) {
            stopWaking(computer->uuid);
        }
    }
}

#include "computermodel.moc"
