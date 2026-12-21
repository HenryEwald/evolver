#pragma once
#include <QAbstractTableModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

namespace Fluid {
// Screen 05. Preserve scheduled order, including gaps and coincident angles.
// Every cell carries its complete source row for the evidence view.
class LimitFamilyTable final : public QAbstractTableModel {
    QJsonArray rows;
public:
    enum Column { Angle, Trace, Lower, Upper, Status, Flags, Branch, LowerRun, UpperRun, Reason, Count };
    explicit LimitFamilyTable(QObject *parent = nullptr) : QAbstractTableModel(parent) {}

    const QJsonArray &sourceRows() const { return rows; }
    void setRows(const QJsonArray &source)
    {
        beginResetModel();
        rows = source;
        endResetModel();
    }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : Count; }

    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override
    {
        static const char *const labels[] = {"Angle (deg)", "Trace", "Lower Bo (1)", "Upper Bo (1)", "Status",
                                             "Span flags", "Branch", "Lower run", "Upper run", "Reason"};
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section >= 0 && section < Count)
            return QString::fromLatin1(labels[section]);
        return QAbstractTableModel::headerData(section, orientation, role);
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.model() != this || index.row() >= rowCount() || index.column() >= Count)
            return {};
        if (role != Qt::UserRole && role != Qt::DisplayRole && role != Qt::ToolTipRole) return {};
        const auto row = rows.at(index.row()).toObject();
        if (role == Qt::UserRole) return row;
        if (index.column() == Flags) {
            QStringList flags;
            const auto values = row.value("span_step").toObject().value("flags").toArray();
            for (const auto &value : values) flags.append(value.toString());
            return flags.join(", ");
        }
        static const char *const keys[] = {"angle", "trace", "lower", "upper", "status", nullptr,
                                           "branch", "lower_run", "upper_run", "reason"};
        return row.value(keys[index.column()]).toString();
    }
};
}
