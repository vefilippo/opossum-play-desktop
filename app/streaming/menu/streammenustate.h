#pragma once

#include <QObject>
#include <QStringList>

// What the stream menu shows. It is the only thing StreamMenu.qml reads.
class StreamMenuState : public QObject
{
    Q_OBJECT
    // Shown in the header
    Q_PROPERTY(QString gameName READ gameName NOTIFY changed)
    Q_PROPERTY(QString pcName READ pcName NOTIFY changed)
    // Tiles
    Q_PROPERTY(Microphone microphone READ microphone NOTIFY changed)
    Q_PROPERTY(bool mouseForDesktop READ mouseForDesktop NOTIFY changed)   // absolute mouse mode
    Q_PROPERTY(bool fullScreen READ fullScreen NOTIFY changed)
    Q_PROPERTY(bool stats READ stats NOTIFY changed)
    // Expanded part
    Q_PROPERTY(Clipboard copyFromPc READ copyFromPc NOTIFY changed)
    Q_PROPERTY(Clipboard sendToPc READ sendToPc NOTIFY changed)
    Q_PROPERTY(QStringList commands READ commands NOTIFY changed)          // empty: section hidden
    Q_PROPERTY(bool isMac READ isMac CONSTANT)

public:
    enum Microphone { MicOn, MicMuted, MicOffInSettings, MicNotAccepted };  // not accepted: on in Settings, the PC took none
    enum Clipboard { ClipAllowed, ClipNotAllowed, ClipOffInSettings };
    Q_ENUM(Microphone)
    Q_ENUM(Clipboard)

    explicit StreamMenuState(QObject* parent = nullptr);

    QString gameName() const { return m_GameName; }
    QString pcName() const { return m_PcName; }
    Microphone microphone() const { return m_Microphone; }
    bool mouseForDesktop() const { return m_MouseForDesktop; }
    bool fullScreen() const { return m_FullScreen; }
    bool stats() const { return m_Stats; }
    Clipboard copyFromPc() const { return m_CopyFromPc; }
    Clipboard sendToPc() const { return m_SendToPc; }
    QStringList commands() const { return m_Commands; }
    bool isMac() const;

    // Setters are C++ only (Session); each emits changed() only when a value really changed.
    void setNames(const QString& game, const QString& pc);
    void setTiles(Microphone microphone, bool mouseForDesktop, bool fullScreen, bool stats);
    void setClipboard(Clipboard copyFromPc, Clipboard sendToPc);
    void setCommands(const QStringList& names);

signals:
    void changed();
    void actionChosen(const QString& action, int index); // index: command position, otherwise -1

private:
    QString m_GameName;
    QString m_PcName;
    Microphone m_Microphone = MicOffInSettings;
    bool m_MouseForDesktop = false;
    bool m_FullScreen = false;
    bool m_Stats = false;
    Clipboard m_CopyFromPc = ClipOffInSettings;
    Clipboard m_SendToPc = ClipOffInSettings;
    QStringList m_Commands;
};
