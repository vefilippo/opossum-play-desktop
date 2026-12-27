#include "appmodel.h"

AppModel::AppModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(&m_BoxArtManager, &BoxArtManager::boxArtLoadComplete,
            this, &AppModel::handleBoxArtLoaded);
}

void AppModel::initialize(ComputerManager* computerManager)
{
    m_ComputerManager = computerManager;
    connect(m_ComputerManager, &ComputerManager::computerStateChanged,
            this, &AppModel::handleComputerStateChanged);
    connect(m_ComputerManager, &ComputerManager::computerRemoved,
            this, &AppModel::handleComputerRemoved);

    if (!m_WantedPc.isEmpty()) {
        showPc(m_WantedPc, m_ShowHiddenGames);
    }
}

void AppModel::showPc(QString uuid, bool withHidden)
{
    if (m_ComputerManager == nullptr) {
        m_WantedPc = uuid;
        m_ShowHiddenGames = withHidden;
        return;
    }

    NvComputer* found = nullptr;
    const QVector<NvComputer*> computers = m_ComputerManager->getComputers();
    for (NvComputer* computer : computers) {
        if (computer->uuid == uuid) {
            found = computer;
            break;
        }
    }

    if (found != m_Computer || (found != nullptr && withHidden != m_ShowHiddenGames)) {
        showComputer(found, withHidden);
    }
}

void AppModel::showComputer(NvComputer* computer, bool withHidden)
{
    if (computer != m_Computer) {
        m_BoxArtManager.dropRequests();
    }

    beginResetModel();
    m_Computer = computer;
    m_ShowHiddenGames = withHidden;
    m_VisibleApps.clear();
    readComputer();
    m_VisibleApps = getVisibleApps();
    endResetModel();

    emitChangedProperties();
}

void AppModel::readComputer()
{
    if (m_Computer == nullptr) {
        m_AllApps.clear();
        m_CurrentGameId = 0;
        m_CanLoadBoxArt = false;
        return;
    }

    QReadLocker lock(&m_Computer->lock);
    m_AllApps = m_Computer->appList;
    m_CurrentGameId = m_Computer->currentGameId;
    m_CanLoadBoxArt = m_Computer->state == NvComputer::CS_ONLINE && m_Computer->pairState == NvComputer::PS_PAIRED;
}

void AppModel::emitChangedProperties()
{
    QString name = "";
    for (const NvApp& app : m_AllApps) {
        if (app.id == m_CurrentGameId) {
            name = app.name;
            break;
        }
    }

    if (m_LastGameId != m_CurrentGameId || m_CurrentGameName != name) {
        m_LastGameId = m_CurrentGameId;
        m_CurrentGameName = name;
        emit runningAppChanged();
    }

    if (m_LastCount != m_VisibleApps.count()) {
        m_LastCount = m_VisibleApps.count();
        emit countChanged();
    }

    if (m_LastHasList != hasList()) {
        m_LastHasList = hasList();
        emit hasListChanged();
    }
}

Session* AppModel::createSessionForApp(int appId)
{
    for (NvApp& app : m_AllApps) {
        if (app.id == appId) {
            return new Session(m_Computer, app);
        }
    }

    return nullptr;
}

int AppModel::directLaunchAppId() const
{
    for (const NvApp& app : m_VisibleApps) {
        if (app.directLaunch) {
            return app.id;
        }
    }

    return 0;
}

int AppModel::rowCount(const QModelIndex &parent) const
{
    // For list models only the root node (an invalid parent) should return the list's size. For all
    // other (valid) parents, rowCount() should return 0 so that it does not become a tree model.
    if (parent.isValid())
        return 0;

    return m_VisibleApps.count();
}

