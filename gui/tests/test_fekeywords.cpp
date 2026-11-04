// Editor workspace Task 5: keyword contexts from the engine tables (D-238, IDE-4).
#include "unit.h"
#include "ide/fekeywords.h"
#include "ide/felexer.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

using namespace Ide;

UNIT_SUITE(fekeywords)
{
    const QList<Context> all{Context::Header,Context::VertexAttr,Context::EdgeAttr,Context::FaceAttr,
        Context::BodyAttr,Context::ConstraintBlock,Context::BoundaryBlock,Context::QuantityDecl,
        Context::MethodInstanceDecl,Context::Read,Context::Script};
    bool each=true; for(auto c:all) each=each && !keywords(c).isEmpty() && contextFromName(contextName(c))==c;
    u.check(each,"every context has keywords and a round-trip name");
    u.check(suggestions(u"no_refne",Context::EdgeAttr).value(0)=="no_refine","no_refne suggests no_refine for edges");
    u.check(suggestions(u"CONSTRIANT",Context::VertexAttr).value(0)=="constraint","a transposition counts as one edit");
    u.check(lookup(u"VOLUME",Context::BodyAttr) && !lookup(u"volume",Context::EdgeAttr),
            "volume is a body attribute, not an edge attribute");
    u.check(editDistance(u"abc",u"abc")==0 && editDistance(u"abc",u"acb")==1 && editDistance(u"",u"ab")==2,
            "edit distance");

    // Every non-part keyword is a src/datafile.lex keyword, and every anchor exists.
    bool lexerKnown=true; QStringList missing;
    QHash<QString,QSet<QString>> anchors;
    const QDir root(QStringLiteral(EVOLVER_SOURCE_ROOT));
    static const QRegularExpression anchorRe(R"re((?:<a name|id)="([^"]+)")re");
    for(auto c:all) for(const auto &k:keywords(c)) {
        if(k.kind!="part" && !inTable(KeywordTable::Datafile,k.keyword) && !inTable(KeywordTable::Command,k.keyword) &&
           !inTable(KeywordTable::Toggle,k.keyword)) { lexerKnown=false; missing<<k.keyword; }
        const auto page=k.manualAnchor.section('#',0,0), anchor=k.manualAnchor.section('#',1);
        if(!anchors.contains(page)) {
            QFile f(root.filePath(page)); QSet<QString> set;
            if(f.open(QIODevice::ReadOnly)) {
                auto it=anchorRe.globalMatch(QString::fromLatin1(f.readAll()));
                while(it.hasNext()) set.insert(it.next().captured(1));
            }
            anchors.insert(page,set);
        }
        if(!anchors.value(page).contains(anchor)) missing<<k.manualAnchor;
    }
    u.check(lexerKnown && missing.isEmpty(),"contexts are lexer keywords with existing manual anchors: "+missing.join(", "));

    FeLexer lexer; LineState edges=lexer.initialState(); edges.region=Region::Edges;
    const QString t="14 10 11 no_refne fixed original";
    const auto l=lexer.lexLine(t,edges);
    auto kindOf=[&](const QString &w) { for(const auto &x:l.tokens) if(t.mid(x.begin,x.length)==w) return x.kind; return Tok::Space; };
    u.check(kindOf("fixed")==Tok::Attribute && kindOf("no_refne")==Tok::Identifier && kindOf("original")==Tok::Keyword,
            "the lexer colours edge attributes from the edge context");
}
