#include "serverpermissions.h"
#include <QDebug>

ServerPermissions::ServerPermissions(QObject *parent)
    : QObject(parent)
{
}

quint32 ServerPermissions::parsePermissions(const QString &hexString)
{
    if (hexString.isEmpty()) {
        return 0;
    }
    
    QString cleanHex = hexString;
    
    // Remove "0x" prefix if present
    if (cleanHex.startsWith("0x", Qt::CaseInsensitive)) {
        cleanHex = cleanHex.mid(2);
    }
    
    bool ok;
    quint32 permissions = cleanHex.toUInt(&ok, 16);
    
    if (!ok) {
        qWarning() << "ServerPermissions: Failed to parse hex string:" << hexString;
        return 0;
    }
    
    return permissions;
}

bool ServerPermissions::hasPermission(quint32 permissions, PermissionFlags flag)
{
    return (permissions & static_cast<quint32>(flag)) != 0;
}

QString ServerPermissions::formatPermissions(quint32 permissions, bool showHex)
{
    QString result;
    
    if (showHex) {
        result = QString("0x%1").arg(permissions, 0, 16);
    }
    
    if (permissions == 0) {
        return showHex ? result + " (No permissions)" : "No permissions";
    }
    
    QStringList enabledPermissions;
    
    if (hasPermission(permissions, CONTROLLER_INPUT)) enabledPermissions << "Controller";
    if (hasPermission(permissions, TOUCH_INPUT)) enabledPermissions << "Touch";
    if (hasPermission(permissions, PEN_INPUT)) enabledPermissions << "Pen";
    if (hasPermission(permissions, MOUSE_INPUT)) enabledPermissions << "Mouse";
    if (hasPermission(permissions, KEYBOARD_INPUT)) enabledPermissions << "Keyboard";
    if (hasPermission(permissions, CLIPBOARD_SET)) enabledPermissions << "Set Clipboard";
    if (hasPermission(permissions, CLIPBOARD_READ)) enabledPermissions << "Read Clipboard";
    if (hasPermission(permissions, FILE_UPLOAD)) enabledPermissions << "Upload Files";
    if (hasPermission(permissions, FILE_DOWNLOAD)) enabledPermissions << "Download Files";
    if (hasPermission(permissions, SERVER_COMMAND)) enabledPermissions << "Server Commands";
    if (hasPermission(permissions, LIST_APPS)) enabledPermissions << "List Apps";
    if (hasPermission(permissions, VIEW_STREAMS)) enabledPermissions << "View Streams";
    if (hasPermission(permissions, LAUNCH_APPS)) enabledPermissions << "Launch Apps";
    
    if (showHex && !enabledPermissions.isEmpty()) {
        result += " (" + enabledPermissions.join(", ") + ")";
    } else if (!enabledPermissions.isEmpty()) {
        result = enabledPermissions.join(", ");
    }
    
    return result;
}

QString ServerPermissions::describe(quint32 permissions)
{
    QStringList allowed, denied;
    const auto add = [&](const QString& name, bool isAllowed) { (isAllowed ? allowed : denied) << name; };

    add(tr("controller"), hasPermission(permissions, CONTROLLER_INPUT));
    add(tr("touch"), hasPermission(permissions, TOUCH_INPUT));
    add(tr("pen"), hasPermission(permissions, PEN_INPUT));
    add(tr("mouse"), hasPermission(permissions, MOUSE_INPUT));
    add(tr("keyboard"), hasPermission(permissions, KEYBOARD_INPUT));
    add(tr("copying its clipboard"), hasPermission(permissions, CLIPBOARD_READ));
    add(tr("sending it your clipboard"), hasPermission(permissions, CLIPBOARD_SET));
    add(tr("PC commands"), hasPermission(permissions, SERVER_COMMAND));
    add(tr("seeing its games"), hasPermission(permissions, LIST_APPS));
    add(tr("joining a running game"), (permissions & (VIEW_STREAMS | LIST_APPS)) != 0);
    add(tr("starting games"), (permissions & (LAUNCH_APPS | VIEW_STREAMS | LIST_APPS)) != 0);

    QStringList lines;
    if (!allowed.isEmpty()) {
        lines << tr("Allowed: %1").arg(allowed.join(", "));
    }
    if (!denied.isEmpty()) {
        lines << tr("Not allowed: %1").arg(denied.join(", "));
    }
    return lines.join('\n');
}

QString ServerPermissions::getPermissionName(PermissionFlags flag)
{
    switch (flag) {
    case CONTROLLER_INPUT: return "Controller Input";
    case TOUCH_INPUT: return "Touch Input";
    case PEN_INPUT: return "Pen Input";
    case MOUSE_INPUT: return "Mouse Input";
    case KEYBOARD_INPUT: return "Keyboard Input";
    case SERVER_COMMAND: return "Server Commands";
    case LIST_APPS: return "List Apps";
    case VIEW_STREAMS: return "View Streams";
    case LAUNCH_APPS: return "Launch Apps";
    default: return "Unknown";
    }
}

QString ServerPermissions::getPermissionDescription(PermissionFlags flag)
{
    switch (flag) {
    case CONTROLLER_INPUT: return "Send controller input to server";
    case TOUCH_INPUT: return "Send touch input to server";
    case PEN_INPUT: return "Send pen input to server";
    case MOUSE_INPUT: return "Send mouse input to server";
    case KEYBOARD_INPUT: return "Send keyboard input to server";
    case SERVER_COMMAND: return "Execute server commands";
    case LIST_APPS: return "List available applications";
    case VIEW_STREAMS: return "View active streaming sessions";
    case LAUNCH_APPS: return "Launch applications on server";
    default: return "Unknown permission";
    }
}
