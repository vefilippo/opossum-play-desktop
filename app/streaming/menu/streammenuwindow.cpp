#include "streammenuwindow.h"

#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQmlContext>
#include <QQuickItem>
#include <QScreen>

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

StreamMenuWindow::StreamMenuWindow(const QUrl& qml, QObject* context, QObject* parent)
    : QObject(parent)
    , m_view(new MenuView())
{
    m_view->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->setResizeMode(QQuickView::SizeViewToRootObject);
    m_view->rootContext()->setContextProperty("menuState", context);
    m_view->setSource(qml);
    m_view->installEventFilter(this);
    // Also reached when the system closes the window. The native window is still there.
    connect(m_view.get(), &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible) {
            emit closed();
        }
    });

    connect(context, SIGNAL(actionChosen(QString,int)), this, SIGNAL(actionChosen(QString,int)));

    QQuickItem* root = m_view->rootObject();
    if (root == nullptr) {
        qWarning() << "The stream menu failed to load:" << m_view->errors();
        return;
    }

    root->installEventFilter(this);
    connect(root, SIGNAL(closeRequested()), this, SLOT(close()));
    connect(root, SIGNAL(widthChanged()), this, SLOT(place()));
    connect(root, SIGNAL(heightChanged()), this, SLOT(place()));
}

StreamMenuWindow::~StreamMenuWindow()
{
    // Destroying a visible window hides it, which must not call back into this half-destroyed object
    m_view->disconnect(this);
}

void StreamMenuWindow::open(const QRect& streamPixels, qreal scale)
{
    if (m_view->rootObject() == nullptr) {
        return;
    }

    QMetaObject::invokeMethod(m_view->rootObject(), "reset");
    m_shortcutPressed = false;
    setStream(streamPixels, scale);

    // The native window is gone if the system closed it, so this is needed at every opening
    m_view->create();
#ifdef Q_OS_MACOS
    macFloatOverFullScreen(m_view.get());
#endif
    m_view->show();
    activate();
}

void StreamMenuWindow::activate()
{
    if (!isOpen()) {
        return;
    }

    m_view->raise();
    // Only the tests' quiet windows take no focus, and Qt warns when one is asked to
    if (!(m_view->flags() & Qt::WindowDoesNotAcceptFocus)) {
        m_view->requestActivate();
    }
}

void StreamMenuWindow::close()
{
    m_view->hide();
}

void StreamMenuWindow::goBack()
{
    if (isOpen()) {
        sendKey(QEvent::KeyPress, Qt::Key_Escape);
        sendKey(QEvent::KeyRelease, Qt::Key_Escape);
    }
}

bool StreamMenuWindow::isOpen() const
{
    return m_view->isVisible();
}

void StreamMenuWindow::setStream(const QRect& streamPixels, qreal scale)
{
    QList<QRect> screens;
    const QList<QScreen*> qtScreens = QGuiApplication::screens();
    for (const QScreen* screen : qtScreens) {
        const QRect geometry = screen->geometry();
        screens.append(QRect(geometry.topLeft(), geometry.size() * screen->devicePixelRatio()));
    }
    m_stream = toLogical(streamPixels, scale, screens);

    if (QQuickItem* root = m_view->rootObject()) {
        root->setProperty("availableWidth", qMax(1, m_stream.width() - 2 * k_Margin));
        root->setProperty("availableHeight", qMax(1, m_stream.height() - 2 * k_Margin));
        place();
    }
}

// Qt keeps each screen's corner where the system has it, and scales the distances from that corner
QRect StreamMenuWindow::toLogical(const QRect& pixels, qreal scale, const QList<QRect>& screens)
{
    if (scale <= 0) {
        scale = 1;
    }

    QPoint corner;
    for (const QRect& screen : screens) {
        if (screen.contains(pixels.center())) {
            corner = screen.topLeft();
            break;
        }
    }
    return QRect(corner + (pixels.topLeft() - corner) / scale, pixels.size() / scale);
}

// The bottom edge stays where it is, so a taller menu grows upwards
void StreamMenuWindow::place()
{
    const QSize size = m_view->rootObject()->size().toSize();
    m_view->setGeometry(m_stream.x() + (m_stream.width() - size.width()) / 2,
                        m_stream.y() + m_stream.height() - k_Margin - size.height(),
                        size.width(), size.height());
}

void StreamMenuWindow::handleControllerButton(const SDL_ControllerButtonEvent& event)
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

    sendKey(event.type == SDL_CONTROLLERBUTTONDOWN ? QEvent::KeyPress : QEvent::KeyRelease, key);
}

// Sent to the root item because a window without the keyboard focus drops its key events
void StreamMenuWindow::sendKey(QEvent::Type type, Qt::Key key)
{
    QKeyEvent event(type, key, Qt::NoModifier);
    QCoreApplication::sendEvent(m_view->rootObject(), &event);
}

QQuickView* StreamMenuWindow::view() const
{
    return m_view.get();
}

// Watches the view for the system closing it, and the root item for the shortcut
bool StreamMenuWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_view.get()) {
        if (event->type() == QEvent::Close) {
            // Only hide it. The menu is the app's only visible Qt window during a stream, and Qt quits the app
            // when the last one is closed.
            event->ignore();
            close();
            return true;
        }
    }
    // Like every other button of the menu, the shortcut acts when it is let go
    else if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        const QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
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
