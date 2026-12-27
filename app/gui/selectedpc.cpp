#include "selectedpc.h"

void SelectedPc::setModel(QAbstractItemModel* model)
{
    if (m_Model == model) {
        return;
    }
    if (m_Model) {
        disconnect(m_Model, nullptr, this, nullptr);
    }
    m_Model = model;
    if (model) {
        connect(model, &QAbstractItemModel::modelReset, this, &SelectedPc::update);
        connect(model, &QAbstractItemModel::rowsInserted, this, &SelectedPc::update);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &SelectedPc::update);
        connect(model, &QAbstractItemModel::rowsMoved, this, &SelectedPc::update);
        connect(model, &QAbstractItemModel::dataChanged, this, &SelectedPc::update);
        connect(model, &QObject::destroyed, this, &SelectedPc::update);
    }
    emit modelChanged();
    update();
}

void SelectedPc::setUuid(const QString& uuid)
{
    if (m_Uuid != uuid) {
        select(uuid);
    }
}

void SelectedPc::setLastUuid(const QString& uuid)
{
    if (m_LastUuid == uuid) {
        return;
    }
    m_LastUuid = uuid;
    emit lastUuidChanged();
    update();
}

void SelectedPc::choose(QString uuid)
{
    if (rowOf(uuid) >= 0) {
        setLastUuid(uuid);
        select(uuid);
    }
}

void SelectedPc::select(QString uuid)
{
    int row = m_Ready ? rowOf(uuid) : -1;
    if (row < 0 && m_Ready && m_Model) {
        row = rowToSelect();
        uuid = value(row, "uuid").toString();
    }

    // The PCs are asked every few seconds how they are: most of the time nothing is new
    const QVariantMap pc = describe(row);
    const bool otherUuid = uuid != m_Uuid;
    const bool otherPc = pc != m_Pc;
    m_Uuid = uuid;
    m_Pc = pc;
    if (otherUuid) {
        emit uuidChanged();
    }
    if (otherPc) {
        emit pcChanged();
    }
}

int SelectedPc::rowOf(const QString& uuid) const
{
    if (m_Model && !uuid.isEmpty()) {
        for (int row = 0; row < m_Model->rowCount(); row++) {
            if (value(row, "uuid").toString() == uuid) {
                return row;
            }
        }
    }
    return -1;
}

int SelectedPc::rowToSelect() const
{
    const int last = rowOf(m_LastUuid);
    if (last >= 0) {
        return last;
    }

    int firstOnline = -1;
    for (int row = 0; row < m_Model->rowCount(); row++) {
        if (value(row, "online").toBool()) {
            if (value(row, "paired").toBool()) {
                return row;
            }
            if (firstOnline < 0) {
                firstOnline = row;
            }
        }
    }
    return firstOnline;
}

QVariant SelectedPc::value(int row, const char* role) const
{
    return row < 0 ? QVariant() : m_Model->data(m_Model->index(row, 0), m_Model->roleNames().key(role, -1));
}

QVariantMap SelectedPc::describe(int row) const
{
    if (row < 0) {
        return QVariantMap();
    }

    QVariantMap pc{{ "index", row }, { "model", QVariant::fromValue<QObject*>(m_Model) }};
    for (const char* role : { "uuid", "name", "online", "paired", "cardState", "runningGame", "wakeable", "waking" }) {
        pc[role] = value(row, role);
    }
    return pc;
}
