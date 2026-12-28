#pragma once

#include <QObject>
#include <QQuickView>
#include <QRect>
#include <QUrl>

#include <memory>

#include "SDL_compat.h"

// The menu shown over the stream: a window of its own, placed on top of SDL's.
// The root item of the QML file has availableWidth, availableHeight, reset() and closeRequested().
class StreamMenuWindow : public QObject
{
    Q_OBJECT

public:
    // The context object is "menuState" in QML, and its actionChosen(QString, int) is passed on
    StreamMenuWindow(const QUrl& qml, QObject* context, QObject* parent = nullptr);
    ~StreamMenuWindow() override;

    // The stream is given as SDL reports it, with the number of those units in one of Qt's logical ones.
    // On Windows: SDL's pixels and the scale of the stream's screen (1.25 at 125 %).
    // On macOS: SDL's coordinates, which are points already, and 1.
    // A scale of 0 or less counts as 1.
    void open(const QRect& streamPixels, qreal scale);
    bool isOpen() const;

    // One level back, as Escape does. For the shortcut or controller combination when it
    // arrives through SDL. Ignored while the menu is closed.
    void goBack();

    // Keeps the menu in place when the stream window moves or changes size
    void setStream(const QRect& streamPixels, qreal scale);

    // Works even when another window has the keyboard. Ignored while the menu is closed.
    void handleControllerButton(const SDL_ControllerButtonEvent& event);

    // Brings the open menu to the front and gives it the keyboard
    void activate();

    QQuickView* view() const;

    // The same rectangle in Qt's logical units. The screens, each given as its rectangle in pixels, only
    // say which corner it is measured from.
    static QRect toLogical(const QRect& pixels, qreal scale, const QList<QRect>& screens);

public slots:
    void close();

signals:
    void actionChosen(const QString& action, int index);
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void place();

private:
    void sendKey(QEvent::Type type, Qt::Key key);

    std::unique_ptr<QQuickView> m_view;
    QRect m_stream; // in Qt's logical units
    bool m_shortcutPressed = false; // pressed here, and not let go yet
};
