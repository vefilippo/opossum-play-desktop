#pragma once

#include <QCoreApplication>
#include <QFile>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QProcess>
#include <QScreen>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#pragma comment(lib, "user32")
#endif

// Test windows that nobody sees: real ones, so that the GPU draws them, but left of every screen,
// without a taskbar button and never active. The keyboard and the mouse stay with whoever uses the
// computer, and can't disturb the tests. The window is told that it has the focus.
// Qt still gives it a screen, with that screen's device pixel ratio.
// Needs "QT += testlib".

inline bool isOutOfSight(const QWindow* window)
{
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (const QScreen* screen : screens) {
        if (screen->geometry().intersects(window->frameGeometry())) {
            return false;
        }
    }
    return true;
}

// What the windows of a real desktop can't be used for, such as really switching between programs, or
// the clipboard: the running test function, again, in another process without any screen. True in that
// process, which goes on with the test. False in this one, which returns: the result is known.
//     if (!isWithoutScreen("app/res/fonts"))
//         return;
inline bool isWithoutScreen(const QString& fonts)
{
    if (QGuiApplication::platformName() == "offscreen") {
        return true;
    }
    [&] {
        QString test = QTest::currentTestFunction();
        if (QTest::currentDataTag()) {
            test += QString(":") + QTest::currentDataTag();
        }
        const QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_QPA_PLATFORM", "offscreen");
        environment.insert("QT_QUICK_BACKEND", "software");
        // It complains when there are no fonts beside Qt
        environment.insert("QT_QPA_FONTDIR", fonts);
        QProcess other;
        other.setProcessEnvironment(environment);
        other.start(QCoreApplication::applicationFilePath(), {test, "-o", folder.filePath("log.txt") + ",txt"});
        QVERIFY(other.waitForFinished(60000));
        QFile log(folder.filePath("log.txt"));
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QByteArray output = log.readAll();
        QVERIFY2(other.exitStatus() == QProcess::NormalExit && other.exitCode() == 0, output);
        // Not that it ran nothing
        QVERIFY2(output.contains(QByteArray("::") + QTest::currentTestFunction() + "("), output);
    }();
    return false;
}

// Only without a screen: another program becomes the active one, and later this one again
class OtherProgram
{
public:
    explicit OtherProgram(QWindow* window) : m_Window(window)
    {
        window->setFlag(Qt::WindowDoesNotAcceptFocus, false);
        m_Other.setGeometry(0, 0, 50, 50);
        m_Other.show();
        m_Other.requestActivate();
    }

    bool isActive() const { return QTest::qWaitFor([&] { return QGuiApplication::focusWindow() == &m_Other; }); }

    bool goBack()
    {
        m_Window->requestActivate();
        return QTest::qWaitFor([&] { return QGuiApplication::focusWindow() == m_Window; });
    }

private:
    QWindow* m_Window;
    QWindow m_Other;
};

inline bool showQuietly(QWindow* window)
{
    QPoint corner = QGuiApplication::primaryScreen()->geometry().topLeft();
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (const QScreen* screen : screens) {
        if (screen->geometry().left() < corner.x()) {
            corner = screen->geometry().topLeft();
        }
    }
    // Far enough for a test that makes the window larger
    window->setPosition(corner - QPoint(window->width() + 3000, 0));
    // Windows asks only windows on a screen to paint, and Qt draws nothing before that, unless the
    // window is a layered one: WindowTransparentForInput makes it one
    window->setFlags(window->flags() | Qt::Tool | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
    // What QWidget's WA_ShowWithoutActivating sets
    window->setProperty("_q_showWithoutActivating", true);
    window->create();
#ifdef Q_OS_WIN
    // Else Windows can activate the window when the active one closes: WindowDoesNotAcceptFocus
    // doesn't set this
    const HWND handle = reinterpret_cast<HWND>(window->winId());
    SetWindowLongPtr(handle, GWL_EXSTYLE, GetWindowLongPtr(handle, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
#endif
    window->show();
    if (!QTest::qWaitForWindowExposed(window) || !isOutOfSight(window)) {
        return false;
    }
    QFocusEvent focusIn(QEvent::FocusIn, Qt::OtherFocusReason);
    QCoreApplication::sendEvent(window, &focusIn);
    return true;
}
