#pragma once

#include <QCoreApplication>

#include "backend/serverpermissions.h"

// The longest details of a PC: every section, permission and command. tst_models checks that this is what the
// app's ComputerModel says of such a PC, tst_texts shows it in the dialog.
namespace DetailsText {

constexpr const char* Ipv6 = "[2001:db8:85a3:8d3:1319:8a2e:370:7348]:47989";
constexpr const char* Game = "Ori & the <Blind> Forest";
constexpr const char* Uuid = "8C1E5F0A-3B7D-4E29-9A64-D0F2B7C813E5";
// Some allowed, some not
constexpr quint32 Permissions = ServerPermissions::CONTROLLER_INPUT | ServerPermissions::MOUSE_INPUT | ServerPermissions::CLIPBOARD_READ
                                | ServerPermissions::LIST_APPS;
inline QStringList commands() { return {"Restart Steam", "Turn off the living-room lights", "Switch to the TV", "Sleep after the game"}; }

inline QString details(const QString& name)
{
    const auto tr = [](const char* english) { return QCoreApplication::translate("ComputerModel", english); };
    const QStringList lines = {
        tr("This PC"),
        tr("Name: %1").arg(name),
        tr("Status: %1").arg(tr("Online")),
        tr("Paired: %1").arg(tr("Yes")),
        tr("Running game: %1").arg(Game),
        "",
        tr("Addresses"),
        tr("In use: %1").arg("192.0.2.120:47989"),
        tr("On this network: %1").arg("192.0.2.120:47989"),
        tr("From the internet: %1").arg("203.0.113.120:47989"),
        tr("IPv6: %1").arg(Ipv6),
        tr("Added by you: %1").arg("gaming-pc.example.net:47989"),
        tr("HTTPS port: %1").arg("47984"),
        "",
        tr("What this device may do"),
        ServerPermissions::describe(Permissions),
        "",
        tr("PC commands"),
        commands().join(", "),
        "",
        tr("For troubleshooting"),
        tr("ID: %1").arg(Uuid),
        tr("MAC address: %1").arg("01:02:03:04:05:fe")};
    return lines.join('\n');
}

}
