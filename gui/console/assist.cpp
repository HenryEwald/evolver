#include "assist.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Console {

namespace {

// Plain C strings: a table of QString aggregates this size is slow to compile.
struct RawKeyword { const char *name, *category; };
const RawKeyword keywordTable[]={
#include "keywords.inc"
};

bool identifierStart(QChar c) { return c.isLetter() || c==QLatin1Char('_'); }
bool identifierChar(QChar c) { return c.isLetterOrNumber() || c==QLatin1Char('_'); }

bool plainIdentifier(const QString &word)
{
    if(word.isEmpty() || !identifierStart(word[0])) return false;
    for(const auto c:word) if(!identifierChar(c)) return false;
    return true;
}

int editDistance(const QString &a,const QString &b,int limit)
{
    if(qAbs(a.size()-b.size())>limit) return limit+1;
    QVector<int> previous(b.size()+1),current(b.size()+1);
    for(int j=0;j<=b.size();++j) previous[j]=j;
    for(int i=1;i<=a.size();++i) {
        current[0]=i; int best=current[0];
        for(int j=1;j<=b.size();++j) {
            const int cost=a[i-1]==b[j-1]?0:1;
            current[j]=std::min({previous[j]+1,current[j-1]+1,previous[j-1]+cost});
            best=std::min(best,current[j]);
        }
        if(best>limit) return limit+1;
        std::swap(previous,current);
    }
    return previous[b.size()];
}

// Smaller is offered first.  At the start of a statement a command is the
// likely word; inside an expression a name or function is.
int rank(const QString &category,bool statementStart)
{
    static const QStringList start={"command","user","toggle","variable","function","topic","constant","color","datafile"};
    static const QStringList inside={"user","variable","function","constant","toggle","color","command","topic","datafile"};
    const auto &order=statementStart?start:inside;
    const int at=order.indexOf(category);
    return at<0?order.size():at;
}

const QSet<QString> &stopWords()
{
    static const QSet<QString> words={"the","and","for","how","what","why","when","does","can","with",
        "that","this","from","into","are","you","use","using","there","which","about","should","would",
        "could","have","has","get","make","want","need","its","not","but","all","any","way",
        "do","is","my","to","of","in","on","it","me","an","be","or","if","so","as","at","by","we",
        "evolver","surface","command","commands","help","please","show","tell","something","doing"};
    return words;
}

QStringList questionWords(const QString &question)
{
    QStringList words;
    for(const auto &part:question.toLower().split(QRegularExpression("[^a-z0-9_]+"),Qt::SkipEmptyParts))
        if(part.size()>=2 && !stopWords().contains(part) && !words.contains(part)) words<<part;
    return words;
}

} // namespace

const QVector<Keyword> &builtinKeywords()
{
    static const QVector<Keyword> list=[] {
        QVector<Keyword> result;
        for(const auto &k:keywordTable) result<<Keyword{QString::fromLatin1(k.name),QString::fromLatin1(k.category)};
        return result;
    }();
    return list;
}

// ---- help index -------------------------------------------------------------

bool HelpIndex::load(const QString &path)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return false;
    loadText(QString::fromLatin1(file.readAll()));
    return !isEmpty();
}

void HelpIndex::loadText(const QString &source)
{
    order.clear(); text.clear(); folded.clear();
    // Each entry starts "<---- name ---->"; the engine's help command
    // (src/help.c) reads the same headings.
    static const QRegularExpression heading("^<-+\\s*(.*?)\\s*-*>\\s*$");
    QString name,body;
    auto flush=[&] {
        if(name.isEmpty()) return;
        if(!text.contains(name)) order<<name;
        text[name]=body.trimmed();
        const auto key=name.toLower();
        if(!folded.contains(key)) folded[key]=name;
    };
    const auto lines=QString(source).replace("\r\n","\n").split('\n');
    for(const auto &line:lines) {
        const auto match=heading.match(line);
        if(match.hasMatch()) {
            flush();
            name=match.captured(1);
            // "corona_state --------(MPI Evolver)" names corona_state.
            const int dashes=name.indexOf("--");
            if(dashes>0) name=name.left(dashes).trimmed();
            body.clear();
        } else if(!name.isEmpty()) body+=line+'\n';
    }
    flush();
}

