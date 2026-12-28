#include "servercommandmanager.h"
#include "serverpermissions.h"

#include <QDebug>
#include <Limelight.h>

ServerCommandManager::ServerCommandManager(QObject *parent)
    : QObject(parent)
{
}

void ServerCommandManager::setConnection(NvComputer *computer, NvHTTP *)
{
    m_computer = computer;
}

void ServerCommandManager::disconnect()
{
    m_computer = nullptr;
}

QStringList ServerCommandManager::commandNames() const
{
    if (!m_computer) {
        return QStringList();
    }
    // The PC is polled on another thread
    QReadLocker lock(&m_computer->lock);
    if (!(m_computer->serverPermissions & ServerPermissions::SERVER_COMMAND)) {
        return QStringList();
    }
    return m_computer->serverCommands;
}

ServerCommandManager::SendResult ServerCommandManager::sendCommand(int index, const QString &name)
{
    const QStringList names = commandNames();
    if (index < 0 || index >= names.size() || names[index] != name) {
        qInfo() << "ServerCommandManager: The PC no longer has this command there:" << name;
        return Gone;
    }
    // The protocol has one byte for the position
    if (index > UINT8_MAX) {
        qWarning() << "ServerCommandManager: Too far down the list to be sent:" << name;
        return Failed;
    }

    const int result = LiSendExecServerCmd(static_cast<uint8_t>(index));
    qInfo() << "ServerCommandManager: Sent command" << name << "result:" << result;
    return result == 0 ? Sent : Failed;
}
