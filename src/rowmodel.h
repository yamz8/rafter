#pragma once

#include <QAbstractListModel>
#include <QVariantList>

// Rows for a QML view, each a map with an "id". Setting rows that have the
// same ids in the same order changes only the fields that differ, so a field
// being typed in keeps its text and focus while its neighbors are saved.
class RowModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    explicit RowModel(const QStringList &roles, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setRows(const QVariantList &rows);
    const QVariantList &rows() const { return m_rows; }
    Q_INVOKABLE QVariantMap get(int row) const { return m_rows.value(row).toMap(); }
    Q_INVOKABLE int indexOf(int id) const;

signals:
    void countChanged();

private:
    QStringList m_roles;
    QVariantList m_rows;
};