QString HelpIndex::topic(const QString &name) const
{
    const auto trimmed=name.trimmed();
    if(text.contains(trimmed)) return trimmed;
    // Single letters are distinct commands in each case (a and A).
    if(trimmed.size()==1) return {};
    return folded.value(trimmed.toLower());
}

QString HelpIndex::entry(const QString &name) const
{
    return text.value(topic(name));
}

QString HelpIndex::summary(const QString &name) const
{
    auto body=entry(name).simplified();
    if(body.isEmpty()) return {};
    // A body may start by repeating its own name as a usage line.
    const auto canonical=topic(name);
    if(body.startsWith(canonical+' ') && canonical.size()>1) {
        const auto rest=body.mid(canonical.size()+1);
        if(rest.size()>0 && rest[0].isUpper()) body=rest;
    }
    int end=-1;
    for(int i=0;i<body.size();++i)
        if(body[i]==QLatin1Char('.') && (i+1==body.size() || body[i+1]==QLatin1Char(' ')) && i>12) { end=i; break; }
    auto sentence=end>0?body.left(end+1):body;
    if(sentence.size()>160) sentence=sentence.left(157)+"...";
    return sentence;
}

QStringList HelpIndex::similar(const QString &word,int count) const
{
    const auto needle=word.trimmed().toLower();
    if(needle.isEmpty()) return {};
    const int limit=needle.size()<=4?1:2;
    QVector<QPair<int,QString>> scored;
    for(const auto &name:order) {
        const auto lower=name.toLower();
        if(lower==needle) continue;
        int score;
        if(lower.startsWith(needle) && needle.size()>=3) score=0;
        else if(needle.startsWith(lower) && lower.size()>=4) score=1;
        else {
            const int d=editDistance(needle,lower,limit);
            if(d>limit) continue;
            score=1+d;
        }
        scored<<qMakePair(score*1000+name.size(),name);
    }
    std::stable_sort(scored.begin(),scored.end(),[](const auto &a,const auto &b){return a.first<b.first;});
    QStringList result;
    for(const auto &item:scored) { if(result.size()>=count) break; result<<item.second; }
    return result;
}

QStringList HelpIndex::search(const QString &question,int count) const
{
    const auto words=questionWords(question);
    if(words.isEmpty() || order.isEmpty()) return {};
    // Crude stems ("subdividing" and "subdivides" share "subdivid") weighted
    // by rarity, so a word every entry uses ("edge") counts for little.
    auto stem=[](QString w) {
        for(const auto &suffix:{"ing","ion","ies","ed","es","s","e"})
            if(w.size()-int(qstrlen(suffix))>=4 && w.endsWith(QLatin1String(suffix))) { w.chop(qstrlen(suffix)); break; }
        return w;
    };
    QStringList stems;
    for(const auto &w:words) { const auto s=stem(w); if(s.size()>=2 && !stems.contains(s)) stems<<s; }
    QVector<double> idf;
    for(const auto &s:stems) {
        int df=0;
        for(const auto &name:order) if(name.contains(s,Qt::CaseInsensitive) || text.value(name).contains(s,Qt::CaseInsensitive)) ++df;
        idf<<std::log(1.0+double(order.size())/(1.0+df));
    }
    static const QRegularExpression separators("[ _]");
    QVector<QPair<double,QString>> scored;
    for(const auto &name:order) {
        const auto lower=name.toLower();
        const auto body=text.value(name).toLower();
        const auto tokens=lower.split(separators,Qt::SkipEmptyParts);
        const double length=1.0+std::log(1.0+body.size()/2000.0);
        double score=0;
        for(int i=0;i<stems.size();++i) {
            const auto &s=stems[i];
            bool named=false;
            for(const auto &t:tokens) named|=stem(t)==s;
            if(named) score+=6*idf[i];
            else if(s.size()>=4 && lower.contains(s)) score+=2*idf[i];
            if(s.size()>=3) {
                int hits=0,at=0;
                while(hits<4 && (at=body.indexOf(s,at))>=0) { ++hits; at+=s.size(); }
                score+=hits*0.6*idf[i]/length;
                if(body.left(200).contains(s)) score+=idf[i];
            }
        }
        if(score>0) scored<<qMakePair(score,name);
    }
    std::stable_sort(scored.begin(),scored.end(),[](const auto &a,const auto &b){return a.first>b.first;});
    QStringList result;
    for(const auto &item:scored) { if(result.size()>=count) break; result<<item.second; }
    return result;
}

