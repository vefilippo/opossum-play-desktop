#include <QtTest>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QMutex>
#include <QSettings>
#include <QSignalSpy>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThreadPool>
#include <QUrlQuery>

#include <SDL.h>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include "backend/computermanager.h"
#include "backend/identitymanager.h"
#include "backend/nvhttp.h"
#include "gui/computermodel.h"
#include "isolatedsettings.h"
#include "nonetwork.h"
#include "path.h"
#include "settings/streamingpreferences.h"

// What a pairing and the start of a game leave in the log, with the app's own requests to a false PC in this program: people
// send their log to others. A PIN is short, so with the hash and the salt it can be guessed.
// Also what the app makes of a PC that doesn't know this device any more, or has a new certificate.

static QMutex s_Mutex;
static QStringList s_Messages;

// Any thread
static void capture(QtMsgType, const QMessageLogContext&, const QString& message)
{
    const QMutexLocker lock(&s_Mutex);
    s_Messages += message;
}

// Answers every request with "404 Not Found", or never. Only this PC reaches it.
struct FalsePc : QTcpServer
{
    QList<QUrlQuery> requests;

    explicit FalsePc(bool answers)
    {
        connect(this, &QTcpServer::newConnection, this, [this, answers] {
            while (QTcpSocket* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket, answers] {
                    // "GET /pair?... HTTP/1.1"
                    const QByteArray line = socket->readAll().split('\n').first();
                    if (line.startsWith("GET ")) {
                        requests += QUrlQuery(QUrl(QString::fromLatin1(line.split(' ')[1])));
                        if (answers) {
                            socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        }
                    }
                });
            }
        });
    }
};

// Answers by HTTP, or by HTTPS with this device's own certificate as the PC's. An empty answer is "404 Not Found".
struct AnsweringPc : QTcpServer
{
    std::function<QString(const QString& path, const QUrlQuery& query)> answer;
    const bool secure;
    int requests = 0;

    explicit AnsweringPc(bool secure) : secure(secure) {}

    void incomingConnection(qintptr handle) override
    {
        QSslSocket* socket = new QSslSocket(this);
        socket->setSocketDescriptor(handle);
        connect(socket, &QSslSocket::readyRead, this, [this, socket] {
            const QByteArray line = socket->readAll().split('\n').first();
            if (!line.startsWith("GET ")) {
                return;
            }
            requests++;
            const QUrl url(QString::fromLatin1(line.split(' ')[1]));
            const QByteArray body = answer(url.path(), QUrlQuery(url)).toUtf8();
            socket->write((body.isEmpty() ? "HTTP/1.1 404 Not Found" : "HTTP/1.1 200 OK")
                          + QByteArray("\r\nConnection: close\r\nContent-Length: ") + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        });
        if (secure) {
            const QSslConfiguration own = IdentityManager::get()->getSslConfig();
            socket->setLocalCertificate(own.localCertificate());
            socket->setPrivateKey(own.privateKey());
            socket->startServerEncryption();
        }
    }
};

static QByteArray sha256(const QByteArray& data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256); }

static QByteArray aes(const QByteArray& data, const QByteArray& key, bool encrypt)
{
    QByteArray result(data.size(), 0);
    int size = 0;
    EVP_CIPHER_CTX* context = EVP_CIPHER_CTX_new();
    EVP_CipherInit(context, EVP_aes_128_ecb(), reinterpret_cast<const unsigned char*>(key.constData()), nullptr, encrypt);
    EVP_CIPHER_CTX_set_padding(context, 0);
    EVP_CipherUpdate(context, reinterpret_cast<unsigned char*>(result.data()), &size,
                     reinterpret_cast<const unsigned char*>(data.constData()), data.size());
    EVP_CIPHER_CTX_free(context);
    return result;
}

struct Identity
{
    QByteArray certificate, privateKey;

    static Identity own() { return {IdentityManager::get()->getCertificate(), IdentityManager::get()->getPrivateKey()}; }

