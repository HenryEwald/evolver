// Editor workspace (D-238, IDE-4): see fekeywords.h.
#include "ide/fekeywords.h"

#include <QHash>
#include <algorithm>

namespace Ide {
namespace {
struct ContextRow { const char *context, *keyword, *kind, *anchor; };
const ContextRow contextRows[] = {
#include "ide/contextcatalog.inc"
};

const QVector<QPair<QString,Context>> &names()
{
    static const QVector<QPair<QString,Context>> n{
        {"header",Context::Header},{"vertex_attr",Context::VertexAttr},{"edge_attr",Context::EdgeAttr},
        {"face_attr",Context::FaceAttr},{"body_attr",Context::BodyAttr},
        {"constraint_block",Context::ConstraintBlock},{"boundary_block",Context::BoundaryBlock},
        {"quantity_decl",Context::QuantityDecl},{"method_instance_decl",Context::MethodInstanceDecl},
        {"read",Context::Read},{"script",Context::Script}};
    return n;
}

const QHash<int,QVector<KeywordInfo>> &table()
{
    static const QHash<int,QVector<KeywordInfo>> t=[] {
        QHash<int,QVector<KeywordInfo>> m;
        for(const auto &row:contextRows) {
            const auto context=contextFromName(QString::fromLatin1(row.context));
            if(context) m[int(*context)].append({QString::fromLatin1(row.keyword),QString::fromLatin1(row.kind),
                                                 QString::fromLatin1(row.anchor)});
        }
        m[int(Context::Script)]=m.value(int(Context::Read));
        return m;
    }();
    return t;
}
}

std::optional<Context> contextFromName(QStringView name)
{
    for(const auto &[n,c]:names()) if(n==name) return c;
    return std::nullopt;
}

QString contextName(Context c)
{
    for(const auto &[n,k]:names()) if(k==c) return n;
    return {};
}

const QVector<KeywordInfo> &keywords(Context c)
{
    static const QVector<KeywordInfo> none;
    const auto it=table().constFind(int(c));
    return it==table().constEnd()?none:*it;
}

std::optional<KeywordInfo> lookup(QStringView word,Context c)
{
    const auto lower=word.toString().toLower();
    for(const auto &k:keywords(c)) if(k.keyword==lower) return k;
    return std::nullopt;
}

int editDistance(QStringView a,QStringView b)
{
    const QString x=a.toString().toLower(), y=b.toString().toLower();
    const int n=int(x.size()), m=int(y.size());
    QVector<QVector<int>> d(n+1,QVector<int>(m+1));
    for(int i=0;i<=n;++i) d[i][0]=i;
    for(int j=0;j<=m;++j) d[0][j]=j;
    for(int i=1;i<=n;++i) for(int j=1;j<=m;++j) {
        const int cost=x[i-1]==y[j-1]?0:1;
        d[i][j]=std::min({d[i-1][j]+1,d[i][j-1]+1,d[i-1][j-1]+cost});
        if(i>1 && j>1 && x[i-1]==y[j-2] && x[i-2]==y[j-1]) d[i][j]=std::min(d[i][j],d[i-2][j-2]+1);
    }
    return d[n][m];
}

QStringList suggestions(QStringView word,Context c,int maxDistance)
{
    QVector<QPair<int,QString>> found;
    for(const auto &k:keywords(c)) {
        const int dist=editDistance(word,k.keyword);
        if(dist<=maxDistance) found.append({dist,k.keyword});
    }
    std::sort(found.begin(),found.end());
    QStringList out;
    for(const auto &f:found) if(!out.contains(f.second)) out<<f.second;
    return out;
}

}