QStringList HelpIndex::mentioning(const QString &name,int count) const
{
    const auto canonical=topic(name);
    if(canonical.size()<3) return {};
    const QRegularExpression word("\\b"+QRegularExpression::escape(canonical)+"\\b",
                                  QRegularExpression::CaseInsensitiveOption);
    QStringList result;
    for(const auto &other:order) {
        if(result.size()>=count) break;
        if(other==canonical || other.size()<2) continue;
        if(word.match(text.value(other)).hasMatch()) result<<other;
    }
    return result;
}

// ---- vocabulary -------------------------------------------------------------

void Vocabulary::setHelp(const HelpIndex *index) { help=index; rebuild(); }
bool Vocabulary::setUserNames(const QStringList &names)
{
    if(names==user) return false;
    user=names; rebuild();
    return true;
}

void Vocabulary::rebuild()
{
    exact.clear(); folded.clear(); ordered.clear();
    auto add=[&](const QString &name,const QString &category) {
        if(name.isEmpty()) return;
        auto best=[&](QHash<QString,QString> &map,const QString &key) {
            const auto old=map.value(key);
            if(old.isEmpty() || rank(category,true)<rank(old,true)) map[key]=category;
        };
        best(exact,name);
        if(name.size()>1) best(folded,name.toLower());
    };
    for(const auto &k:builtinKeywords()) add(k.name,k.category);
    if(help) for(const auto &t:help->topics()) if(plainIdentifier(t)) add(t,"topic");
    for(const auto &u:user) add(u,"user");
    QSet<QString> seen;
    auto collect=[&](const QStringList &names) {
        for(const auto &name:names) {
            const QString key=name.size()==1?name:name.toLower();
            if(plainIdentifier(name) && !seen.contains(key)) {
                seen.insert(key); ordered<<name;
            }
        }
    };
    // Keep the model's spelling first and break keyword ties consistently.
    auto names=exact.keys();
    names.sort();
    collect(user);
    QStringList builtins;
    for(const auto &keyword:builtinKeywords()) builtins<<keyword.name;
    collect(builtins); collect(names);
    std::sort(ordered.begin(),ordered.end());
}

bool Vocabulary::known(const QString &word) const { return !category(word).isEmpty(); }

QString Vocabulary::category(const QString &word) const
{
    if(exact.contains(word)) return exact.value(word);
    if(word.size()>1) return folded.value(word.toLower());
    return {};
}

QStringList Vocabulary::complete(const QString &prefix,bool statementStart,int count,bool includeExact) const
{
    QVector<QPair<int,QString>> scored;
    for(const auto &name:ordered)
        if((includeExact || name.size()>prefix.size()) &&
           name.startsWith(prefix,name.size()==1?Qt::CaseSensitive:Qt::CaseInsensitive))
            scored<<qMakePair(rank(category(name),statementStart)*1000+name.size(),name);
    std::stable_sort(scored.begin(),scored.end(),[](const auto &a,const auto &b){return a.first<b.first;});
    QStringList result;
    for(const auto &item:scored) { if(count>=0 && result.size()>=count) break; result<<item.second; }
    return result;
}

QString Vocabulary::closest(const QString &word) const
{
    const auto needle=word.toLower();
    if(needle.size()<2) return {};
    const int limit=needle.size()<=4?1:2;
    QString best; int bestScore=1<<30;
    for(const auto &name:ordered) {
        const auto lower=name.toLower();
        int score;
        if(lower.startsWith(needle)) score=0;
        else {
            const int d=editDistance(needle,lower,limit);
            if(d>limit) continue;
            score=d;
        }
        score=score*10000+rank(category(name),true)*100+qMin(99,int(name.size()));
        if(score<bestScore) { bestScore=score; best=name; }
    }
    return best;
}

