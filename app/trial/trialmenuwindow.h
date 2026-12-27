#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QQuickView>
#include <QRect>

#include <memory>

#include "SDL_compat.h"

// The menu shown over the stream: a window of its own, placed on top of SDL's.
// THROWAWAY: part of the Opossum Play trial.
class TrialMenuWindow : public QObject
{
    Q_OBJECT

public:
    explicit TrialMenuWindow(QObject* parent = nullptr);
    ~TrialMenuWindow() override;

    // One row, with Microphone focused. The rectangle here and in setStreamRect() is in Qt's logical
    // coordinates: on Windows they match SDL's only at 100 % display scaling.
    void open(const QRect& stream);
    bool isOpen() const;

    // One level back: from expanded to one row, from one row to closed.
    // For the shortcut or controller combination when it arrives through SDL.
    void goBack();

    // Keeps the menu in place when the stream window moves or changes size
    void setStreamRect(const QRect& stream);

    // Works even when another window has the keyboard. Ignored while the menu is closed.
    void handleControllerButton(const SDL_ControllerButtonEvent& event);

    QQuickView* view() const;

    // Longest time from a key press to the next drawn frame since the menu was opened, -1 if none was measured
    qint64 worstFocusMs() const;

public slots:
    void close();

signals:
    void actionChosen(const QString& action);
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void place();
    void onActiveChanged();

private:
    void onVisibleChanged(bool visible);
    void onFrameSwapped();

    std::unique_ptr<QQuickView> m_view;
    QRect m_stream;
    QElapsedTimer m_sinceKeyPress; // valid while a key press waits for its frame
    qint64 m_worstFocusMs = -1;
    QElapsedTimer m_sinceOpen; // valid while an opening waits for its first frame
    bool m_active = false; // as last logged
    bool m_shortcutPressed = false; // pressed here, and not let go yet
};
