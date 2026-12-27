#include "boxartmanager.h"
#include "../path.h"

#include <QCryptographicHash>
#include <QImageReader>
#include <QImageWriter>
#include <QRegularExpression>
#include <QSaveFile>

// 4 is a good balance between fast loading for large
// app grids and not crushing GFE with tons of requests
// and causing UI jank from constantly stalling to decode
// new images.
#define MAX_REQUESTS 4

BoxArtManager::BoxArtManager(QObject *parent) :
    QObject(parent),
    m_BoxArtDir(Path::getBoxArtCacheDir()),
    m_ThreadPool(this)
{
    m_ThreadPool.setMaxThreadCount(MAX_REQUESTS);
    if (!m_BoxArtDir.exists()) {
        m_BoxArtDir.mkpath(".");
    }
}

BoxArtManager::~BoxArtManager()
{
    // The pool would first run everything that waits
    m_ThreadPool.clear();
}

// The folder of a computer in the cache. The uuid is whatever the computer or a file says it is: anything
// that isn't surely the plain name of a folder, such as "../..", "C:" or "", is replaced by its hash. The
// "_" keeps that apart from a uuid that looks like a hash.
static QString folderName(const QString& computerUuid)
{
    static const QRegularExpression plainName("\\A[A-Za-z0-9-]{1,64}\\z");
    if (plainName.match(computerUuid).hasMatch()) {
        return computerUuid;
    }

    return "_" + QString::fromLatin1(QCryptographicHash::hash(computerUuid.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString
BoxArtManager::getFilePathForBoxArt(const QString& computerUuid, int appId)
{
    const QString folder = folderName(computerUuid);

    // Create the cache directory if it did not already exist
    if (!m_BoxArtDir.exists(folder)) {
        m_BoxArtDir.mkdir(folder);
    }

    return m_BoxArtDir.filePath(folder + "/" + QString::number(appId) + ".png");
}

class NetworkBoxArtLoadTask : public QObject, public QRunnable
{
    Q_OBJECT

public:
    // The caller holds the computer's lock. Everything is copied: the computer
    // can be deleted while this runs.
    NetworkBoxArtLoadTask(BoxArtManager* boxArtManager, const NvComputer* computer, int appId, const QString& cachePath)
        : m_ComputerUuid(computer->uuid),
          m_Address(computer->activeAddress),
          m_HttpsPort(computer->activeHttpsPort),
          m_ServerCert(computer->serverCert),
          m_AppId(appId),
          m_CachePath(cachePath),
          m_BoxArtManager(boxArtManager),
          m_Generation(boxArtManager->m_Generation)
    {
        connect(this, &NetworkBoxArtLoadTask::boxArtFetchCompleted,
                boxArtManager, &BoxArtManager::handleBoxArtLoadComplete);
    }

signals:
    void boxArtFetchCompleted(QString computerUuid, int appId, QUrl image);

private:
    void run()
    {
        m_BoxArtManager->requestStarts(m_Generation);
        QUrl image = loadBoxArtFromNetwork();
        if (image.isEmpty()) {
            // Give it another shot if it fails once
            image = loadBoxArtFromNetwork();
        }
        emit boxArtFetchCompleted(m_ComputerUuid, m_AppId, image);
        m_BoxArtManager->requestEnds(m_Generation);
    }

    QUrl loadBoxArtFromNetwork()
    {
        NvHTTP http(m_Address, m_HttpsPort, m_ServerCert);

        QImage image;
        try {
            image = http.getBoxArt(m_AppId);
        } catch (...) {}

        // Cache the box art on disk if it loaded. Two requests for the same game can overlap after
        // dropRequests(), so the file appears complete or not at all. If the computer was deleted its
        // folder is gone, and this fails.
        if (!image.isNull()) {
            QSaveFile file(m_CachePath);
            if ((file.open(QIODevice::WriteOnly) && image.save(&file, "PNG") && file.commit()) ||
                    QFileInfo(m_CachePath).size() > 0) {
                return QUrl::fromLocalFile(m_CachePath);
            }
        }

        return QUrl();
    }

    const QString m_ComputerUuid;
    const NvAddress m_Address;
    const uint16_t m_HttpsPort;
    const QSslCertificate m_ServerCert;
    const int m_AppId;
    const QString m_CachePath;
    // Waits for this task before it goes
    BoxArtManager* const m_BoxArtManager;
    const int m_Generation;
};

QUrl BoxArtManager::loadBoxArt(NvComputer* computer, const NvApp& app)
{
    // Try to open the cached file if it exists and contains data
    QFile cacheFile(getFilePathForBoxArt(computer->uuid, app.id));
    if (cacheFile.exists() && cacheFile.size() > 0) {
        return QUrl::fromLocalFile(cacheFile.fileName());
    }

    // If we get here, we need to fetch asynchronously.
    // Kick off a worker on our thread pool to do just that.
    const QPair<QString, int> request(computer->uuid, app.id);
    if (!m_Requests.contains(request)) {
        QReadLocker lock(&computer->lock);
        if (computer->state == NvComputer::CS_ONLINE && computer->pairState == NvComputer::PS_PAIRED &&
                !computer->activeAddress.isNull()) {
            m_Requests.insert(request);
            m_ThreadPool.start(new NetworkBoxArtLoadTask(this, computer, app.id, cacheFile.fileName()));
        }
    }

    // Return the placeholder then we can notify the caller
    // later when the real image is ready.
    return QUrl("qrc:/res/no_app_image.png");
}

void BoxArtManager::dropRequests()
{
    m_ThreadPool.clear();
    m_Requests.clear();

    // A computer that has just gone keeps its threads busy until the requests time out
    QMutexLocker lock(&m_RunningMutex);
    m_Generation++;
    m_OldRunning += m_Running;
    m_Running = 0;
    m_ThreadPool.setMaxThreadCount(MAX_REQUESTS + m_OldRunning);
}

void BoxArtManager::requestStarts(int generation)
{
    QMutexLocker lock(&m_RunningMutex);
    if (generation == m_Generation) {
        m_Running++;
    }
    else {
        m_OldRunning++;
        m_ThreadPool.setMaxThreadCount(MAX_REQUESTS + m_OldRunning);
    }
}

void BoxArtManager::requestEnds(int generation)
{
    // Before the thread looks for its next request, so that it gives its place back
    QMutexLocker lock(&m_RunningMutex);
    if (generation == m_Generation) {
        m_Running--;
    }
    else {
        m_OldRunning--;
        m_ThreadPool.setMaxThreadCount(MAX_REQUESTS + m_OldRunning);
    }
}

void BoxArtManager::deleteBoxArt(NvComputer* computer)
{
    QDir dir(Path::getBoxArtCacheDir());

    // Delete everything in this computer's box art directory
    if (dir.cd(folderName(computer->uuid))) {
        dir.removeRecursively();
    }
}

void BoxArtManager::handleBoxArtLoadComplete(QString computerUuid, int appId, QUrl image)
{
    m_Requests.remove(qMakePair(computerUuid, appId));

    if (!image.isEmpty()) {
        emit boxArtLoadComplete(computerUuid, appId, image);
    }
}

#include "boxartmanager.moc"
