#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

// The owner's real settings must never be read or written. While this lives, every store is in a
// temporary folder next to the test program: QSettings, and what QStandardPaths finds. Make one in
// main() before anything opens a store, and stop if isValid() is false. For Windows; on another
// system isValid() is false.
class IsolatedSettings
{
public:
    IsolatedSettings(const char* program, const QString& appName)
        : m_Dir(QFileInfo(QString::fromLocal8Bit(program)).absolutePath() + "/settings-XXXXXX")
    {
        if (!m_Dir.isValid()) {
            qCritical("No temporary folder for the settings");
            return;
        }
        // QStandardPaths, which ArtemisSettings uses, finds its folders under the profile
        qputenv("USERPROFILE", QDir::toNativeSeparators(path()).toLocal8Bit());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, path());
        QCoreApplication::setOrganizationName("PhemeTest");
        QCoreApplication::setApplicationName(appName);

        m_Valid = QSettings().fileName().startsWith(path())
                  && QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation).startsWith(path());
        if (!m_Valid) {
            qCritical("The settings would be outside the temporary folder");
        }
    }

    bool isValid() const { return m_Valid; }
    QString path() const { return m_Dir.path(); }

private:
    QTemporaryDir m_Dir;
    bool m_Valid = false;
};
