#include "nonetwork.h"

#include <QMutex>
#include <QRegularExpression>
#include <QtEndian>

#include <Limelight.h>

#include "backend/nvcomputer.h"
#include "backend/nvhttp.h"
#include "settings/compatfetcher.h"
#include "streaming/session.h"

static QMutex s_Mutex;
static QByteArrayList s_WakePackets;

std::function<QImage(const FakeNetwork::CoverRequest&)> FakeNetwork::cover;
std::function<NvPairingManager::PairState(const QString&)> FakeNetwork::pairing;
QByteArray FakeNetwork::pairedCertificate;
std::function<QString(const QString&, const QString&)> FakeNetwork::request;
std::function<QString(const QString&, const QSslCertificate&)> FakeNetwork::serverInfo;

std::function<QHostAddress()> FakeNetwork::externalAddress;

QByteArrayList FakeNetwork::takeWakePackets()
{
    const QMutexLocker lock(&s_Mutex);
    QByteArrayList packets;
    packets.swap(s_WakePackets);
    return packets;
}

void FakeNetwork::addWakePacket(const QByteArray& packet)
{
    const QMutexLocker lock(&s_Mutex);
    s_WakePackets += packet;
}

void FakeNetwork::reset()
{
    cover = nullptr;
    pairing = nullptr;
    pairedCertificate.clear();
    request = nullptr;
    serverInfo = nullptr;
    externalAddress = nullptr;
    takeWakePackets();
}

Session::Session(NvComputer* computer, NvApp& app) : computer(computer), appId(app.id) {}

[[noreturn]] static void noAnswer()
{
    throw QtNetworkReplyException(QNetworkReply::HostNotFoundError, "There is no network");
}

// tst_pairinglog has the app's own ones
#ifndef REAL_HTTP
NvHTTP::NvHTTP(NvAddress address, uint16_t httpsPort, QSslCertificate serverCert)
    : m_Address(address), m_ServerCert(serverCert)
{
    setHttpsPort(httpsPort);
}
NvHTTP::NvHTTP(NvComputer* computer) : NvHTTP(computer->activeAddress, computer->activeHttpsPort, computer->serverCert) {}
void NvHTTP::setServerCert(QSslCertificate serverCert) { m_ServerCert = serverCert; }
void NvHTTP::setAddress(NvAddress address) { m_Address = address; }
void NvHTTP::setHttpsPort(uint16_t port) { m_BaseUrlHttps.setPort(port); }
NvAddress NvHTTP::address() { return m_Address; }
QSslCertificate NvHTTP::serverCert() { return m_ServerCert; }
uint16_t NvHTTP::httpPort() { return m_Address.port(); }
uint16_t NvHTTP::httpsPort() { return m_BaseUrlHttps.port(); }
int NvHTTP::getCurrentGame(QString) { return 0; }
QString NvHTTP::getXmlString(QString xml, QString tag)
{
    return QRegularExpression("<" + tag + ">([^<]*)</").match(xml).captured(1);
}
QStringList NvHTTP::getXmlArray(QString, QString) { return QStringList(); }
QVector<NvDisplayMode> NvHTTP::getDisplayModeList(QString) { return {}; }
QString NvHTTP::getServerInfo(NvLogLevel, bool)
{
    if (!FakeNetwork::serverInfo) {
        noAnswer();
    }
    return FakeNetwork::serverInfo(m_Address.address(), m_ServerCert);
}
QString NvHTTP::openConnectionToString(QUrl, QString command, QString arguments, int, NvLogLevel)
{
    if (!FakeNetwork::request) {
        noAnswer();
    }
    return FakeNetwork::request(command, arguments);
}
QVector<NvApp> NvHTTP::getAppList() { noAnswer(); }
void NvHTTP::quitApp() { openConnectionToString(m_BaseUrlHttps, "cancel", QString(), 0); }
QImage NvHTTP::getBoxArt(int appId)
{
    if (!FakeNetwork::cover) {
        noAnswer();
    }
    return FakeNetwork::cover({m_Address.address(), m_BaseUrlHttps.port(), m_ServerCert, appId});
}

NvPairingManager::NvPairingManager(NvComputer* computer) : m_Http(computer), m_Cert(nullptr), m_PrivateKey(nullptr) {}
NvPairingManager::~NvPairingManager() {}
NvPairingManager::PairState NvPairingManager::pair(QString, QString pin, QSslCertificate& serverCert, const QString* otpPassphrase)
{
    if (otpPassphrase && FakeNetwork::request) {
        // The first and the last step. tst_pairinglog has them all.
        const QString first = FakeNetwork::request("pair", "phrase=getservercert");
        const QString last = FakeNetwork::request("pair", "phrase=pairchallenge");
        if (!last.contains("<paired>1</paired>")) {
            return FAILED;
        }
        serverCert = QSslCertificate(QByteArray::fromHex(NvHTTP::getXmlString(first, "plaincert").toLatin1()));
        return PAIRED;
    }
    const PairState result = FakeNetwork::pairing ? FakeNetwork::pairing(pin) : FAILED;
    if (result == PAIRED && !FakeNetwork::pairedCertificate.isEmpty()) {
        serverCert = QSslCertificate(FakeNetwork::pairedCertificate);
    }
    return result;
}

#else
const char* LiGetLaunchUrlQueryParameters() { return ""; }
#endif

CompatFetcher::CompatFetcher(QObject* parent) : QObject(parent), m_Nam(nullptr) {}
void CompatFetcher::start() {}
bool CompatFetcher::isGfeVersionSupported(QString) { return true; }
void CompatFetcher::handleCompatInfoFetched(QNetworkReply*) {}

unsigned int LiTestClientConnectivity(const char*, unsigned short, unsigned int) { return ML_TEST_RESULT_INCONCLUSIVE; }
void LiStringifyPortFlags(unsigned int, const char*, char* output, int size) { if (size > 0) output[0] = 0; }
int LiFindExternalAddressIP4(const char*, unsigned short, unsigned int* address)
{
    const QHostAddress found = FakeNetwork::externalAddress ? FakeNetwork::externalAddress() : QHostAddress();
    *address = qToBigEndian(found.toIPv4Address());
    return found.isNull() ? -1 : 0;
}
