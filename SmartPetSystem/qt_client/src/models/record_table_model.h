#pragma once

#include <QAbstractTableModel>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace smartpet {

struct TableRow
{
    QStringList cells;
    QVariant id;
};

// Reusable read-only Model/View model. Pages transform service records into display rows;
// business data stays in the services instead of being stored in widgets.
class RecordTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    explicit RecordTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    void setTable(const QStringList &headers, const QVector<TableRow> &rows);
    void clear();
    QVariant rowId(int row) const;
    bool isEmpty() const { return m_rows.isEmpty(); }

private:
    QStringList m_headers;
    QVector<TableRow> m_rows;
};

} // namespace smartpet
