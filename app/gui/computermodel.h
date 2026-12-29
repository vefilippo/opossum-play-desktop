#include "backend/computermanager.h"

#include <QAbstractListModel>
#include <QHash>
#include <QTimer>

class ComputerModel : public QAbstractListModel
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
        // The name of the game, empty when none runs or the PC's list doesn't have it
        RunningGameRole,
        // wakeComputer() was called and the PC hasn't answered yet
        WakingRole
    };
    // QML asks for some by name
    Q_ENUM(Roles)

    // What a PC's card says: the first that applies, in this order
    enum CardState
    {
        Checking,
        Off,
        Unsupported,
        NotPaired,
        Running,
        Online
    };
    Q_ENUM(CardState)

    explicit ComputerModel(QObject* object = nullptr);

    // Must be called before any QAbstractListModel functions
    Q_INVOKABLE void initialize(ComputerManager* computerManager);

    QVariant data(const QModelIndex &index, int role) const override;

    int rowCount(const QModelIndex &parent) const override;

    virtual QHash<int, QByteArray> roleNames() const override;

    static CardState cardState(NvComputer::ComputerState state, bool supported,
                               NvComputer::PairState pairState, int gameId);

    // -1 when no PC has it
    Q_INVOKABLE int indexOf(QString uuid) const;

    Q_INVOKABLE void deleteComputer(int computerIndex);

    Q_INVOKABLE QString generatePinString();

    // Both return the number of this attempt, a new one each time and never 0. pairingCompleted() has it.
    Q_INVOKABLE int pairComputer(int computerIndex, QString pin);

    Q_INVOKABLE int pairComputerWithOTP(int computerIndex, QString pin, QString passphrase);

    Q_INVOKABLE void testConnectionForComputer(int computerIndex);

    // For C++ callers on the GUI thread; nullptr when the index is out of range.
    NvComputer* computerAt(int computerIndex) const;

    // Does nothing for a PC that is online or can't be woken
    Q_INVOKABLE void wakeComputer(int computerIndex);

    // How long "waking" stays on for a PC that doesn't answer
    void setWakingTime(int ms) { m_WakingTime = ms; }

    Q_INVOKABLE void renameComputer(int computerIndex, QString name);

signals:
    // error: undefined when it worked. attempt: what pairComputer() returned; one that the user gave up
    // still answers. Nothing is said about a PC that was deleted meanwhile.
    void pairingCompleted(QString uuid, QVariant error, int attempt);
    void connectionTestCompleted(int result, QString blockedPorts);

private slots:
    void handleComputerStateChanged(NvComputer* computer);

    void handleComputerRemoved(NvComputer* computer);

    void handlePairingCompleted(NvComputer* computer, QString error, int attempt);

private:
    static QString details(const NvComputer* computer);
    void stopWaking(const QString& uuid);

    QVector<NvComputer*> m_Computers;
    ComputerManager* m_ComputerManager;
    // By uuid, for the PCs that are waking
    QHash<QString, QTimer*> m_Waking;
    int m_WakingTime = 60000;
};
