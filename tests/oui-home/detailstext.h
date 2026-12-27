#pragma once

#include <QCoreApplication>

#include "backend/serverpermissions.h"

// The longest details of a PC: every section, permission and command. tst_models checks that this is what the
// app's ComputerModel says of such a PC, tst_texts shows it in the dialog.
namespace DetailsText {

constexpr const char* Ipv6 = "[2001:db8:85a3:8d3:1319:8a2e:370:7348]:47989";
constexpr const char* Uuid = "8C1E5F0A-3B7D-4E29-9A64-D0F2B7C813E5";
// Some allowed, some not
constexpr quint32 Permissions = ServerPermissions::CONTROLLER_INPUT | ServerPermissions::MOUSE_INPUT | ServerPermissions::CLIPBOARD_READ
                                | ServerPermissions::LIST_APPS;
inline QStringList commands() { return {"Restart Steam", "Turn off the living-room lights", "Switch to the TV", "Sleep after the game"}; }

inline QString details(const QString& name)
{
    const auto tr = [](const char* english) { return QCoreApplication::translate("ComputerModel", english); };
    const QStringList lines = {
        tr("═══ COMPUTER INFORMATION ═══"),
        tr("Name: %1").arg(name),
        tr("Status: %1").arg(tr("Online")),
        tr("Pair State: %1").arg(tr("Paired")),
        tr("Running Game: %1").arg("1093255277"),
        "",
        tr("═══ NETWORK INFORMATION ═══"),
        tr("Active Address: %1").arg("192.0.2.120:47989"),
        tr("Local Address: %1").arg("192.0.2.120:47989"),
        tr("Remote Address: %1").arg("203.0.113.120:47989"),
        tr("IPv6 Address: %1").arg(Ipv6),
        tr("Manual Address: %1").arg("gaming-pc.example.net:47989"),
        tr("HTTPS Port: %1").arg("47984"),
        "",
        tr("═══ SYSTEM INFORMATION ═══"),
        tr("UUID: %1").arg(Uuid),
        tr("MAC Address: %1").arg("01:02:03:04:05:fe"),
        "",
        tr("═══ SERVER CAPABILITIES ═══"),
        ServerPermissions::getDetailedPermissions(Permissions),
        "",
        tr("═══ SERVER COMMANDS ═══"),
        tr("Available Commands: %1").arg(commands().join(", "))};
    return lines.join('\n');
}

}