    // Somebody else's. With a signature, that is put in place of its own.
    static Identity other(const QByteArray& signature = QByteArray())
    {
        EVP_PKEY* pair = nullptr;
        EVP_PKEY_CTX* context = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
        EVP_PKEY_keygen_init(context);
        EVP_PKEY_CTX_set_rsa_keygen_bits(context, 2048);
        EVP_PKEY_keygen(context, &pair);
        EVP_PKEY_CTX_free(context);
        X509* x509 = X509_new();
        X509_set_version(x509, 2);
        ASN1_INTEGER_set(X509_get_serialNumber(x509), 1);
        X509_gmtime_adj(X509_getm_notBefore(x509), 0);
        X509_gmtime_adj(X509_getm_notAfter(x509), 3600);
        X509_set_pubkey(x509, pair);
        X509_NAME_add_entry_by_txt(X509_get_subject_name(x509), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("Other"), -1, -1, 0);
        X509_set_issuer_name(x509, X509_get_subject_name(x509));
        X509_sign(x509, pair, EVP_sha256());
        if (!signature.isEmpty()) {
            const ASN1_BIT_STRING* own;
            X509_get0_signature(&own, nullptr, x509);
            ASN1_STRING_set(const_cast<ASN1_BIT_STRING*>(own), signature.constData(), signature.size());
        }
        Identity result;
        BIO* bio = BIO_new(BIO_s_mem());
        char* data = nullptr;
        int size = 0;
        PEM_write_bio_X509(bio, x509);
        size = int(BIO_get_mem_data(bio, &data));
        result.certificate = QByteArray(data, size);
        BIO_free(bio);
        bio = BIO_new(BIO_s_mem());
        PEM_write_bio_PrivateKey(bio, pair, nullptr, nullptr, 0, nullptr, nullptr);
        size = int(BIO_get_mem_data(bio, &data));
        result.privateKey = QByteArray(data, size);
        BIO_free(bio);
        X509_free(x509);
        EVP_PKEY_free(pair);
        return result;
    }

    QByteArray signature() const
    {
        BIO* bio = BIO_new_mem_buf(certificate.constData(), certificate.size());
        X509* x509 = PEM_read_bio_X509(bio, nullptr, nullptr, nullptr);
        BIO_free(bio);
        const ASN1_BIT_STRING* bits;
        X509_get0_signature(&bits, nullptr, x509);
        const QByteArray result(reinterpret_cast<const char*>(ASN1_STRING_get0_data(bits)), ASN1_STRING_length(bits));
        X509_free(x509);
        return result;
    }

    QByteArray sign(const QByteArray& data) const
    {
        BIO* bio = BIO_new_mem_buf(privateKey.constData(), privateKey.size());
        EVP_PKEY* pair = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
        BIO_free(bio);
        EVP_MD_CTX* context = EVP_MD_CTX_new();
        size_t size = 0;
        const auto bytes = reinterpret_cast<const unsigned char*>(data.constData());
        EVP_DigestSignInit(context, nullptr, EVP_sha256(), nullptr, pair);
        EVP_DigestSign(context, nullptr, &size, bytes, data.size());
        QByteArray result(int(size), 0);
        EVP_DigestSign(context, reinterpret_cast<unsigned char*>(result.data()), &size, bytes, data.size());
        result.resize(int(size));
        EVP_MD_CTX_free(context);
        EVP_PKEY_free(pair);
        return result;
    }
};

// An Apollo with a one-time password, by its side of the protocol: see nvhttp.cpp there. Its certificate is this
// device's own, as is that of AnsweringPc.
struct OtpPc
{
    enum Attack {
        None,
        // Says yes to everything, without the PIN
        Impostor,
        // Knows the PIN, but not the key of the certificate
        NoKey,
        // Passes everything on to the PC and back, but has the PC's signature under its own key
        Relay,
        // The same with two certificates: the PC's, which Qt doesn't read, and its own
        TwoCertificates
    };

    // What the user got from Apollo
    QString pin = "1234";
    QString passphrase = "open sesame";
    Attack attack = None;
    bool active = true;

    QStringList steps;
    bool clientProved = false;

