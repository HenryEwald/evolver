#pragma once
// VP6 live Model tree (viewport design section 9). The tree is a view of one
// published state object: every text and value is a string the engine
// published, nothing is evaluated, and building it sends nothing.
#include "presentation.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
struct TreeNode { QString key; QString text; QString value; QString kind; QVector<TreeNode> children; };
namespace ModelTree {
// Built only from a published state object (gui/protocol/schema.json): datafile,
// representation, model_type, space_dimension, parameters, constraints,
// boundaries, quantities, method_instances, bodies, counts, symbols.
// The datafile name is not a published field; the shell passes the path it
// loaded, and an empty one leaves the model node unnamed.
QVector<TreeNode> build(const QJsonObject &state, const QVector<NamedView> &views,
                        const QString &datafile = QString());
// The declared content rank of a published constraint or boundary. A negative
// one is in content_rank_signed, because content_rank holds only digits.
QString contentRank(const QJsonObject &declaration);
}
