// Editor workspace (D-238): see manualindex.h.
#include "ide/manualindex.h"
#include "ide/fekeywords.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStringDecoder>

#include <algorithm>

namespace Ide {
namespace {

QString decodeEntities(QString t)
{
    static const QRegularExpression numeric(QStringLiteral("&#(x?)([0-9a-fA-F]+);"));
    QString out; out.reserve(t.size());
    int at=0;
    for(auto it=numeric.globalMatch(t);it.hasNext();) {
        const auto m=it.next();
        out+=t.mid(at,m.capturedStart()-at);
        bool ok=false; const uint code=m.captured(2).toUInt(&ok,m.captured(1).isEmpty()?10:16);
        if(ok && code>0) out+=QString::fromUcs4(reinterpret_cast<const char32_t *>(&code),1);
        at=int(m.capturedEnd());
    }
    out+=t.mid(at);
    static const QList<QPair<QString,QString>> named{{"&lt;","<"},{"&gt;",">"},{"&quot;","\""},{"&nbsp;"," "},
        {"&apos;","'"},{"&mdash;",QString(QChar(0x2014))},{"&ndash;",QString(QChar(0x2013))},{"&amp;","&"}};
    for(const auto &[from,to]:named) out.replace(from,to,Qt::CaseInsensitive);
    return out;
}

QString plainText(const QString &html)
{
    static const QRegularExpression tags(QStringLiteral("<[^>]*>")), space(QStringLiteral("\\s+"));
    QString t=html; t.replace(tags,QStringLiteral(" "));
    t=decodeEntities(t);
    t.replace(space,QStringLiteral(" "));
    // A tag removed before punctuation leaves no space there.
    static const QRegularExpression beforePunctuation(QStringLiteral(" ([.,;:)])"));
    t.replace(beforePunctuation,QStringLiteral("\\1"));
    return t.trimmed();
}

// Where the text of an anchor starts: an id is inside the tag of its element.
int textStart(const QString &html,const QRegularExpressionMatch &m)
{
    const int end=int(m.capturedEnd());
    if(!m.captured(1).isEmpty()) return end;
    const int close=int(html.indexOf(u'>',end));
    return close<0?end:close+1;
}

QString readHtml(const QString &path)
{
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray bytes=f.readAll();
    auto utf8=QStringDecoder(QStringDecoder::Utf8,QStringDecoder::Flag::Stateless);
    QString text=utf8(bytes);
    if(utf8.hasError()) text=QString::fromLatin1(bytes);     // older pages are Latin-1
    return text;
}

}

ManualIndex ManualIndex::load(const QString &docDir)
{
    ManualIndex ix=begin(docDir);
    while(!ix.loadNext()) {}
    return ix;
}

ManualIndex ManualIndex::begin(const QString &docDir)
{
    ManualIndex ix; ix.dir=docDir;
    ix.pending=QDir(docDir).entryList({"*.htm","*.html"},QDir::Files,QDir::Name);
    return ix;
}

ManualIndex ManualIndex::loadWithGuide(const QString &docDir)
{
    ManualIndex ix=begin(docDir);
    // The installer places the guide beside the executable and doc/.
    for(const auto &path:{QString::fromLatin1(GuideFile),QStringLiteral("../user-guide.html")})
        if(ix.guide.isEmpty() && QFile::exists(QDir(docDir).filePath(path))) ix.guide=path;
    if(!ix.guide.isEmpty()) ix.pending.append(QString::fromLatin1(GuideFile));
    while(!ix.loadNext()) {}
    return ix;
}

QString ManualIndex::pathOf(const QString &file) const
{
    return QDir(dir).filePath(!guide.isEmpty() && file==QLatin1String(GuideFile)?guide:file);
}

const Topic *ManualIndex::lookup(const QString &query) const
{
    const QString q=query.trimmed();
    QString file=q.section(u'#',0,0);
    if(file.endsWith(QStringLiteral("user-guide.html"),Qt::CaseInsensitive)) file=QString::fromLatin1(GuideFile);
    else if(file.startsWith(QStringLiteral("doc/"))) file=file.mid(4);
    if(q.contains(u'#')) return topic(file,q.section(u'#',1));
    for(const auto &t:topics) if(t.file.compare(file,Qt::CaseInsensitive)==0) return &t;
    if(const Topic *t=find(q)) return t;
    if(const Topic *t=find(QString(q).replace(u' ',u'-'))) return t;
    return search(q).value(0);
}

bool ManualIndex::loadNext()
{
    if(complete()) return true;
    ManualIndex &ix=*this;
    static const QRegularExpression anchor(QStringLiteral("<a\\s+[^>]*name\\s*=\\s*\"?([^\">]+)\"?[^>]*>|\\bid\\s*=\\s*\"([^\"]+)\""),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression heading(QStringLiteral("<h[1-4][\\s>]"),QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression anchorClose(QStringLiteral("</a>"),QRegularExpression::CaseInsensitiveOption);
    const QString file=pending.at(next++);
    {
        const QString html=readHtml(pathOf(file));
        struct Mark { int at; int end; QString name; };
        QVector<Mark> marks;
        for(auto it=anchor.globalMatch(html);it.hasNext();) {
            const auto m=it.next();
            const QString name=m.captured(1).isEmpty()?m.captured(2):m.captured(1);
            marks.append({int(m.capturedStart()),textStart(html,m),name.trimmed()});
        }
        QVector<int> headings;
        for(auto it=heading.globalMatch(html);it.hasNext();) headings.append(int(it.next().capturedStart()));
        for(int i=0;i<marks.size();++i) {
            const int start=marks[i].end;
            // The text runs to the first anchor or heading after some text, so
            // stacked empty anchors (<a name="hessian"></a><a name="hessian command">)
            // share the heading and paragraph that follow them.
            // FIX-021: an anchor right after the heading, or inside its first
            // sentence, does not end the topic: there only a heading does.
            QVector<QPair<int,bool>> bounds;   // position, is a heading
            for(int k=i+1;k<marks.size();++k) bounds.append({marks[k].at,false});
            for(int hd:headings) if(hd>start) bounds.append({hd,true});
            std::sort(bounds.begin(),bounds.end());
            int stop=int(html.size());
            bool titleOnly=false;
            for(const auto &[b,isHeading]:bounds) {
                if(b<=start || (titleOnly && !isHeading)) continue;
                const QString part=html.mid(start,b-start);
                if(plainText(part).isEmpty()) continue;
                const int close=int(part.lastIndexOf(QStringLiteral("</h"),-1,Qt::CaseInsensitive));
                titleOnly=!isHeading && close>=0 && plainText(part.mid(part.indexOf(u'>',close)+1)).isEmpty();
                if(!titleOnly) { stop=b; break; }
            }
            Topic t; t.file=file; t.anchor=marks[i].name;
            // The title is the anchor's own text when it has any.
            const auto close=anchorClose.match(html,start);
            if(html.mid(marks[i].at,2).startsWith(u'i',Qt::CaseInsensitive)) {      // an id: the heading that has it
                const int tag=int(html.lastIndexOf(u'<',marks[i].at));
                const int end=int(html.indexOf(QStringLiteral("</h"),start,Qt::CaseInsensitive));
                if(tag>=0 && html.mid(tag,2).compare(QStringLiteral("<h"),Qt::CaseInsensitive)==0 && end>=0) t.title=plainText(html.mid(start,end-start));
            }
            else if(close.hasMatch() && close.capturedStart()-start<200) t.title=plainText(html.mid(start,close.capturedStart()-start));
            if(t.title.isEmpty()) t.title=t.anchor;
            t.text=plainText(html.mid(start,stop-start));
            if(t.text.size()>600) t.text=t.text.left(599)+QChar(0x2026);
            const QString key=(file+u'#'+t.anchor).toLower();
            if(ix.byFileAnchor.contains(key)) continue;
            ix.byFileAnchor.insert(key,int(ix.topics.size()));
            if(!ix.byAnchor.contains(t.anchor.toLower())) ix.byAnchor.insert(t.anchor.toLower(),int(ix.topics.size()));
            ix.topics.append(t);
        }
    }
    return complete();
}

QString ManualIndex::section(const Topic &t,int limit,bool *truncated) const
{
    if(truncated) *truncated=false;
    const QString html=readHtml(pathOf(t.file));
    static const QRegularExpression anchor(QStringLiteral("<a\\s+[^>]*name\\s*=\\s*\"?([^\">]+)\"?[^>]*>|\\bid\\s*=\\s*\"([^\"]+)\""),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression heading(QStringLiteral("<h[1-4][\\s>]"),QRegularExpression::CaseInsensitiveOption);
    int start=-1;
    for(auto it=anchor.globalMatch(html);it.hasNext();) {
        const auto m=it.next();
        const QString name=(m.captured(1).isEmpty()?m.captured(2):m.captured(1)).trimmed();
        if(name.compare(t.anchor,Qt::CaseInsensitive)==0) { start=textStart(html,m); break; }
    }
    if(start<0) return t.text;
    int stop=int(html.size());
    for(auto it=heading.globalMatch(html,start);it.hasNext();) {
        const int at=int(it.next().capturedStart());
        if(!plainText(html.mid(start,at-start)).isEmpty()) { stop=at; break; }
    }
    QString text=plainText(html.mid(start,stop-start));
    if(text.size()>limit) {
        text=text.left(limit-1)+QChar(0x2026);
        if(truncated) *truncated=true;
    }
    return text;
}

const Topic *ManualIndex::topic(const QString &file,const QString &anchorName) const
{
    const int i=byFileAnchor.value((file+u'#'+anchorName).toLower(),-1);
    return i<0?nullptr:&topics[i];
}

const Topic *ManualIndex::find(const QString &keyword) const
{
    const QString word=keyword.toLower();
    static const Context all[]={Context::Header,Context::VertexAttr,Context::EdgeAttr,Context::FaceAttr,Context::BodyAttr,
                                Context::ConstraintBlock,Context::BoundaryBlock,Context::QuantityDecl,
                                Context::MethodInstanceDecl,Context::Read};
    for(Context c:all) if(const auto k=Ide::lookup(word,c); k && !k->manualAnchor.isEmpty()) {
        const QString ref=QString(k->manualAnchor).remove(QStringLiteral("doc/"));
        if(const Topic *t=topic(ref.section(u'#',0,0),ref.section(u'#',1))) return t;
    }
    const int i=byAnchor.value(word,-1);
    return i<0?nullptr:&topics[i];
}

QVector<const Topic *> ManualIndex::search(QStringView text) const
{
    QVector<const Topic *> out;
    for(const auto &t:topics)
        if(t.anchor.contains(text,Qt::CaseInsensitive) || t.title.contains(text,Qt::CaseInsensitive)) {
            out.append(&t);
            if(out.size()>=50) break;
        }
    return out;
}

}
