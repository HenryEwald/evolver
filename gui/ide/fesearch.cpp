// Editor workspace Task 20 (D-238): see fesearch.h.
#include "ide/fesearch.h"
#include "ide/documentstate.h"
#include "ide/felexer.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace Ide {

QByteArray textDigest(const QString &text)
{
    return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(text.utf16()),text.size()*2),
                                    QCryptographicHash::Sha256);
}

QStringList searchPaths(const QString &root,const QString &filter,int limit,SearchManifest *manifest)
{
    SearchManifest local; SearchManifest &m=manifest?*manifest:local;
    m=SearchManifest();
    QStringList paths; QSet<QString> seen;
    // FIX-095: the limit counts distinct files, so overlapping patterns and a
    // pattern that fills the limit cannot hide a later pattern's files.
    auto add=[&](const QString &file) {
        const QString path=QDir::cleanPath(QFileInfo(file).absoluteFilePath());
        const QString key=path.toCaseFolded();
        if(seen.contains(key)) return true;
        if(paths.size()>=limit) {
            m.complete=false;
            m.skipped<<QString("more than %1 files match \"%2\"; narrow the Files filter").arg(limit).arg(filter.trimmed().isEmpty()?"*.fe *.cmd":filter.trimmed());
            return false;
        }
        seen.insert(key); paths<<path; return true;
    };
    const QStringList patterns=filter.split(u' ',Qt::SkipEmptyParts);
    bool more=true;
    for(const QString &p:patterns.isEmpty()?QStringList{"*.fe","*.cmd"}:patterns) {
        if(!more) break;
        if(p.contains(u'/')) {
            const QDir dir(QDir(root).filePath(p.section(u'/',0,-2)));
            for(const auto &name:dir.entryList({p.section(u'/',-1)},QDir::Files,QDir::Name))
                if(!(more=add(dir.absoluteFilePath(name)))) break;
        } else {
            QDirIterator it(root,{p},QDir::Files,QDirIterator::Subdirectories);
            while(more && it.hasNext()) more=add(it.next());
        }
    }
    std::sort(paths.begin(),paths.end(),[](const QString &a,const QString &b) { return a.compare(b,Qt::CaseInsensitive)<0; });
    m.files=int(paths.size());
    return paths;
}

QString expandReplacement(const QString &templ,const QStringList &groups)
{
    QString out;
    for(int i=0;i<templ.size();++i) {
        const QChar c=templ[i];
        if((c==u'\\' || c==u'$') && i+1<templ.size() && templ[i+1].isDigit()) {
            const int n=templ[i+1].digitValue(); out+=groups.value(n); ++i; continue;
        }
        if(c==u'\\' && i+1<templ.size() && templ[i+1]==u'\\') { out+=u'\\'; ++i; continue; }
        out+=c;
    }
    return out;
}

QVector<SearchMatch> searchText(const QString &text,bool script,const QString &query,const SearchOptions &o,
                                const QString *replacement,QString *error)
{
    QVector<SearchMatch> out;
    if(query.isEmpty()) return out;
    QString pattern=o.regex?query:QRegularExpression::escape(query);
    if(o.wholeWord) pattern=QStringLiteral("\\b(?:")+pattern+QStringLiteral(")\\b");
    QRegularExpression re(pattern,o.caseSensitive?QRegularExpression::NoPatternOption:QRegularExpression::CaseInsensitiveOption);
    if(!re.isValid()) { if(error) *error=re.errorString(); return out; }
    const QStringList lines=text.split(u'\n');
    FeLexer lexer(script);
    LineState state=lexer.initialState();
    qsizetype offset=0;
    for(int l=0;l<lines.size();++l) {
        QString line=lines[l]; if(line.endsWith(u'\r')) line.chop(1);
        const LexedLine lexed=lexer.lexLine(line,state);
        const Region region=lexed.sectionLine?lexed.end.region:state.region;
        auto it=re.globalMatch(line);
        while(it.hasNext()) {
            const auto m=it.next();
            if(m.capturedLength()==0) continue;
            const int col=int(m.capturedStart());
            // A line that starts inside an open /* */ is a comment up to its first token.
            const int open=!state.inBlockComment?0:lexed.tokens.isEmpty()?int(line.size()):lexed.tokens.first().begin;
            auto inComment=[&](int c) {
                if(c<open) return true;
                for(const auto &t:lexed.tokens) if(t.kind==Tok::Comment && c>=t.begin && c<t.begin+t.length) return true;
                return false;
            };
            const SearchScope lineScope=FeLexer::isElementRegion(region)?SearchScope::Elements:
                                        region==Region::Read || region==Region::Script?SearchScope::Read:SearchScope::Declarations;
            const bool lineOn=lineScope==SearchScope::Elements?o.elements:lineScope==SearchScope::Read?o.read:o.declarations;
            // FIX-239: every character must be in a checked scope, because Replace takes the whole match.
            bool keep=true;
            if(!o.comments || !lineOn)
                for(int c=col,end=int(m.capturedEnd());keep && c<end;++c) keep=inComment(c)?o.comments:lineOn;
            if(!keep) continue;
            const SearchScope scope=inComment(col)?SearchScope::Comments:lineScope;
            SearchMatch s; s.line=l; s.column=col; s.length=int(m.capturedLength()); s.begin=offset+col;
            s.scope=scope; s.lineText=line; s.matched=m.captured(0);
            if(replacement) s.replacement=o.regex?expandReplacement(*replacement,m.capturedTexts()):*replacement;
            out.append(s);
        }
        state=lexed.end;
        offset+=lines[l].size()+1;
    }
    return out;
}

QVector<FileMatches> search(const QVector<SearchFile> &files,const QString &query,const SearchOptions &o,
                            const QString *replacement,QString *error)
{
    QVector<FileMatches> out;
    for(const auto &f:files) {
        auto matches=searchText(f.text,f.script,query,o,replacement,error);
        if(error && !error->isEmpty()) return {};
        if(!matches.isEmpty()) out.append({f.path,std::move(matches),textDigest(f.text),f.open});
    }
    return out;
}

QVector<TextEdit> replaceEdits(const QVector<SearchMatch> &matches)
{
    QVector<TextEdit> edits;
    for(const auto &m:matches) edits.append({m.begin,m.begin+m.length,m.replacement});
    return edits;
}

QByteArray replaceInBytes(const QByteArray &bytes,const QString &path,const QVector<SearchMatch> &matches,bool *ok,
                          QString *failure)
{
    if(failure) failure->clear();
    const DocumentState state=DocumentState::fromBytes(bytes,path);
    bool applied=false;
    const QString text=applyEdits(state.text(),replaceEdits(matches),&applied);
    // F3: a replacement the file's encoding cannot store leaves the file as it is.
    QString unstorable;
    const QByteArray out=applied?state.toBytes(text,&unstorable):bytes;
    if(!unstorable.isEmpty()) { if(failure) *failure=unstorable; applied=false; }
    if(ok) *ok=applied;
    return applied?out:bytes;
}

}
