#include "rowmodel.h"

RowModel::RowModel(const QStringList &roles, QObject *parent) : QAbstractListModel(parent), m_roles(roles) {
    if (!m_roles.contains("id"))
        m_roles.prepend("id");
}

int RowModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_rows.size(); }

QVariant RowModel::data(const QModelIndex &index, int role) const {
    const int column = role - Qt::UserRole - 1;
    if (!index.isValid() || index.row() >= m_rows.size() || column < 0 || column >= m_roles.size())
        return {};
    return m_rows[index.row()].toMap().value(m_roles[column]);
}

QHash<int, QByteArray> RowModel::roleNames() const {
    QHash<int, QByteArray> names;
    for (int i = 0; i < m_roles.size(); ++i)
        names.insert(Qt::UserRole + 1 + i, m_roles[i] == "id" ? "rowId" : m_roles[i].toUtf8());
    return names;
}

void RowModel::setRows(const QVariantList &rows) {
    bool same = rows.size() == m_rows.size();
    for (int i = 0; same && i < rows.size(); ++i)
        same = rows[i].toMap().value("id") == m_rows[i].toMap().value("id");
    auto id = [](const QVariantList &list, int i) { return list[i].toMap().value("id"); };
    // A row added at the end, or one row taken out, leaves the others be.
    if (!same && rows.size() > m_rows.size()) {
        bool prefix = true;
        for (int i = 0; prefix && i < m_rows.size(); ++i)
            prefix = id(rows, i) == id(m_rows, i);
        if (prefix) {
            const int first = m_rows.size();
            QVariantList kept = rows.mid(0, first);
            setRows(kept);
            beginInsertRows({}, first, rows.size() - 1);
            m_rows = rows;
            endInsertRows();
            emit countChanged();
            return;
        }
    }
    if (!same && rows.size() == m_rows.size() - 1) {
        int gone = 0;
        while (gone < rows.size() && id(rows, gone) == id(m_rows, gone))
            ++gone;
        bool rest = true;
        for (int i = gone; rest && i < rows.size(); ++i)
            rest = id(rows, i) == id(m_rows, i + 1);
        if (rest) {
            beginRemoveRows({}, gone, gone);
            m_rows.removeAt(gone);
            endRemoveRows();
            emit countChanged();
            setRows(rows);
            return;
        }
    }
    if (!same) {
        beginResetModel();
        m_rows = rows;
        endResetModel();
        emit countChanged();
        return;
    }
    for (int i = 0; i < rows.size(); ++i) {
        const QVariantMap before = m_rows[i].toMap(), after = rows[i].toMap();
        QList<int> changed;
        for (int c = 0; c < m_roles.size(); ++c)
            if (before.value(m_roles[c]) != after.value(m_roles[c]))
                changed << Qt::UserRole + 1 + c;
        m_rows[i] = rows[i];
        if (!changed.isEmpty())
            emit dataChanged(index(i), index(i), changed);
    }
}

int RowModel::indexOf(int id) const {
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].toMap().value("id").toInt() == id)
            return i;
    return -1;
}
