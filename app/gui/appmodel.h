#pragma once

#include "backend/boxartmanager.h"
#include "backend/computermanager.h"
#include "streaming/session.h"

#include <QAbstractListModel>

// The games of one PC at a time: the running one first, the rest by name. A game that starts or ends
// moves to its new row. Games are named by their app id, because their rows change.
class AppModel : public QAbstractListModel
{
    Q_OBJECT
    // 0 when none runs. The name is empty for a game that isn't in the PC's list.
    Q_PROPERTY(int runningAppId READ runningAppId NOTIFY runningAppChanged)
    Q_PROPERTY(QString runningAppName READ runningAppName NOTIFY runningAppChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // Whether the list of the PC is here, hidden games included. A PC that was just paired is shown before.
    Q_PROPERTY(bool hasList READ hasList NOTIFY hasListChanged)

    enum Roles
    {
        NameRole = Qt::UserRole,
        RunningRole,
        BoxArtRole,
        HiddenRole,
        AppIdRole,
        DirectLaunchRole,
        AppCollectorGameRole,
    };

public:
    explicit AppModel(QObject *parent = nullptr);

    // Until then it is empty. It then shows the PC that showPc() asked for last.
    Q_INVOKABLE void initialize(ComputerManager* computerManager);

    // Shows the games of this PC, or nothing for "" or a PC that isn't there. When the PC is deleted
    // the games go by themselves. A game that is hidden while it is shown stays until the PC changes.
    Q_INVOKABLE void showPc(QString uuid, bool withHidden);

    // nullptr for a game that isn't in the PC's list
    Q_INVOKABLE Session* createSessionForApp(int appId);

    // 0 without one
    Q_INVOKABLE int directLaunchAppId() const;

    Q_INVOKABLE void quitRunningApp();

    Q_INVOKABLE void setAppHidden(int appId, bool hidden);

    Q_INVOKABLE void setAppDirectLaunch(int appId, bool directLaunch);

    int runningAppId() const { return m_CurrentGameId; }
    QString runningAppName() const { return m_CurrentGameName; }
    int count() const { return m_VisibleApps.count(); }
    bool hasList() const { return !m_AllApps.isEmpty(); }

    QVariant data(const QModelIndex &index, int role) const override;

    int rowCount(const QModelIndex &parent) const override;

    virtual QHash<int, QByteArray> roleNames() const override;

private slots:
    void handleComputerStateChanged(NvComputer* computer);

    void handleComputerRemoved(NvComputer* computer);

    void handleBoxArtLoaded(QString computerUuid, int appId, QUrl image);

signals:
    void runningAppChanged();
    void countChanged();
    void hasListChanged();

private:
    void showComputer(NvComputer* computer, bool withHidden);

    // Copies what we need from m_Computer
    void readComputer();

    // From m_AllApps, in the order of the rows
    QVector<NvApp> getVisibleApps() const;

    void updateVisibleApps();

    void moveApp(int from, int to);

    void emitChangedProperties();

    int findVisibleApp(int appId, int from = 0) const;

    // nullptr when nothing is shown. Shared with other threads: use its lock.
    NvComputer* m_Computer = nullptr;
    BoxArtManager m_BoxArtManager;
    ComputerManager* m_ComputerManager = nullptr;
    QVector<NvApp> m_VisibleApps, m_AllApps;
    int m_CurrentGameId = 0;
    bool m_CanLoadBoxArt = false;
    bool m_ShowHiddenGames = false;
    // Asked for before initialize()
    QString m_WantedPc;

    // As last told by the signals
    QString m_CurrentGameName;
    int m_LastGameId = 0;
    int m_LastCount = 0;
    bool m_LastHasList = false;
};
