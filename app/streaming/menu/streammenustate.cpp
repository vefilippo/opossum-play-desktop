#include "streammenustate.h"

StreamMenuState::StreamMenuState(QObject* parent)
    : QObject(parent)
{
}

bool StreamMenuState::isMac() const
{
#ifdef Q_OS_DARWIN
    return true;
#else
    return false;
#endif
}

void StreamMenuState::setNames(const QString& game, const QString& pc)
{
    if (game == m_GameName && pc == m_PcName) {
        return;
    }
    m_GameName = game;
    m_PcName = pc;
    emit changed();
}

void StreamMenuState::setTiles(Microphone microphone, bool mouseForDesktop, bool fullScreen, bool stats)
{
    if (microphone == m_Microphone && mouseForDesktop == m_MouseForDesktop &&
            fullScreen == m_FullScreen && stats == m_Stats) {
        return;
    }
    m_Microphone = microphone;
    m_MouseForDesktop = mouseForDesktop;
    m_FullScreen = fullScreen;
    m_Stats = stats;
    emit changed();
}

void StreamMenuState::setClipboard(Clipboard copyFromPc, Clipboard sendToPc)
{
    if (copyFromPc == m_CopyFromPc && sendToPc == m_SendToPc) {
        return;
    }
    m_CopyFromPc = copyFromPc;
    m_SendToPc = sendToPc;
    emit changed();
}

void StreamMenuState::setCommands(const QStringList& names)
{
    if (names == m_Commands) {
        return;
    }
    m_Commands = names;
    emit changed();
}
