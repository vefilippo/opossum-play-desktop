#pragma once

#include <QByteArrayList>
#include <QHostAddress>
#include <QImage>
#include <QNetworkProxy>
#include <QSslCertificate>
#include <QString>

#include <functional>

#include "backend/nvpairingmanager.h"

// A certificate that no PC here has any more
inline const char OLD_CERTIFICATE[] =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIBeTCCAR+gAwIBAgIUDonzaUduZ7NuriCeLYchyZT6VxkwCgYIKoZIzj0EAwIw\n"
    "ETEPMA0GA1UEAwwGT2xkIFBDMCAXDTI2MTIyNzE3NTgzMVoYDzIxMjYxMjAzMTc1\n"
    "ODMxWjARMQ8wDQYDVQQDDAZPbGQgUEMwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNC\n"
    "AARQ66ZCIPqt/bswrk8sqQFtMoy6kOXxy0VMrmQ01B+B9tEE8H2hbRisvnfensEu\n"
    "2PYE5Q8ohitLQKrWAXWjQ5NFo1MwUTAdBgNVHQ4EFgQUhOLQ8Q/ob9Ids+cgHxXP\n"
    "Udpsv2UwHwYDVR0jBBgwFoAUhOLQ8Q/ob9Ids+cgHxXPUdpsv2UwDwYDVR0TAQH/\n"
    "BAUwAwEB/zAKBggqhkjOPQQDAgNIADBFAiAVa0yuOfYS5PSKxWAkdWciGbthstYU\n"
    "vRhMl2w9zRh00gIhAI2Rv5iLqbyFsvo0YquEGBXR5hYvWq+DvJfPjV7nNAjE\n"
    "-----END CERTIFICATE-----\n";

// The app's ComputerManager, NvComputer, BoxArtManager and models as they are, with this program's own
// NvHTTP, NvPairingManager, CompatFetcher, Limelight functions and UDP socket linked in. So nothing
// asks or answers on the network, and the test says what a PC would answer. The app has no seam for it.
namespace FakeNetwork
{
    struct CoverRequest
    {
        QString address;
        int httpsPort;
        QSslCertificate certificate;
        int appId;
    };

    // The PC's answer to a request for a cover. Runs on a thread of BoxArtManager and may block; a null
    // picture is a failure. Set it while no request runs.
    extern std::function<QImage(const CoverRequest&)> cover;

    // The PC's answer to pairing with a PIN, or with a one-time password if there is no "request". Runs on a thread of ComputerManager's own pool.
    extern std::function<NvPairingManager::PairState(const QString& pin)> pairing;

    // The PC's certificate as PEM, which pairing with a PIN hands over when it worked. No QSslCertificate:
    // a global one starts Qt's SSL before main(), and with it paths of the real profile.
    extern QByteArray pairedCertificate;

    // The PC's answer to any other request, such as the first and last step of a one-time password or quitting a game.
    // Runs on a thread of ComputerManager's pool for pairing, or of the global one, may block and may throw.
    extern std::function<QString(const QString& command, const QString& arguments)> request;

    // What a PC says about itself, as XML, to whom has this certificate of it. Runs on a thread that polls
    // or adds a PC, may block and may throw.
    extern std::function<QString(const QString& address, const QSslCertificate& certificate)> serverInfo;

    // The address of this network on the Internet, or null for none. Runs on a thread that adds a PC and may block.
    extern std::function<QHostAddress()> externalAddress;

    // The packets sent to wake a PC, one for each address and port
    QByteArrayList takeWakePackets();
    void addWakePacket(const QByteArray& packet);

    // Everything back to "no answer"
    void reset();
}

// What NvComputer::wake() sends with
class RecordingSocket
{
public:
    template<typename Address>
    qint64 writeDatagram(const QByteArray& packet, const Address&, quint16)
    {
        FakeNetwork::addWakePacket(packet);
        return packet.size();
    }
    int error() const { return 0; }
};

// What NvComputer::getActiveAddressReachability() connects with: nobody answers
class DeafSocket
{
public:
    void setProxy(const QNetworkProxy&) {}
    void connectToHost(const QString&, quint16) {}
    bool waitForConnected(int) { return false; }
    QHostAddress localAddress() const { return QHostAddress(); }
    QHostAddress peerAddress() const { return QHostAddress(); }
};