    // Empty is "404 Not Found"
    QString answer(const QString& path, const QUrlQuery& query)
    {
        const auto hex = [&](const char* name) { return QByteArray::fromHex(query.queryItemValue(name).toLatin1()); };
        const auto root = [](const QString& tag, const QByteArray& value) {
            return QString("<root status_code=\"200\"><paired>1</paired><%1>%2</%1></root>").arg(tag, QString(value.toHex()));
        };
        // Any mistake ends the attempt
        const auto fail = [this] {
            key.clear();
            phase = 0;
            return QString("<root status_code=\"400\" status_message=\"Out of order\"><paired>0</paired></root>");
        };
        const auto next = [this](int expected) { return phase == expected ? (phase++, true) : attack == Impostor; };
        const Identity own = Identity::own();

        if (path == "/unpair") {
            steps += "unpair";
            return QString();
        }
        if (query.queryItemValue("phrase") == "getservercert") {
            steps += "getservercert";
            // An attempt that is still open isn't replaced
            if (!next(0)) {
                return fail();
            }
            const QString salt = query.queryItemValue("salt");
            const bool right = active && query.queryItemValue("otpauth") == sha256((pin + salt + passphrase).toUtf8()).toHex().toUpper();
            // It doesn't say that the PIN is wrong, but goes on with one nobody knows
            key = sha256(QByteArray::fromHex(salt.toLatin1()) + (right && attack != Impostor ? pin.toUtf8() : QByteArray("nobody knows"))).left(16);
            if (!active) {
                return "<root status_code=\"200\" status_message=\"OTP auth not available.\"><paired>1</paired><plaincert>"
                       + QString(own.certificate.toHex()) + "</plaincert></root>";
            }
            if (attack == Relay) {
                attacker = Identity::other(own.signature());
                return root("plaincert", attacker.certificate);
            }
            if (attack == TwoCertificates) {
                attacker = Identity::other();
                return root("plaincert", QByteArray(own.certificate).replace("CERTIFICATE", "X509 CERTIFICATE") + "\n" + attacker.certificate);
            }
            return root("plaincert", own.certificate);
        }
        if (query.hasQueryItem("clientchallenge")) {
            steps += "clientchallenge";
            if (!next(1)) {
                return fail();
            }
            hash = sha256(aes(hex("clientchallenge"), key, false) + own.signature() + secret);
            return root("challengeresponse", aes(hash + challenge, key, true));
        }
        if (query.hasQueryItem("serverchallengeresp")) {
            steps += "serverchallengeresp";
            if (!next(2)) {
                return fail();
            }
            clientHash = aes(hex("serverchallengeresp"), key, false);
            return root("pairingsecret", secret + (attack == NoKey ? QByteArray(256, 'x') : attack == Relay ? attacker.sign(secret) : own.sign(secret)));
        }
        if (query.hasQueryItem("clientpairingsecret")) {
            const QByteArray clientSecret = hex("clientpairingsecret");
            steps += clientSecret.size() <= 16 ? "give up" : "clientpairingsecret";
            if (clientSecret.size() <= 16 || !next(3)) {
                return fail();
            }
            clientProved = clientHash == sha256(challenge + own.signature() + clientSecret.left(16));
            phase = 0;
            return QString("<root status_code=\"200\"><paired>%1</paired></root>").arg(clientProved || attack == Impostor);
        }
        steps += query.queryItemValue("phrase");
        return "<root status_code=\"200\"><paired>1</paired></root>";
    }

private:
    const QByteArray secret = QByteArray(16, 's');
    const QByteArray challenge = QByteArray(16, 'c');
    int phase = 0;
    Identity attacker;
    QByteArray key, hash, clientHash;
};

class TestPairingLog : public QObject
{
    Q_OBJECT

    static void storePc()
    {
        QSettings settings;
        settings.beginWriteArray("hosts");
        settings.setArrayIndex(0);
        settings.setValue("hostname", "Attic");
        settings.setValue("uuid", "a");
        settings.endArray();
    }

    // The one PC, at the address of the false one
    static NvComputer* reach(ComputerManager& manager, const FalsePc& falsePc)
    {
        NvComputer* pc = manager.getComputers()[0];
        pc->activeAddress = NvAddress(QHostAddress(QHostAddress::LocalHost), falsePc.serverPort());
        pc->activeHttpsPort = falsePc.serverPort();
        pc->appVersion = "7.1.431.-1";
        return pc;
    }

    static QString serverInfo(bool paired, int httpsPort)
    {
        return QString("<root status_code=\"200\"><hostname>Attic</hostname><uniqueid>a</uniqueid><PairStatus>%1</PairStatus>"
                       "<HttpsPort>%2</HttpsPort><appversion>7.1.431.-1</appversion></root>").arg(paired).arg(httpsPort);
    }

private slots:
    void cleanup() { QSettings().clear(); }

    void initTestCase()
    {
        Path::initialize(false);
        qRegisterMetaType<NvComputer*>("NvComputer*");
    }

