#include "trialmenuwindow.h"

#include <QCoreApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QQuickItem>

#ifdef Q_OS_MACOS
#include "macfloat.h"
#endif

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// Space kept between the menu and the edges of the stream
static const int k_Margin = 24;

#ifdef Q_OS_WIN
// Qt takes the first repeat of a key for a new press if the key went down in another window. A key held from
// before the menu opened, like the shortcut's, would then act when let go. Only the arrows need repeats.
class MenuView : public QQuickView
{
protected:
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override
#else
    bool nativeEvent(const QByteArray& eventType, void* message, long* result) override
#endif
    {
        const MSG* msg = static_cast<const MSG*>(message);
        const LPARAM wasDown = 0x40000000;
        if ((msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN) && (msg->lParam & wasDown) != 0
                && (msg->wParam < VK_LEFT || msg->wParam > VK_DOWN)) {
            *result = 0;
            return true;
        }
        return QQuickView::nativeEvent(eventType, message, result);
    }
};
#else
using MenuView = QQuickView;
#endif

// Ctrl+Alt+Shift+Backslash, found like SdlInputHandler does: by the symbol, or by the key in the place where
// a US keyboard has the backslash. Shift turns the backslash into a bar.
static bool isShortcutKey(const QKeyEvent* event)
{
    if (event->key() == Qt::Key_Backslash || event->key() == Qt::Key_Bar) {
        return true;
    }
#if defined(Q_OS_WIN)
    return event->nativeScanCode() == 0x2B;
#elif defined(Q_OS_MACOS)
    return event->nativeVirtualKey() == 0x2A; // kVK_ANSI_Backslash
#else
    return false;
#endif
}

static bool hasShortcutModifiers(const QKeyEvent* event)
{
    Qt::KeyboardModifier control = Qt::ControlModifier;
#ifdef Q_OS_MACOS
    // Qt calls the Command key Control, and the Control key Meta, unless told otherwise
    if (!QCoreApplication::testAttribute(Qt::AA_MacDontSwapCtrlAndMeta)) {
        control = Qt::MetaModifier;
    }
#endif
    const Qt::KeyboardModifiers wanted = control | Qt::AltModifier | Qt::ShiftModifier;
    return (event->modifiers() & wanted) == wanted;
}

TrialMenuWindow::TrialMenuWindow(QObject* parent)
    : QObject(parent)
    , m_view(new MenuView())
{
    m_view->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->setResizeMode(QQuickView::SizeViewToRootObject);
    m_view->setSource(QUrl("qrc:/trial/TrialMenu.qml"));
    m_view->installEventFilter(this);

    connect(m_view.get(), &QWindow::visibleChanged, this, &TrialMenuWindow::onVisibleChanged);
    connect(m_view.get(), &QQuickWindow::frameSwapped, this, &TrialMenuWindow::onFrameSwapped);
    connect(m_view.get(), &QWindow::activeChanged, this, &TrialMenuWindow::onActiveChanged);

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

    m_sinceOpen.start();
    QMetaObject::invokeMethod(m_view->rootObject(), "reset");
    m_worstFocusMs = -1;
    m_sinceKeyPress.invalidate();
    m_shortcutPressed = false;
    setStreamRect(stream);

    // The native window is gone if the system closed it, so this is needed at every opening
    m_view->create();
#ifdef Q_OS_MACOS
    macFloatOverFullScreen(m_view.get());
#endif

    qInfo("OP-TRIAL menu open");
    qInfo("OP-TRIAL menu stream %dx%d menu %dx%d dpr %g", m_stream.width(), m_stream.height(),
          m_view->width(), m_view->height(), m_view->devicePixelRatio());
    m_view->show();
    m_view->raise();
    m_view->requestActivate();
}

void TrialMenuWindow::close()
{
    m_view->hide();
}

void TrialMenuWindow::goBack()
{
    if (isOpen()) {
        QMetaObject::invokeMethod(m_view->rootObject(), "back");
    }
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

// Watches the view for the system closing it, and the root item for the key presses of both the keyboard
// and the controller
bool TrialMenuWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_view.get()) {
        if (event->type() == QEvent::Close) {
            // Only hide it. The menu is the app's only visible Qt window during a stream, and Qt quits the app
            // when the last one is closed.
            event->ignore();
            close();
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

    if (event->type() == QEvent::KeyPress && !m_sinceKeyPress.isValid()) {
        m_sinceKeyPress.start();
        // A press that changes nothing must still get its frame, or it would be timed until a later one
        m_view->update();
    }

    // Like every other button of the menu, the shortcut acts when it is let go
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (isShortcutKey(keyEvent) && !keyEvent->isAutoRepeat()) {
            if (event->type() == QEvent::KeyPress) {
                m_shortcutPressed = hasShortcutModifiers(keyEvent);
            } else if (m_shortcutPressed) {
                m_shortcutPressed = false;
                goBack();
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

void TrialMenuWindow::onFrameSwapped()
{
    if (m_sinceOpen.isValid()) {
        qInfo("OP-TRIAL menu first frame ms %lld", static_cast<long long>(m_sinceOpen.elapsed()));
        m_sinceOpen.invalidate();
    }
    if (m_sinceKeyPress.isValid()) {
        m_worstFocusMs = qMax(m_worstFocusMs, m_sinceKeyPress.elapsed());
        m_sinceKeyPress.invalidate();
    }
}

void TrialMenuWindow::onActiveChanged()
{
    // Closing takes the keyboard away too, which says nothing about the menu while open
    if (isOpen() && m_view->isActive() != m_active) {
        m_active = m_view->isActive();
        qInfo("OP-TRIAL menu active %d", m_active ? 1 : 0);
    }
}

// Also reached when the system closes the window, for example with Alt+F4. The native window is still there.
void TrialMenuWindow::onVisibleChanged(bool visible)
{
    if (visible) {
        return;
    }

    m_active = false;
    if (m_sinceOpen.isValid()) {
        qInfo("OP-TRIAL menu closed without a frame");
        m_sinceOpen.invalidate();
    }
    qInfo("OP-TRIAL menu closed");
    if (m_worstFocusMs >= 0) {
        qInfo("OP-TRIAL worst focus ms %lld", static_cast<long long>(m_worstFocusMs));
    }
    emit closed();
}
