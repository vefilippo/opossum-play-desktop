#pragma once

#include "computermanager.h"
#include <QDir>
#include <QImage>
#include <QMutex>
#include <QSet>
#include <QThreadPool>
#include <QRunnable>

class BoxArtManager : public QObject
{
    Q_OBJECT

    friend class NetworkBoxArtLoadTask;

public:
    explicit BoxArtManager(QObject *parent = nullptr);

    ~BoxArtManager();

    // The cached picture or the placeholder. Without a cached one it also asks the computer, if that is
    // online and paired; boxArtLoadComplete() follows when a picture came. Keeps no pointer to computer.
    QUrl
    loadBoxArt(NvComputer* computer, const NvApp& app);

    // Drops the requests that haven't started, and lets the next ones start without waiting for those
    // that have. For when another computer is shown.
    void
    dropRequests();

    static
    void
    deleteBoxArt(NvComputer* computer);

signals:
    void
    boxArtLoadComplete(QString computerUuid, int appId, QUrl image);

private slots:
    void
    handleBoxArtLoadComplete(QString computerUuid, int appId, QUrl image);

private:
    // On the threads of m_ThreadPool. generation: m_Generation when the request was made.
    void
    requestStarts(int generation);

    void
    requestEnds(int generation);

    QString
    getFilePathForBoxArt(const QString& computerUuid, int appId);

    QDir m_BoxArtDir;
    // What is being asked for: computer and app
    QSet<QPair<QString, int>> m_Requests;
    // dropRequests() starts a new generation. The running requests of older ones have extra threads.
    QMutex m_RunningMutex;
    int m_Generation = 0;
    int m_Running = 0;
    int m_OldRunning = 0;
    // Last: when it goes it waits for its threads, which use the above
    QThreadPool m_ThreadPool;
};
