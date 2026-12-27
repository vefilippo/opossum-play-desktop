// The app's NvComputer, which would wake PCs of this network, or connect to one
#include <QTcpSocket>
#include <QUdpSocket>

#include "nonetwork.h"

#define QUdpSocket RecordingSocket
#define QTcpSocket DeafSocket
#include "../../app/backend/nvcomputer.cpp"
