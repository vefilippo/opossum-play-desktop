#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QVariant>

// The selected PC of a ComputerModel, found by its uuid whenever the list changes: its row moves when
// PCs are added, renamed or deleted.
//
// It stays selected while the list has it. Otherwise this selects one by itself: "lastUuid" if the list
// has it, else the first PC that is online and paired, else the first one online, else none.
class SelectedPc : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QAbstractItemModel* model READ model WRITE setModel NOTIFY modelChanged)
    // Setting it selects that PC for the app; choose() does it for the user
    Q_PROPERTY(QString uuid READ uuid WRITE setUuid NOTIFY uuidChanged)
    // The PC the user chose last. Only choose() changes it.
    Q_PROPERTY(QString lastUuid READ lastUuid WRITE setLastUuid NOTIFY lastUuidChanged)
    // { uuid, name, index, online, paired, cardState, runningGame, wakeable, waking, model },
    // or null when none is selected
    Q_PROPERTY(QVariant pc READ pc NOTIFY pcChanged)

public:
    using QObject::QObject;

    QAbstractItemModel* model() const { return m_Model; }
    void setModel(QAbstractItemModel* model);

    QString uuid() const { return m_Uuid; }
    void setUuid(const QString& uuid);

    QString lastUuid() const { return m_LastUuid; }
    void setLastUuid(const QString& uuid);

    // Nothing happens if the list doesn't have it any more
    Q_INVOKABLE void choose(QString uuid);

    QVariant pc() const { return m_Pc.isEmpty() ? QVariant::fromValue(nullptr) : QVariant(m_Pc); }

    // In QML it decides once all its properties are set, else the model could come before lastUuid
    void classBegin() override { m_Ready = false; }
    void componentComplete() override { m_Ready = true; update(); }

signals:
    void modelChanged();
    void uuidChanged();
    void lastUuidChanged();
    void pcChanged();

private slots:
    void update() { select(m_Uuid); }

private:
    void select(QString uuid);
    int rowOf(const QString& uuid) const;
    int rowToSelect() const;
    QVariant value(int row, const char* role) const;
    QVariantMap describe(int row) const;

    QPointer<QAbstractItemModel> m_Model;
    QString m_Uuid;
    QString m_LastUuid;
    QVariantMap m_Pc;
    bool m_Ready = true;
};