QVariant AppModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    Q_ASSERT(index.row() < m_VisibleApps.count());
    const NvApp& app = m_VisibleApps.at(index.row());

    switch (role)
    {
    case NameRole:
        return app.name;
    case RunningRole:
        return m_CurrentGameId == app.id;
    case BoxArtRole:
        // FIXME: const-correctness
        return const_cast<BoxArtManager&>(m_BoxArtManager).loadBoxArt(m_Computer, app);
    case HiddenRole:
        return app.hidden;
    case AppIdRole:
        return app.id;
    case DirectLaunchRole:
        return app.directLaunch;
    case AppCollectorGameRole:
        return app.isAppCollectorGame;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> AppModel::roleNames() const
{
    QHash<int, QByteArray> names;

    names[NameRole] = "name";
    names[RunningRole] = "running";
    names[BoxArtRole] = "boxart";
    names[HiddenRole] = "hidden";
    names[AppIdRole] = "appid";
    names[DirectLaunchRole] = "directLaunch";
    names[AppCollectorGameRole] = "appCollectorGame";

    return names;
}

void AppModel::quitRunningApp()
{
    if (m_Computer != nullptr) {
        m_ComputerManager->quitRunningApp(m_Computer);
    }
}

int AppModel::findVisibleApp(int appId, int from) const
{
    for (int i = from; i < m_VisibleApps.count(); i++) {
        if (m_VisibleApps[i].id == appId) {
            return i;
        }
    }

    return -1;
}

QVector<NvApp> AppModel::getVisibleApps() const
{
    QVector<NvApp> visibleApps;
    QSet<int> seen;

    for (const NvApp& app : m_AllApps) {
        // The rows are found by app id, so only the first with the same one counts
        if (seen.contains(app.id)) {
            continue;
        }
        seen.insert(app.id);

        // Don't immediately hide games that were previously visible. This
        // allows users to easily uncheck the "Hide App" checkbox if they
        // check it by mistake.
        if (m_ShowHiddenGames || !app.hidden || findVisibleApp(app.id) >= 0) {
            visibleApps.append(app);
        }
    }

    std::stable_sort(visibleApps.begin(), visibleApps.end(), [this](const NvApp& app1, const NvApp& app2) {
        const bool running1 = app1.id == m_CurrentGameId;
        const bool running2 = app2.id == m_CurrentGameId;
        return running1 != running2 ? running1 : app1.name.toLower() < app2.name.toLower();
    });

    return visibleApps;
}

void AppModel::moveApp(int from, int to)
{
    // The destination counts the rows as they are before the move
    beginMoveRows(QModelIndex(), from, from, QModelIndex(), to > from ? to + 1 : to);
    m_VisibleApps.move(from, to);
    endMoveRows();
}

void AppModel::updateVisibleApps()
{
    const QVector<NvApp> newApps = getVisibleApps();
    const auto newIndexOf = [&newApps](int appId) {
        for (int i = 0; i < newApps.count(); i++) {
            if (newApps[i].id == appId) {
                return i;
            }
        }
        return -1;
    };

    // Process removals first
    for (int i = m_VisibleApps.count() - 1; i >= 0; i--) {
        if (newIndexOf(m_VisibleApps[i].id) < 0) {
            beginRemoveRows(QModelIndex(), i, i);
            m_VisibleApps.removeAt(i);
            endRemoveRows();
        }
    }

    // Now put the right game in each row, from the top
    for (int i = 0; i < newApps.count(); i++) {
        const int index = findVisibleApp(newApps[i].id, i);
        if (index < 0) {
            beginInsertRows(QModelIndex(), i, i);
            m_VisibleApps.insert(i, newApps[i]);
            endInsertRows();
        }
        else if (index == i + 1) {
            // The game in this row belongs further down: one move instead of one for each game after it
            moveApp(i, qMin(newIndexOf(m_VisibleApps[i].id), int(m_VisibleApps.count()) - 1));
        }
        else if (index > i) {
            moveApp(index, i);
        }

        if (m_VisibleApps[i] != newApps[i]) {
            m_VisibleApps[i] = newApps[i];
            emit dataChanged(createIndex(i, 0), createIndex(i, 0));
        }
    }

    Q_ASSERT(newApps == m_VisibleApps);
}

void AppModel::setAppHidden(int appId, bool hidden)
{
    if (m_Computer == nullptr) {
        return;
    }

    {
        QWriteLocker lock(&m_Computer->lock);

        for (NvApp& app : m_Computer->appList) {
            if (app.id == appId) {
                app.hidden = hidden;
                break;
            }
        }
    }

    m_ComputerManager->clientSideAttributeUpdated(m_Computer);
}

void AppModel::setAppDirectLaunch(int appId, bool directLaunch)
{
    // For a game that is gone, the others must keep theirs
    if (m_Computer == nullptr || findVisibleApp(appId) < 0) {
        return;
    }

    {
        QWriteLocker lock(&m_Computer->lock);

        for (NvApp& app : m_Computer->appList) {
            if (directLaunch) {
                // We must clear direct launch from all other apps
                // to set it on the new app.
                app.directLaunch = app.id == appId;
            }
            else if (app.id == appId) {
                // If we're clearing direct launch, we're done once we
                // find our matching app ID.
                app.directLaunch = false;
                break;
            }
        }
    }

    m_ComputerManager->clientSideAttributeUpdated(m_Computer);
}

void AppModel::handleComputerStateChanged(NvComputer* computer)
{
    // Ignore updates for computers that aren't ours
    if (m_Computer == nullptr || computer != m_Computer) {
        return;
    }

    const QVector<NvApp> oldApps = m_AllApps;
    const int oldGameId = m_CurrentGameId;
    const bool couldLoadBoxArt = m_CanLoadBoxArt;
    readComputer();

    if (m_AllApps != oldApps || m_CurrentGameId != oldGameId) {
        updateVisibleApps();
    }

    if (m_CurrentGameId != oldGameId) {
        for (int appId : { oldGameId, m_CurrentGameId }) {
            const int index = findVisibleApp(appId);
            if (index >= 0) {
                emit dataChanged(createIndex(index, 0), createIndex(index, 0), { RunningRole });
            }
        }
    }

    // The box art that we couldn't ask for before
    if (m_CanLoadBoxArt && !couldLoadBoxArt && !m_VisibleApps.isEmpty()) {
        emit dataChanged(createIndex(0, 0), createIndex(m_VisibleApps.count() - 1, 0), { BoxArtRole });
    }

    emitChangedProperties();
}

void AppModel::handleComputerRemoved(NvComputer* computer)
{
    if (m_Computer != nullptr && computer == m_Computer) {
        showComputer(nullptr, m_ShowHiddenGames);
    }
}

void AppModel::handleBoxArtLoaded(QString computerUuid, int appId, QUrl /* image */)
{
    // The answer can be for a computer that was shown before
    if (m_Computer == nullptr || m_Computer->uuid != computerUuid) {
        return;
    }

    // The app may have been removed in the meantime
    const int index = findVisibleApp(appId);
    if (index >= 0) {
        // Let our view know the box art data has changed for this app
        emit dataChanged(createIndex(index, 0), createIndex(index, 0), { BoxArtRole });
    }
}
