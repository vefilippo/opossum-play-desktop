#include "trialmenuwindow.h"

#include <QCoreApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QQuickItem>

#ifdef Q_OS_MACOS
#include "macfloat.h"
#endif

// Space kept between the menu and the edges of the stream
static const int k_Margin = 24;

TrialMenuWindow::TrialMenuWindow(QObject* parent)
    : QObject(parent)
    , m_view(new QQuickView())
{
    m_view->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->setResizeMode(QQuickView::SizeViewToRootObject);
    m_view->setSource(QUrl("qrc:/trial/TrialMenu.qml"));

    connect(m_view.get(), &QWindow::visibleChanged, this, &TrialMenuWindow::onVisibleChanged);
    connect(m_view.get(), &QQuickWindow::frameSwapped, this, &TrialMenuWindow::onFrameSwapped);

    QQuickItem* root = m_view->rootObject();
    if (root == nullptr) {
        qWarning() << "OP-TRIAL menu failed to load:" << m_view->errors();
        return;
    }

    root->installEventFilter(this);
    connect(root, SIGNAL(actionChosen(QString)), this, SIGNAL(actionChosen(QString)));
    connect(root, SIGNAL(closeRequested()), this, SLOT(close()));
    connect(root, SIGNAL(widthChanged()), this, SLOT(place()));
    connect(root, SIGNAL(heightChanged()), this, SLOT(place()));
}

TrialMenuWindow::~TrialMenuWindow()
{
    // Destroying a visible window hides it, which must not call back into this half-destroyed object
    m_view->disconnect(this);
}

void TrialMenuWindow::open(const QRect& stream)
{
    if (m_view->rootObject() == nullptr) {
        return;
    }

    QMetaObject::invokeMethod(m_view->rootObject(), "reset");
    m_worstFocusMs = -1;
    m_sinceKeyPress.invalidate();
    setStreamRect(stream);

    // The native window is gone if the system closed it, so this is needed at every opening
    m_view->create();
#ifdef Q_OS_MACOS
    macFloatOverFullScreen(m_view.get());
#endif

    qInfo("OP-TRIAL menu open");
    m_view->show();
    m_view->raise();
    m_view->requestActivate();
}

void TrialMenuWindow::close()
{
    m_view->hide();
}

bool TrialMenuWindow::isOpen() const
{
    return m_view->isVisible();
}

void TrialMenuWindow::setStreamRect(const QRect& stream)
{
    m_stream = stream;

    if (QQuickItem* root = m_view->rootObject()) {
        root->setProperty("availableWidth", qMax(1, stream.width() - 2 * k_Margin));
        root->setProperty("availableHeight", qMax(1, stream.height() - 2 * k_Margin));
        place();
    }
}

// The bottom edge stays where it is, so a taller menu grows upwards
void TrialMenuWindow::place()
{
    QSize size = m_view->rootObject()->size().toSize();
    m_view->setGeometry(m_stream.x() + (m_stream.width() - size.width()) / 2,
                        m_stream.y() + m_stream.height() - k_Margin - size.height(),
                        size.width(), size.height());
}

void TrialMenuWindow::handleControllerButton(const SDL_ControllerButtonEvent& event)
{
    if (!isOpen()) {
        return;
    }

    // Same keys as SdlGamepadKeyNavigation. The other buttons do nothing here:
    // some of them are still held from the shortcut that opened the menu.
    Qt::Key key;
    switch (event.button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        key = Qt::Key_Up;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        key = Qt::Key_Down;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        key = Qt::Key_Left;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        key = Qt::Key_Right;
        break;
    case SDL_CONTROLLER_BUTTON_A:
        key = Qt::Key_Return;
        break;
    case SDL_CONTROLLER_BUTTON_B:
        key = Qt::Key_Escape;
        break;
    default:
        return;
    }

    // Sent to the root item because a window without the keyboard focus drops its key events
    QKeyEvent keyEvent(event.type == SDL_CONTROLLERBUTTONDOWN ? QEvent::KeyPress : QEvent::KeyRelease,
                       key, Qt::NoModifier);
    QCoreApplication::sendEvent(m_view->rootObject(), &keyEvent);
}

QQuickView* TrialMenuWindow::view() const
{
    return m_view.get();
}

qint64 TrialMenuWindow::worstFocusMs() const
{
    return m_worstFocusMs;
}

// Sees the key presses of both the keyboard and the controller
bool TrialMenuWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress && !m_sinceKeyPress.isValid()) {
        m_sinceKeyPress.start();
        // A press that changes nothing must still get its frame, or it would be timed until a later one
        m_view->update();
    }
    return QObject::eventFilter(watched, event);
}

void TrialMenuWindow::onFrameSwapped()
{
    if (m_sinceKeyPress.isValid()) {
        m_worstFocusMs = qMax(m_worstFocusMs, m_sinceKeyPress.elapsed());
        m_sinceKeyPress.invalidate();
    }
}

// Also reached when the system closes the window, for example with Alt+F4
void TrialMenuWindow::onVisibleChanged(bool visible)
{
    if (visible) {
        return;
    }

    qInfo("OP-TRIAL menu closed");
    if (m_worstFocusMs >= 0) {
        qInfo("OP-TRIAL worst focus ms %lld", static_cast<long long>(m_worstFocusMs));
    }
    emit closed();
}
