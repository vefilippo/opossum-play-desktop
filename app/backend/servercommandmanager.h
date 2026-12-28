#pragma once

#include <QObject>
#include <QQmlEngine>
#include "nvcomputer.h"

class NvHTTP;

// Declare opaque pointers for Qt's meta-object system
// (Only declare if not already declared by clipboardmanager.h)
#ifndef NVCOMPUTER_OPAQUE_DECLARED
#define NVCOMPUTER_OPAQUE_DECLARED
Q_DECLARE_OPAQUE_POINTER(NvComputer*)
#endif

#ifndef NVHTTP_OPAQUE_DECLARED
#define NVHTTP_OPAQUE_DECLARED
Q_DECLARE_OPAQUE_POINTER(NvHTTP*)
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
// Qt 5 also needs the pointer type registered to use it in Q_INVOKABLE methods
Q_DECLARE_METATYPE(NvHTTP*)
#endif
#endif

// The commands the PC offers (Apollo's "server commands"). It lists their names in its server
// info and runs one by its position in that list; the client needs the SERVER_COMMAND permission.
class ServerCommandManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    // Gone: the PC's list no longer has the command there. Failed: it is there, but didn't go out.
    enum SendResult { Sent, Gone, Failed };
    Q_ENUM(SendResult)

    explicit ServerCommandManager(QObject *parent = nullptr);

    // Connection management
    Q_INVOKABLE void setConnection(NvComputer *computer, NvHTTP *http);
    Q_INVOKABLE void disconnect();

    // The PC's list as it is now, empty without the permission
    Q_INVOKABLE QStringList commandNames() const;

    // Runs the command at index, if it is still the one called name. Sending needs a running stream.
    Q_INVOKABLE SendResult sendCommand(int index, const QString &name);

private:
    NvComputer *m_computer = nullptr;
};