// ---- completion -------------------------------------------------------------

QString wordBefore(const QString &text,int cursor,int *start)
{
    cursor=qBound(0,cursor,int(text.size()));
    int at=cursor;
    while(at>0 && identifierChar(text[at-1])) --at;
    if(start) *start=at;
    const auto word=text.mid(at,cursor-at);
    return !word.isEmpty() && identifierStart(word[0])?word:QString();
}

bool inCommandText(const QString &line,int cursor)
{
    bool quoted=false, block=false;
    for(int i=0;i<cursor;++i) {
        const QChar c=line[i], next=i+1<cursor?line[i+1]:QChar();
        if(block) {
            if(c==u'*' && next==u'/') { block=false; ++i; }
        } else if(quoted) {
            if(c==u'\\') ++i;
            else if(c==u'"') quoted=false;
        } else if(c==u'"') quoted=true;
        else if(c==u'/' && next==u'/') return false;
        else if(c==u'/' && next==u'*') { block=true; ++i; }
    }
    return !quoted && !block;
}

bool atStatementStart(const QString &text,int wordStart)
{
    int at=wordStart-1;
    while(at>=0 && text[at].isSpace()) --at;
    return at<0 || text[at]==QLatin1Char(';') || text[at]==QLatin1Char('{');
}

QString suggestion(const QString &text,const QStringList &history,const Vocabulary &vocabulary)
{
    if(text.trimmed().isEmpty()) return {};
    for(int i=history.size()-1;i>=0;--i)
        if(history[i].size()>text.size() && history[i].startsWith(text)) return history[i].mid(text.size());
    if(!inCommandText(text,text.size())) return {};
    int start=0;
    const auto word=wordBefore(text,text.size(),&start);
    // A finished word is left alone: "edges" is not the start of edgeswap_count.
    if(word.size()<2 || vocabulary.known(word)) return {};
    const bool statementStart=atStatementStart(text,start);
    const auto choices=vocabulary.complete(word,statementStart,1);
    if(choices.isEmpty()) return {};
    return choices.first().mid(word.size());
}

// ---- lexical check ----------------------------------------------------------

