#include "nonetwork.h"

#include <Limelight.h>

#include "backend/nvhttp.h"

int FakeNetwork::clipboardStatus = 0;
QString FakeNetwork::clipboardText;
QStringList FakeNetwork::postedTexts;
QList<int> FakeNetwork::sentCommands;
int FakeNetwork::commandResult = 0;
int FakeNetwork::requests = 0;

void FakeNetwork::reset()
{
    clipboardStatus = 0;
    clipboardText.clear();
    postedTexts.clear();
    sentCommands.clear();
    commandResult = 0;
    requests = 0;
}

NvHTTP::NvHTTP(NvAddress address, uint16_t, QSslCertificate serverCert)
    : m_Address(address), m_ServerCert(serverCert)
{
}

int NvHTTP::getClipboardContent(QString& content)
{
    FakeNetwork::requests++;
    content = FakeNetwork::clipboardStatus == 200 ? FakeNetwork::clipboardText : QString();
    return FakeNetwork::clipboardStatus;
}

int NvHTTP::sendClipboardContent(const QString& content)
{
    FakeNetwork::requests++;
    FakeNetwork::postedTexts += content;
    return FakeNetwork::clipboardStatus;
}

QString NvHTTP::openConnectionToString(QUrl, QString, QString, int, NvLogLevel)
{
    FakeNetwork::requests++;
    return QString();
}

int LiSendExecServerCmd(uint8_t cmdId)
{
    FakeNetwork::sentCommands += cmdId;
    return FakeNetwork::commandResult;
}
