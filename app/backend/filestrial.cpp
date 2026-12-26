#include "filestrial.h"
#include <QQmlContext>
#include <QQuickItem>
#include <QtDebug>

void FilesTrialTicker::run()
{
    clock.start();
    int sent = 0;
    while (!isInterruptionRequested()) {
        emit tick((sent / 4) % 101, clock.elapsed());
        msleep(50);
        // Reported from this thread, so a stuck main thread still shows up
        if (++sent % 100 == 0) {
            qInfo("FILES-TRIAL sent=100 received=%d maxDelayMs=%lld frames=%d",
                  received.exchange(0), maxDelayMs.exchange(0), frames.exchange(0));
        }
    }
}

FilesTrial::FilesTrial(QObject* parent) : QObject(parent)
{
    connect(&m_Ticker, &FilesTrialTicker::tick, this, [this](int percent, qint64 sentMs) {
        qint64 delay = m_Ticker.clock.elapsed() - sentMs;
        if (delay > m_Ticker.maxDelayMs) m_Ticker.maxDelayMs = delay;
        m_Ticker.received++;
        m_Percent = percent;
        emit percentChanged();
    }, Qt::QueuedConnection);
}

FilesTrial::~FilesTrial()
{
    m_Ticker.requestInterruption();
    m_Ticker.wait();
    delete m_View;
}

void FilesTrial::open(int x, int y, int width, int height)
{
    if (!m_View) {
        m_View = new QQuickView();
        m_View->setResizeMode(QQuickView::SizeRootObjectToView);
        m_View->setFlags(Qt::Window | Qt::WindowStaysOnTopHint);
        m_View->setTitle("Files (trial)");
        m_View->setMinimumSize(QSize(560, 380));
        m_View->rootContext()->setContextProperty("filesTrial", this);
        m_View->setSource(QUrl("qrc:/gui/FilesTrial.qml"));
        for (const auto& e : m_View->errors()) qWarning() << "FILES-TRIAL" << e.toString();
        connect(m_View, &QQuickWindow::frameSwapped, this, [this] { m_Ticker.frames++; }, Qt::DirectConnection);
        connect(m_View, &QWindow::activeChanged, this, [this] { note(m_View->isActive() ? "active" : "inactive"); });
    }
    m_View->setGeometry(x + (width - 800) / 2, y + (height - 560) / 2, 800, 560);
    m_View->show();
    m_View->raise();
    m_View->requestActivate();
    if (!m_Ticker.isRunning()) m_Ticker.start();
    note("opened");
}

void FilesTrial::note(const QString& what)
{
    qInfo("FILES-TRIAL %s", qPrintable(what));
}

void FilesTrial::close()
{
    note("closed");
    m_View->hide();
}