QVector<Issue> lint(const QString &text,const Vocabulary &vocabulary,int cursor)
{
    QVector<Issue> issues;
    const auto trimmed=text.trimmed();
    // `help ...` takes free text, which may contain any punctuation.
    if(trimmed.compare("help",Qt::CaseInsensitive)==0 ||
       trimmed.startsWith("help ",Qt::CaseInsensitive)) return issues;
    struct Open { QChar c; int at; };
    QVector<Open> stack;
    bool statementStart=true;
    auto closing=[](QChar c) { return c==QLatin1Char('(')?QLatin1Char(')'):c==QLatin1Char('[')?QLatin1Char(']'):QLatin1Char('}'); };
    int i=0;
    const int n=text.size();
    while(i<n) {
        const QChar c=text[i];
        if(c.isSpace()) { ++i; continue; }
        if(c==QLatin1Char('"')) {
            int j=i+1;
            while(j<n && text[j]!=QLatin1Char('"')) { if(text[j]==QLatin1Char('\\')) ++j; ++j; }
            if(j>=n) { issues<<Issue{i,n-i,Issue::Error,"Unterminated string: add the closing \""}; return issues; }
            i=j+1; statementStart=false; continue;
        }
        if(c==QLatin1Char('/') && i+1<n && text[i+1]==QLatin1Char('/')) break;
        if(c==QLatin1Char('/') && i+1<n && text[i+1]==QLatin1Char('*')) {
            const int end=text.indexOf("*/",i+2);
            if(end<0) { issues<<Issue{i,n-i,Issue::Warning,"Unclosed /* comment: the engine waits for */"}; break; }
            i=end+2; continue;
        }
        if(c==QLatin1Char('\'') && i+2<n && text[i+2]==QLatin1Char('\'')) { i+=3; statementStart=false; continue; }
        if(c==QLatin1Char('(') || c==QLatin1Char('[') || c==QLatin1Char('{')) {
            stack<<Open{c,i}; ++i; statementStart=c==QLatin1Char('{'); continue;
        }
        if(c==QLatin1Char(')') || c==QLatin1Char(']') || c==QLatin1Char('}')) {
            if(stack.isEmpty()) issues<<Issue{i,1,Issue::Error,QString("Unmatched '%1' has no opening bracket").arg(c)};
            else if(closing(stack.last().c)!=c) {
                issues<<Issue{i,1,Issue::Error,QString("'%1' closes '%2' opened at column %3; expected '%4'")
                    .arg(c).arg(stack.last().c).arg(stack.last().at+1).arg(closing(stack.last().c))};
                stack.removeLast();
            } else stack.removeLast();
            ++i; statementStart=false; continue;
        }
        if(c==QLatin1Char(';')) { ++i; statementStart=true; continue; }
        if(identifierStart(c)) {
            int j=i;
            while(j<n && identifierChar(text[j])) ++j;
            const auto word=text.mid(i,j-i);
            const bool typing=j==cursor && !vocabulary.complete(word,true,1).isEmpty();
            if(statementStart && !typing && !vocabulary.known(word)) {
                int k=j;
                while(k<n && text[k].isSpace()) ++k;
                const auto rest=text.mid(k,3);
                const bool assignment=rest.startsWith(":=") || rest.startsWith("::=") ||
                    (rest.startsWith('=') && !rest.startsWith("==")) || rest.startsWith("+=") ||
                    rest.startsWith("-=") || rest.startsWith("*=") || rest.startsWith("/=");
                if(!assignment) {
                    const auto nearest=vocabulary.closest(word);
                    QString message="Unrecognized command or name '"+word+"'";
                    if(!nearest.isEmpty()) message+="; did you mean "+nearest+"?";
                    issues<<Issue{i,int(word.size()),Issue::Warning,message};
                }
            }
            statementStart=false; i=j; continue;
        }
        statementStart=false; ++i;
    }
    for(const auto &open:stack)
        issues<<Issue{open.at,1,Issue::Warning,QString("Unclosed '%1': the engine will wait for more input (more>)").arg(open.c)};
    std::sort(issues.begin(),issues.end(),[](const Issue &a,const Issue &b){return a.start<b.start;});
    return issues;
}

bool hasError(const QVector<Issue> &issues)
{
    return std::any_of(issues.begin(),issues.end(),[](const Issue &i){return i.severity==Issue::Error;});
}

// ---- help requests ----------------------------------------------------------

HelpRequest classifyHelp(const QString &line,const HelpIndex &index,const Vocabulary &vocabulary)
{
    HelpRequest request;
    const auto trimmed=line.trimmed();
    if(trimmed.compare("help",Qt::CaseInsensitive)==0) { request.kind=HelpRequest::Overview; return request; }
    if(!trimmed.startsWith("help",Qt::CaseInsensitive) || trimmed.size()<5 || !trimmed[4].isSpace()) return request;
    const auto rest=trimmed.mid(5).trimmed();
    if(rest.isEmpty()) { request.kind=HelpRequest::Overview; return request; }
    const auto exact=index.topic(rest);
    if(!exact.isEmpty()) { request.kind=HelpRequest::Topic; request.topic=exact; return request; }
    const bool single=!rest.contains(QRegularExpression("\\s")) && !rest.endsWith('?');
    if(single && vocabulary.known(rest)) { request.kind=HelpRequest::Topic; request.topic=rest; return request; }
    if(single) {
        request.suggestions=index.similar(rest);
        if(!request.suggestions.isEmpty() || rest.size()<4) {
            request.kind=HelpRequest::Unknown; request.topic=rest; return request;
        }
    }
    request.kind=HelpRequest::Question;
    request.question=rest;
    return request;
}