    void secretsAreHidden_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("hidden");
        QTest::newRow("nothing") << "http://pc:47989/serverinfo?uniqueid=1" << "http://pc:47989/serverinfo?uniqueid=1";
        QTest::newRow("all") << "a=1&salt=0f&clientcert=2d&otpauth=AB&passphrase=x%20y" << "a=1&salt=(hidden)&clientcert=2d&otpauth=(hidden)&passphrase=(hidden)";
        QTest::newRow("in a text") << "Error transferring http://pc/pair?salt=0f&otpauth=AB - server replied: No" << "Error transferring http://pc/pair?salt=(hidden)&otpauth=(hidden) - server replied: No";
        QTest::newRow("first, other case") << "SALT=0f" << "SALT=(hidden)";
        QTest::newRow("start of a game") << "appid=1&rikey=0a1b&rikeyid=-77&hdrMode=1" << "appid=1&rikey=(hidden)&rikeyid=(hidden)&hdrMode=1";
        QTest::newRow("other name") << "basalt=0f&salty=1" << "basalt=0f&salty=1";
    }

    void secretsAreHidden()
    {
        QFETCH(QString, text);
        QTEST(NvHTTP::hideSecrets(text), "hidden");
    }

    void pairingLeavesNoSecrets_data()
    {
        QTest::addColumn<bool>("otp");
        QTest::addColumn<bool>("answers");
        QTest::newRow("PIN") << false << true;
        QTest::newRow("one-time password") << true << true;
        // The request is given up after 5 seconds
        QTest::newRow("one-time password, no answer") << true << false;
    }

    void pairingLeavesNoSecrets()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which pairing needs");
        }
        QFETCH(bool, otp);
        QFETCH(bool, answers);
        // Not hexadecimal: certificates and ids can't have them by chance
        const QString pin = "7Z4Q";
        const QString passphrase = "open-sesame";

        FalsePc falsePc(answers);
        QVERIFY(falsePc.listen(QHostAddress::LocalHost));
        storePc();
        ComputerManager manager(StreamingPreferences::get());
        NvComputer* pc = reach(manager, falsePc);

        QSignalSpy done(&manager, &ComputerManager::pairingCompleted);
        s_Messages.clear();
        const QtMessageHandler before = qInstallMessageHandler(capture);
        otp ? manager.pairHostWithOTP(pc, pin, passphrase) : manager.pairHost(pc, pin);
        const bool finished = done.wait(15000);
        manager.findChild<QThreadPool*>()->waitForDone();
        qInstallMessageHandler(before);
        QVERIFY(finished);

        QCOMPARE(falsePc.requests.size(), 1);
        const QString salt = falsePc.requests[0].queryItemValue("salt");
        const QString hash = falsePc.requests[0].queryItemValue("otpauth");
        QCOMPARE(salt.size(), 32);
        QStringList secrets{pin, passphrase, salt};
        if (otp) {
            // The PC still gets the right ones
            QCOMPARE(hash, QString(QCryptographicHash::hash((pin + salt + passphrase).toUtf8(), QCryptographicHash::Sha256).toHex().toUpper()));
            secrets += hash;
        }

        // The page shows the error, and people send that, too
        const QString error = done[0][1].toString();
        QVERIFY(!error.isEmpty());
        const QStringList texts = s_Messages + QStringList{error};
        for (const QString& text : texts) {
            for (const QString& secret : secrets) {
                QVERIFY2(!text.contains(secret, Qt::CaseInsensitive), qPrintable(text.left(400)));
            }
        }
        // The rest of the line stays
        const QString log = s_Messages.join('\n');
        QVERIFY2(log.contains("phrase=getservercert&salt=(hidden)&clientcert="), qPrintable(log));
        QCOMPARE(log.contains("&otpauth=(hidden)"), otp);
        QCOMPARE(log.contains("Aborting timed out request"), !answers);
        QVERIFY2(!error.contains("http"), qPrintable(error));
    }

    void startLeavesNoKey_data()
    {
        QTest::addColumn<QString>("verb");
        QTest::newRow("launch") << "launch";
        QTest::newRow("resume") << "resume";
    }

    // The key of the stream is in the address, and the page shows the error
    void startLeavesNoKey()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which every request needs");
        }
        QFETCH(QString, verb);
        FalsePc falsePc(true);
        QVERIFY(falsePc.listen(QHostAddress::LocalHost));
        NvHTTP http(NvAddress(QHostAddress(QHostAddress::LocalHost), falsePc.serverPort()), falsePc.serverPort(), QSslCertificate());
        // The false PC has no certificate
        http.m_BaseUrlHttps.setScheme("http");
        STREAM_CONFIGURATION config = {};
        memset(config.remoteInputAesKey, 0xa7, sizeof(config.remoteInputAesKey));
        memset(config.remoteInputAesIv, 0x5c, sizeof(config.remoteInputAesIv));

        QString session, error;
        s_Messages.clear();
        const QtMessageHandler before = qInstallMessageHandler(capture);
        try {
            http.startApp(verb, false, 1, QString(), &config, false, false, 0, false, session);
        } catch (const QtNetworkReplyException& e) {
            error = e.toQString();
        }
        qInstallMessageHandler(before);

        QCOMPARE(falsePc.requests.size(), 1);
        const QString key = falsePc.requests[0].queryItemValue("rikey");
        const QString keyId = falsePc.requests[0].queryItemValue("rikeyid");
        QCOMPARE(key, QString("a7").repeated(16));
        QCOMPARE(keyId, QString::number(0x5c5c5c5c));
        const QStringList texts = s_Messages + QStringList{error};
        for (const QString& text : texts) {
            QVERIFY2(!text.contains(key) && !text.contains(keyId), qPrintable(text));
        }
        QVERIFY2(error.contains("&rikey=(hidden)&rikeyid=(hidden)&"), qPrintable(error));
        QVERIFY(s_Messages.join('\n').contains("&rikey=(hidden)&rikeyid=(hidden)&"));
    }

    void oneTimePassword_data()
    {
        QTest::addColumn<QString>("pin");
        QTest::addColumn<QString>("passphrase");
        QTest::addColumn<int>("attack");
        QTest::addColumn<QString>("error");
        // In place of the good answer at a step. Empty: 404. "never": none.
        QTest::addColumn<QString>("step");
        QTest::addColumn<QString>("answer");
        QTest::addColumn<QStringList>("steps");

        const QString refused = "The PC didn't accept the PIN or passphrase. Get a new one-time password from Apollo and try again.";
        const QString notActive = "No one-time password is active on the PC. Get a new one from Apollo and try again.";
        const QString other = "Pairing didn't work. Try again.";
        const QString no = "<root status_code=\"400\" status_message=\"No\"><paired>0</paired></root>";
        const QStringList all{"getservercert", "clientchallenge", "serverchallengeresp", "clientpairingsecret", "pairchallenge"};
        const QStringList end{"give up", "unpair"};
        const QStringList upToProof = all.mid(0, 3) + end;

        QTest::newRow("right") << "1234" << "open sesame" << int(OtpPc::None) << "" << "" << "" << all;
        QTest::newRow("wrong PIN") << "1235" << "open sesame" << int(OtpPc::None) << refused << "" << "" << upToProof;
        QTest::newRow("wrong passphrase") << "1234" << "" << int(OtpPc::None) << refused << "" << "" << upToProof;
        // Nothing of this device is proved to it, and its certificate isn't kept
        QTest::newRow("impostor") << "1234" << "open sesame" << int(OtpPc::Impostor) << refused << "" << "" << upToProof;
        QTest::newRow("certificate of another") << "1234" << "open sesame" << int(OtpPc::NoKey) << other << "" << "" << upToProof;
        QTest::newRow("somebody in between") << "1234" << "open sesame" << int(OtpPc::Relay) << other << "" << "" << all.mid(0, 1) + end;
        QTest::newRow("two certificates") << "1234" << "open sesame" << int(OtpPc::TwoCertificates) << other << "" << "" << upToProof;

        const auto at = [&](const char* name, int step, const QString& answer, const QString& error, bool unpair) {
            QTest::newRow(name) << "1234" << "open sesame" << int(OtpPc::None) << error << all[step] << answer
                                << all.mid(0, step + 1) + (unpair ? end : QStringList());
        };
        // Apollo's answer when none was created, or it has run out
        at("run out", 0, "<root status_code=\"200\" status_message=\"OTP auth not available.\"><paired>1</paired><plaincert>00</plaincert></root>", notActive, true);
        at("run out, with its status", 0, "<root status_code=\"503\" status_message=\"OTP auth not available.\"/>", notActive, true);
        at("404", 0, "", other, false);
        at("refused", 0, no, other, false);
        at("no certificate", 0, "<root status_code=\"200\"><paired>1</paired></root>", other, true);
        at("bad certificate", 0, "<root status_code=\"200\"><paired>1</paired><plaincert>00</plaincert></root>", other, true);
        at("refused at the challenge", 1, no, other, false);
        at("no challenge", 1, "<root status_code=\"200\"><paired>1</paired></root>", other, true);
        at("short challenge", 1, "<root status_code=\"200\"><paired>1</paired><challengeresponse>" + QString("ab").repeated(32) + "</challengeresponse></root>", other, true);
        at("broken challenge", 1, "<root status_code=\"200\"><paired>1</paired><challengeresponse>" + QString("ab").repeated(50) + "</challengeresponse></root>", other, true);
        at("refused at the response", 2, no, other, false);
        at("no secret", 2, "<root status_code=\"200\"><paired>1</paired></root>", other, true);
        at("refused at our secret", 3, no, other, false);
        at("refused at the end", 4, no, other, false);
    }

    // The PC must prove that it knows the PIN before it is trusted
    void oneTimePassword()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which pairing needs");
        }
        QFETCH(QString, pin);
        QFETCH(QString, passphrase);
        QFETCH(int, attack);
        QFETCH(QString, error);
        QFETCH(QString, step);
        QFETCH(QString, answer);
        QFETCH(QStringList, steps);
        OtpPc apollo;
        apollo.attack = OtpPc::Attack(attack);
        AnsweringPc http(false), https(true);
        QVERIFY(http.listen(QHostAddress::LocalHost));
        QVERIFY(https.listen(QHostAddress::LocalHost));
        http.answer = https.answer = [&](const QString& path, const QUrlQuery& query) {
            const QString good = apollo.answer(path, query);
            return !step.isEmpty() && apollo.steps.last() == step ? answer : good;
        };
        storePc();
        ComputerManager manager(StreamingPreferences::get());
        NvComputer* pc = manager.getComputers()[0];
        pc->activeAddress = NvAddress(QHostAddress(QHostAddress::LocalHost), http.serverPort());
        pc->activeHttpsPort = https.serverPort();
        pc->appVersion = "7.1.431.-1";
        QSignalSpy done(&manager, &ComputerManager::pairingCompleted);
        s_Messages.clear();
        const QtMessageHandler before = qInstallMessageHandler(capture);
        manager.pairHostWithOTP(pc, pin, passphrase);
        const bool finished = done.wait(15000);
        manager.findChild<QThreadPool*>()->waitForDone();
        qInstallMessageHandler(before);
        QVERIFY(finished);

        QCOMPARE(done[0][1].toString(), error);
        QCOMPARE(apollo.steps, steps);
        QCOMPARE(apollo.clientProved, steps.contains("clientpairingsecret"));
        QCOMPARE(pc->serverCert.isNull(), !error.isEmpty());
        QVERIFY(!s_Messages.join('\n').contains("open sesame"));
    }

    void againAfterAFailure_data()
    {
        QTest::addColumn<bool>("active");
        QTest::addColumn<QString>("error");
        QTest::newRow("mistyped") << true << "The PC didn't accept the PIN or passphrase. Get a new one-time password from Apollo and try again.";
        QTest::newRow("run out") << false << "No one-time password is active on the PC. Get a new one from Apollo and try again.";
    }

    // The PC keeps an attempt until it ends, and the next one would fail because of it
    void againAfterAFailure()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which pairing needs");
        }
        QFETCH(bool, active);
        OtpPc apollo;
        apollo.active = active;
        AnsweringPc http(false), https(true);
        QVERIFY(http.listen(QHostAddress::LocalHost) && https.listen(QHostAddress::LocalHost));
        http.answer = https.answer = [&](const QString& path, const QUrlQuery& query) { return apollo.answer(path, query); };
        storePc();
        ComputerManager manager(StreamingPreferences::get());
        NvComputer* pc = manager.getComputers()[0];
        pc->activeAddress = NvAddress(QHostAddress(QHostAddress::LocalHost), http.serverPort());
        pc->activeHttpsPort = https.serverPort();
        // Without its version, too
        pc->appVersion = QString();
        QSignalSpy done(&manager, &ComputerManager::pairingCompleted);
        manager.pairHostWithOTP(pc, active ? "4321" : "1234", "open sesame");
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 15000);
        QTEST(done[0][1].toString(), "error");
        apollo.active = true;
        manager.pairHostWithOTP(pc, "1234", "open sesame");
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 2, 15000);
        QCOMPARE(done[1][1].toString(), QString());
        QVERIFY(!pc->serverCert.isNull());
    }

    // The hash of the PC is there, but not its own challenge
    void shortChallengeWithAPin()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which pairing needs");
        }
        AnsweringPc http(false);
        QVERIFY(http.listen(QHostAddress::LocalHost));
        QStringList steps;
        http.answer = [&](const QString& path, const QUrlQuery& query) {
            steps += path == "/unpair" ? "unpair" : query.hasQueryItem("salt") ? "salt" : query.queryItems().last().first;
            return "<root status_code=\"200\"><paired>1</paired><plaincert>" + QString(IdentityManager::get()->getCertificate().toHex())
                   + "</plaincert><challengeresponse>" + QString("ab").repeated(32) + "</challengeresponse></root>";
        };
        storePc();
        ComputerManager manager(StreamingPreferences::get());
        NvComputer* pc = manager.getComputers()[0];
        pc->activeAddress = NvAddress(QHostAddress(QHostAddress::LocalHost), http.serverPort());
        pc->appVersion = "7.1.431.-1";
        QSignalSpy done(&manager, &ComputerManager::pairingCompleted);
        QTest::ignoreMessage(QtCriticalMsg, "The PC's answer to the challenge is too short");
        manager.pairHost(pc, "1234");
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done[0][1].toString(), QString("Pairing didn't work. Try again."));
        QCOMPARE(steps, (QStringList{"salt", "clientchallenge", "clientpairingsecret", "unpair"}));
    }

    void serverInfoAnswers_data()
    {
        QTest::addColumn<bool>("sameCertificate");
        QTest::addColumn<QString>("overHttps");
        // The status of the error, or -1 for none
        QTest::addColumn<int>("error");
        QTest::addColumn<bool>("asksAgain");
        const QString refused = "<root status_code=\"%1\" status_message=\"No\"/>";
        QTest::newRow("paired") << true << serverInfo(true, 1) << -1 << false;
        QTest::newRow("PC forgot this device") << true << refused.arg(401) << -1 << true;
        // Nothing proves who says that, so the PC stays off
        QTest::newRow("401, but paired over HTTP") << true << refused.arg(401) << 401 << true;
        QTest::newRow("other certificate") << false << serverInfo(true, 1) << -1 << true;
        QTest::newRow("real failure") << true << refused.arg(500) << 500 << false;
        QTest::newRow("not found") << true << QString() << int(QNetworkReply::ContentNotFoundError) << false;
    }

    // Only a 401 is asked again over HTTP, which says "not paired"
    void serverInfoAnswers()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here");
        }
        QFETCH(bool, sameCertificate);
        QFETCH(QString, overHttps);
        QFETCH(int, error);
        QFETCH(bool, asksAgain);
        AnsweringPc https(true), http(false);
        QVERIFY(https.listen(QHostAddress::LocalHost) && http.listen(QHostAddress::LocalHost));
        https.answer = [&](const QString&, const QUrlQuery&) { return overHttps; };
        http.answer = [&](const QString&, const QUrlQuery&) { return serverInfo(error == 401, https.serverPort()); };
        const QSslCertificate certificate(sameCertificate ? IdentityManager::get()->getCertificate() : QByteArray(OLD_CERTIFICATE));
        QVERIFY(!certificate.isNull());
        NvHTTP request(NvAddress(QHostAddress(QHostAddress::LocalHost), http.serverPort()), https.serverPort(), certificate);

        if (!sameCertificate) {
            int status = 0;
            try {
                request.openConnectionToString(request.m_BaseUrlHttps, "serverinfo", QString(), 5000, NvHTTP::NVLL_NONE);
            } catch (const GfeHttpResponseException& e) {
                status = e.getStatusCode();
            }
            QCOMPARE(status, 401);
            QCOMPARE(https.requests, 0);
        }
        if (error == 500) {
            QTest::ignoreMessage(QtWarningMsg, "Request failed: 500 \"No\"");
        }
        int got = -1;
        QString answer;
        try {
            answer = request.getServerInfo(NvHTTP::NVLL_NONE, true);
        } catch (const GfeHttpResponseException& e) {
            got = e.getStatusCode();
        } catch (const QtNetworkReplyException& e) {
            got = e.getError();
        }
        QCOMPARE(got, error);
        QCOMPARE(http.requests, int(asksAgain));
        if (error == -1) {
            QCOMPARE(NvHTTP::getXmlString(answer, "PairStatus"), QString(asksAgain ? "0" : "1"));
        }
    }

    // It was off for the app, and stayed so. Now it can be paired again, and one wrong answer passes.
    void certificateOfThePcChanged()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here");
        }
        AnsweringPc https(true), http(false);
        QVERIFY(https.listen(QHostAddress::LocalHost) && http.listen(QHostAddress::LocalHost));
        bool refuses = false;
        https.answer = [&](const QString& path, const QUrlQuery&) {
            if (path == "/pair") {
                return QString("<root status_code=\"200\"><paired>1</paired></root>");
            }
            if (path == "/applist") {
                return QString("<root status_code=\"200\"><App><AppTitle>Celeste</AppTitle><ID>1</ID></App></root>");
            }
            return refuses ? QString("<root status_code=\"401\"/>") : serverInfo(true, https.serverPort());
        };
        const QByteArray own = IdentityManager::get()->getCertificate();
        OtpPc apollo;
        apollo.passphrase = "";
        http.answer = [&](const QString& path, const QUrlQuery& query) {
            if (path == "/pair") {
                return apollo.answer(path, query);
            }
            return serverInfo(false, https.serverPort());
        };
        QSettings settings;
        settings.beginWriteArray("hosts");
        settings.setArrayIndex(0);
        settings.setValue("hostname", "Attic");
        settings.setValue("uuid", "a");
        settings.setValue("manualaddress", "127.0.0.1");
        settings.setValue("manualport", http.serverPort());
        settings.setValue("srvcert", QByteArray(OLD_CERTIFICATE));
        settings.endArray();
        settings.sync();

        StreamingPreferences::get()->enableMdns = false;
        ComputerManager manager(StreamingPreferences::get());
        ComputerModel computers;
        computers.initialize(&manager);
        const auto card = [&] { return computers.data(computers.index(0, 0), ComputerModel::CardStateRole).toInt(); };
        const auto certificate = [&] {
            NvComputer* pc = manager.getComputers()[0];
            const QReadLocker lock(&pc->lock);
            return pc->serverCert;
        };
        QTest::ignoreMessage(QtWarningMsg, "mDNS is disabled by user preference");
        manager.startPolling();
        QTRY_COMPARE(card(), int(ComputerModel::NotPaired));
        QCOMPARE(certificate(), QSslCertificate(OLD_CERTIFICATE));

        QSignalSpy done(&computers, &ComputerModel::pairingCompleted);
        computers.pairComputerWithOTP(0, "1234", "");
        QTRY_COMPARE(done.count(), 1);
        QVERIFY2(!done[0][1].value<QVariant>().isValid(), qPrintable(done[0][1].value<QVariant>().toString()));
        QCOMPARE(card(), int(ComputerModel::Online));
        QCOMPARE(certificate(), QSslCertificate(own));

        // The next polls ask with the new one
        int before = https.requests;
        QTRY_VERIFY_WITH_TIMEOUT(https.requests >= before + 2, 10000);
        QCOMPARE(card(), int(ComputerModel::Online));

        refuses = true;
        QTRY_COMPARE_WITH_TIMEOUT(card(), int(ComputerModel::NotPaired), 10000);
        QCOMPARE(certificate(), QSslCertificate(own));
        refuses = false;
        QTRY_COMPARE_WITH_TIMEOUT(card(), int(ComputerModel::Online), 10000);
        manager.stopPollingAsync();
        manager.findChild<QThreadPool*>()->waitForDone();
    }

    // The PC never answers while it waits for the PIN. NvHTTP gives up when the app says it closes.
    void closingWithPinsWaiting()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which pairing needs");
        }
        FalsePc falsePc(false);
        QVERIFY(falsePc.listen(QHostAddress::LocalHost));
        storePc();
        // Not by eight threads at once
        IdentityManager::get();
        QElapsedTimer timer;
        {
            ComputerManager manager(StreamingPreferences::get());
            NvComputer* pc = reach(manager, falsePc);
            for (int i = 0; i < 8; i++) {
                manager.pairHost(pc, "7Z4Q");
            }
            QTRY_COMPARE(falsePc.requests.size(), 8);
            for (int i = 0; i < 8; i++) {
                QTest::ignoreMessage(QtWarningMsg, QRegularExpression("^Aborting timed out request for "));
                QTest::ignoreMessage(QtWarningMsg, "\"pair\" request failed with error: QNetworkReply::OperationCanceledError");
                QTest::ignoreMessage(QtWarningMsg, "PendingPairingTask: Network error: 4");
            }
            timer.start();
            // As main() does it after app.exec()
            QVERIFY(QMetaObject::invokeMethod(qApp, "aboutToQuit", Qt::DirectConnection));
            QVERIFY(QThreadPool::globalInstance()->waitForDone(30000));
        }
        QVERIFY2(timer.elapsed() < 1000, QByteArray::number(timer.elapsed()));
    }

    // Must be the last one: from here on this program gives up every request without a time limit. One that
    // begins only now would wait for the PIN for ever, and keep the program running.
    void pairingWhileClosing()
    {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("Qt 5 has no SSL here, which pairing needs");
        }
        FalsePc falsePc(false);
        QVERIFY(falsePc.listen(QHostAddress::LocalHost));
        storePc();
        ComputerManager manager(StreamingPreferences::get());
        const auto close = [] { return QMetaObject::invokeMethod(qApp, "aboutToQuit", Qt::DirectConnection); };
        QVERIFY(close());
        // Or a failed test would never end
        const auto letGo = qScopeGuard(close);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("^Aborting timed out request for "));
        QTest::ignoreMessage(QtWarningMsg, "\"pair\" request failed with error: QNetworkReply::OperationCanceledError");
        QTest::ignoreMessage(QtWarningMsg, "PendingPairingTask: Network error: 4");
        QSignalSpy done(&manager, &ComputerManager::pairingCompleted);
        manager.pairHost(reach(manager, falsePc), "7Z4Q");
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 2000);

        // The end of a stream can still quit its game
        AnsweringPc http(false);
        QVERIFY(http.listen(QHostAddress::LocalHost));
        http.answer = [](const QString& path, const QUrlQuery&) { return path; };
        NvHTTP request(NvAddress(QHostAddress(QHostAddress::LocalHost), http.serverPort()), 1, QSslCertificate());
        QCOMPARE(request.openConnectionToString(request.m_BaseUrlHttp, "cancel", QString(), 5000, NvHTTP::NVLL_NONE), QString("/cancel"));
    }
};

int main(int argc, char* argv[])
{
    const IsolatedSettings isolated(argv[0], "tst_pairinglog");
    if (!isolated.isValid()) {
        return 1;
    }
    // SDL's dummy driver knows no real microphone
    qputenv("SDL_AUDIODRIVER", "dummy");
    SDL_SetMainReady();
    QCoreApplication app(argc, argv);
    TestPairingLog test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_pairinglog.moc"
