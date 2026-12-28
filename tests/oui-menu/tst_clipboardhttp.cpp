// The app's own NvHTTP clipboard requests, against a false PC in this program on 127.0.0.1: the status
// they give ClipboardManager for each answer, and what they leave in the log. A refusal the PC means is
// expected (qInfo); anything else is a fault (qWarning).
#include <QtTest>

#include <QSslConfiguration>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "isolatedsettings.h"
#include "backend/identitymanager.h"
#include "backend/nvhttp.h"
#include "path.h"

// The app's other requests ask moonlight-common-c for this
const char* LiGetLaunchUrlQueryParameters() { return ""; }

// A certificate that is not the false PC's
static const char k_OtherCertificate[] =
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

static QStringList s_Warnings;
static QtMessageHandler s_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type != QtDebugMsg && type != QtInfoMsg) {
        s_Warnings += message;
    }
    s_TestLibHandler(type, context, message);
}

// Answers each HTTPS request with the status and text it is given, with this device's own certificate as
// the PC's. Only this program reaches it.
struct FalsePc : QTcpServer
{
    int status = 200;
    QByteArray text;
    QByteArrayList methods;
    QByteArrayList bodies;

    void incomingConnection(qintptr handle) override
    {
        QSslSocket* socket = new QSslSocket(this);
        socket->setSocketDescriptor(handle);
        QByteArray* received = new QByteArray;
        connect(socket, &QObject::destroyed, [received] { delete received; });
        connect(socket, &QSslSocket::readyRead, this, [this, socket, received] {
            *received += socket->readAll();
            const int headerEnd = received->indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            int length = 0;
            for (const QByteArray& line : received->left(headerEnd).split('\n')) {
                if (line.toLower().startsWith("content-length:")) {
                    length = line.mid(15).trimmed().toInt();
                }
            }
            if (received->size() < headerEnd + 4 + length) {
                return;
            }
            methods += received->left(received->indexOf(' '));
            bodies += received->mid(headerEnd + 4, length);
            const QByteArray reason = status == 200 ? "OK" : status == 401 ? "Unauthorized" : status == 403 ? "Forbidden" : "Error";
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " " + reason +
                          "\r\nConnection: close\r\nContent-Type: text/plain\r\nContent-Length: " +
                          QByteArray::number(text.size()) + "\r\n\r\n" + text);
            socket->disconnectFromHost();
        });
        const QSslConfiguration own = IdentityManager::get()->getSslConfig();
        socket->setLocalCertificate(own.localCertificate());
        socket->setPrivateKey(own.privateKey());
        socket->startServerEncryption();
    }
};

class TestClipboardHttp : public QObject
{
    Q_OBJECT

    enum Answer { Answers, OtherCertificate, NoAnswer };

    static void addRows()
    {
        QTest::addColumn<int>("answer");
        QTest::addColumn<int>("pcStatus");
        QTest::addColumn<QString>("pcText");
        QTest::addColumn<int>("status");
        QTest::addColumn<bool>("fault");

        QTest::newRow("text") << int(Answers) << 200 << "theirs" << 200 << false;
        QTest::newRow("empty") << int(Answers) << 200 << "" << 200 << false;
        QTest::newRow("not allowed") << int(Answers) << 401 << "" << 401 << false;
        QTest::newRow("not streaming") << int(Answers) << 403 << "" << 403 << false;
        // A server certificate mismatch is a 401 inside NvHTTP: it must not read as "not allowed"
        QTest::newRow("other certificate") << int(OtherCertificate) << 200 << "theirs" << 0 << true;
        QTest::newRow("no answer") << int(NoAnswer) << 200 << "" << 0 << true;
    }

    // The false PC, and an NvHTTP that reaches it
    struct Setup
    {
        FalsePc pc;
        std::unique_ptr<NvHTTP> http;

        bool start(int answer, int pcStatus, const QString& pcText)
        {
            if (!pc.listen(QHostAddress::LocalHost)) {
                return false;
            }
            pc.status = pcStatus;
            pc.text = pcText.toUtf8();
            const quint16 port = pc.serverPort();
            if (answer == NoAnswer) {
                // Nothing listens there any more
                pc.close();
            }
            const QSslCertificate certificate(answer == OtherCertificate ? QByteArray(k_OtherCertificate)
                                                                         : IdentityManager::get()->getCertificate());
            http.reset(new NvHTTP(NvAddress(QHostAddress(QHostAddress::LocalHost), 1), port, certificate));
            return !certificate.isNull();
        }
    };

    static void checkLog(bool fault)
    {
        const QStringList warnings = s_Warnings;
        s_Warnings.clear();
        if (fault) {
            QVERIFY2(!warnings.isEmpty(), "A fault must be a warning in the log");
        }
        else {
            QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        }
    }

private slots:
    void initTestCase()
    {
        s_TestLibHandler = qInstallMessageHandler(collectWarnings);
        if (!QSslSocket::supportsSsl()) {
            // Not even this device's own certificate can be made then
            QSKIP("Qt 5 has no SSL here");
        }
        Path::initialize(false);
        // Made before the requests, as the app does on its main thread
        IdentityManager::get();
    }

    void cleanup()
    {
        const QStringList warnings = s_Warnings;
        s_Warnings.clear();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void copyFromPc_data() { addRows(); }

    void copyFromPc()
    {
        QFETCH(int, answer);
        QFETCH(int, pcStatus);
        QFETCH(QString, pcText);
        QFETCH(int, status);
        QFETCH(bool, fault);
        Setup setup;
        QVERIFY(setup.start(answer, pcStatus, pcText));

        QString content = "left over";
        QCOMPARE(setup.http->getClipboardContent(content), status);
        QCOMPARE(content, status == 200 ? pcText : QString());
        QCOMPARE(setup.pc.methods, answer == Answers ? QByteArrayList{"GET"} : QByteArrayList());
        checkLog(fault);
    }

    void sendToPc_data()
    {
        addRows();
        QTest::newRow("PC error") << int(Answers) << 500 << "" << 500 << true;
    }

    void sendToPc()
    {
        QFETCH(int, answer);
        QFETCH(int, pcStatus);
        QFETCH(int, status);
        QFETCH(bool, fault);
        Setup setup;
        QVERIFY(setup.start(answer, pcStatus, QString()));

        QCOMPARE(setup.http->sendClipboardContent("mine é"), status);
        if (answer == Answers) {
            QCOMPARE(setup.pc.methods, QByteArrayList{"POST"});
            QCOMPARE(QString::fromUtf8(setup.pc.bodies.value(0)), QString("mine é"));
        }
        else {
            QCOMPARE(setup.pc.methods, QByteArrayList());
        }
        checkLog(fault);
    }

    // The PC's error, other than a refusal, on a copy
    void copyPcError()
    {
        Setup setup;
        QVERIFY(setup.start(Answers, 500, QString()));
        QString content;
        QCOMPARE(setup.http->getClipboardContent(content), 0);
        checkLog(true);
    }
};

int main(int argc, char* argv[])
{
    const IsolatedSettings isolated(argv[0], "tst_clipboardhttp");
    if (!isolated.isValid()) {
        return 1;
    }
    SDL_SetMainReady();
    QCoreApplication app(argc, argv);
    TestClipboardHttp test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_clipboardhttp.moc"