LineKind classifyLine(const QString &line)
{
    static const QRegularExpression error("\\b(FATAL |SYNTAX |DATAFILE )?ERROR \\d+:");
    static const QRegularExpression warning("\\bWARNING \\d+:");
    if(line.startsWith("> ")) return LineKind::Echo;
    if(line.startsWith("[AI help failed")) return LineKind::Error;
    if(line.startsWith("[AI help")) return LineKind::Assistant;
    if(line.contains("ERROR") && error.match(line).hasMatch()) return LineKind::Error;
    if(line.startsWith("Error") || line.startsWith("Syntax error")) return LineKind::Error;
    if(line.contains("WARNING") && warning.match(line).hasMatch()) return LineKind::Warning;
    if(line.startsWith('[') && (line.contains(" not sent") || line.contains("refused"))) return LineKind::Error;
    if(line.startsWith("[help]") || line.startsWith("[Console]")) return LineKind::Note;
    return LineKind::Plain;
}

QString manualAnchor(const QString &directory,const QString &topic)
{
    static QMutex lock;
    static QString cachedDirectory;
    static QHash<QString,QString> anchors;
    QMutexLocker guard(&lock);
    if(cachedDirectory!=directory) {
        cachedDirectory=directory; anchors.clear();
        static const QRegularExpression name("name=\"([^\"]+)\"",QRegularExpression::CaseInsensitiveOption);
        const QDir dir(directory);
        // commands.htm first, so a command's own entry wins over a mention.
        auto files=dir.entryList({"*.htm"},QDir::Files,QDir::Name);
        files.removeAll("commands.htm"); files.prepend("commands.htm");
        for(const auto &file:files) {
            QFile page(dir.filePath(file));
            if(!page.open(QIODevice::ReadOnly)) continue;
            const auto html=QString::fromLatin1(page.readAll());
            for(auto it=name.globalMatch(html);it.hasNext();) {
                const auto anchor=it.next().captured(1);
                const auto key=anchor.toLower();
                if(!anchors.contains(key)) anchors[key]=file+'#'+anchor;
            }
        }
    }
    auto key=topic.trimmed().toLower();
    if(anchors.contains(key)) return anchors.value(key);
    key.replace(' ','_');
    if(anchors.contains(key)) return anchors.value(key);
    key.replace('_',"");
    return anchors.value(key);
}

// ---- AI help ----------------------------------------------------------------

QString aiSystemPrompt()
{
    return QStringLiteral(
        "You are the help assistant inside the command console of Surface Evolver 2.70a "
        "(Ken Brakke's program for minimizing surface energy under constraints), running in "
        "its Windows desktop GUI. The user types Evolver commands at the 'Enter command:' prompt.\n"
        "Rules:\n"
        "- Answer the user's question about Evolver commands, syntax, datafiles or the current model.\n"
        "- Rely on the reference entries supplied (they are the program's own help file). "
        "If they do not cover the question, say so and give your best general guidance, marked as unverified.\n"
        "- Never invent commands, toggles or keywords. Single-letter commands are case-sensitive (r and R differ).\n"
        "- Put every runnable command in single backticks on one line, e.g. `g 10` or `refine edges where length > 0.2`. "
        "Give the most useful command first.\n"
        "- Be concise: a short explanation, then at most a few commands. Plain text, no headings, no tables.\n"
        "- The engine computes all numbers; do not guess numerical results for the user's model.");
}

