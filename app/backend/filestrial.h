#pragma once
// THROWAWAY: can a live Qt window work over the stream, while SDL runs the main thread?
#include <QElapsedTimer>
#include <QObject>
#include <QQuickView>
#include <QThread>
#include <atomic>

class FilesTrialTicker : public QThread
{
    Q_OBJECT
public:
    std::atomic<int> received{0}, frames{0};
    std::atomic<qint64> maxDelayMs{0};
    QElapsedTimer clock;
    void run() override;
signals:
    void tick(int percent, qint64 sentMs);
};

class FilesTrial : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int percent MEMBER m_Percent NOTIFY percentChanged)
public:
    explicit FilesTrial(QObject* parent = nullptr);
    ~FilesTrial() override;
    void open(int x, int y, int width, int height);
    QQuickView* view() const { return m_View; }
    FilesTrialTicker* ticker() { return &m_Ticker; }
    Q_INVOKABLE void note(const QString& what);
    Q_INVOKABLE void close();
signals:
    void percentChanged();
private:
    int m_Percent = 0;
    QQuickView* m_View = nullptr;
    FilesTrialTicker m_Ticker;
};
