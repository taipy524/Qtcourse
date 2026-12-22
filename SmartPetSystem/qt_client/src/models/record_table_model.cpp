#include "record_table_model.h"

namespace smartpet {

RecordTableModel::RecordTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int RecordTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int RecordTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_headers.size();
}

QVariant RecordTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const TableRow &row = m_rows.at(index.row());
    if (index.column() < 0 || index.column() >= row.cells.size())
        return QVariant();
    if (role == Qt::DisplayRole || role == Qt::ToolTipRole)
        return row.cells.at(index.column());
    if (role == Qt::UserRole)
        return row.id;
    return QVariant();
}

QVariant RecordTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal)
        return QVariant();
    if (section < 0 || section >= m_headers.size())
        return QVariant();
    return m_headers.at(section);
}

void RecordTableModel::setTable(const QStringList &headers, const QVector<TableRow> &rows)
{
    beginResetModel();
    m_headers = headers;
    m_rows = rows;
    endResetModel();
}

void RecordTableModel::clear()
{
    setTable(m_headers, QVector<TableRow>());
}

QVariant RecordTableModel::rowId(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return QVariant();
    return m_rows.at(row).id;
}

} // namespace smartpet