QString aiUserPrompt(const QString &question,const HelpIndex &index,const QJsonObject &state,
                     const QString &transcriptTail,const QStringList &userNames)
{
    QString prompt;
    prompt+="Reference entries from the Evolver help file (doc/evhelp.txt):\n";
    QStringList chosen=index.search(question,8);
    for(const auto &word:questionWords(question)) {
        const auto t=index.topic(word);
        if(!t.isEmpty() && !chosen.contains(t)) chosen.prepend(t);
    }
    int used=0;
    for(const auto &topic:chosen) {
        if(used>=10) break;
        auto body=index.entry(topic);
        if(body.size()>1500) body=body.left(1500)+"\n...";
        prompt+="\n=== "+topic+" ===\n"+body+'\n';
        ++used;
    }
    if(!used) prompt+="(no matching entries)\n";
    prompt+="\nSingle-letter commands:\n";
    for(const auto &topic:index.topics())
        if(topic.size()==1 && topic[0].isLetter()) prompt+="  "+topic+": "+index.summary(topic)+'\n';
    prompt+="\nCurrent engine state (published by the engine):\n";
    QJsonObject brief;
    for(const auto &key:{"model_present","datafile","representation","space_dimension","model_type",
                         "lagrange_order","total_energy","counts","bodies","quantities","parameters",
                         "constraints","boundaries","solver","working_directory"})
        if(state.contains(key)) brief.insert(key,state.value(key));
    auto stateText=QString::fromUtf8(QJsonDocument(brief).toJson(QJsonDocument::Compact));
    if(stateText.size()>5000) stateText=stateText.left(5000)+"...";
    prompt+=(brief.isEmpty()?QString("(no engine state published)"):stateText)+'\n';
    if(!userNames.isEmpty()) {
        auto names=userNames.mid(0,200);
        prompt+="\nNames defined by the loaded model: "+names.join(", ")+'\n';
    }
    auto tail=transcriptTail;
    if(tail.size()>4000) tail=tail.right(4000);
    prompt+="\nEnd of the console transcript:\n"+(tail.trimmed().isEmpty()?QString("(empty)"):tail)+'\n';
    prompt+="\nQuestion: "+question+'\n';
    return prompt;
}

QJsonObject geminiRequest(const QString &system,const QString &user)
{
    QJsonObject body;
    body["systemInstruction"]=QJsonObject{{"parts",QJsonArray{QJsonObject{{"text",system}}}}};
    body["contents"]=QJsonArray{QJsonObject{{"role","user"},{"parts",QJsonArray{QJsonObject{{"text",user}}}}}};
    body["generationConfig"]=QJsonObject{{"maxOutputTokens",1200},{"temperature",0.2}};
    return body;
}

QString geminiAnswer(const QByteArray &reply,QString *error)
{
    QJsonParseError parse;
    const auto document=QJsonDocument::fromJson(reply,&parse);
    if(parse.error!=QJsonParseError::NoError || !document.isObject()) {
        if(error) *error="the reply is not JSON";
        return {};
    }
    const auto root=document.object();
    if(root.contains("error")) {
        if(error) *error=root.value("error").toObject().value("message").toString("the service returned an error");
        return {};
    }
    const auto candidates=root.value("candidates").toArray();
    if(candidates.isEmpty()) {
        const auto blocked=root.value("promptFeedback").toObject().value("blockReason").toString();
        if(error) *error=blocked.isEmpty()?QString("the reply has no answer"):"the question was blocked ("+blocked+")";
        return {};
    }
    const auto first=candidates.first().toObject();
    QString answer;
    for(const auto &part:first.value("content").toObject().value("parts").toArray()) {
        const auto o=part.toObject();
        if(o.value("thought").toBool()) continue;
        answer+=o.value("text").toString();
    }
    answer=answer.trimmed();
    if(answer.isEmpty() && error) {
        const auto reason=first.value("finishReason").toString();
        *error=reason.isEmpty()?QString("the reply has no text"):"the answer stopped early ("+reason+")";
    }
    return answer;
}

QStringList codeSpans(const QString &answer)
{
    QStringList spans;
    auto add=[&](QString s) {
        s=s.trimmed();
        if(s.startsWith("Enter command:")) s=s.mid(14).trimmed();
        if(!s.isEmpty() && !s.contains('\n') && s.size()<=400 && !spans.contains(s)) spans<<s;
    };
    static const QRegularExpression fence("```[A-Za-z]*\\n(.*?)```",QRegularExpression::DotMatchesEverythingOption);
    QString rest=answer;
    for(auto it=fence.globalMatch(answer);it.hasNext();) {
        const auto match=it.next();
        for(const auto &line:match.captured(1).split('\n')) add(line);
        rest.replace(match.captured(0),QString());
    }
    static const QRegularExpression inline_("`([^`\\n]+)`");
    for(auto it=inline_.globalMatch(rest);it.hasNext();) add(it.next().captured(1));
    return spans;
}

} // namespace Console
