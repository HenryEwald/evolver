// Editor math view Task 7: see mathedit.h. Typing is linear inside a slot,
// as in Desmos (plan "Equation tools"): the root, a group's inside, a call
// argument, a numerator, a denominator and an exponent. An edit that would
// leave its slot in Evolver's grammar (src/command.yac 198-213: x^2+1 is
// (x^2)+1) wraps the slot in parentheses instead, so the structure the user
// sees is the structure the text has.
#include "ide/mathedit.h"

#include <QStringList>

#include <algorithm>
#include <cstdlib>

namespace Ide {
namespace {

using Kind=MathNode::Kind;

bool isLeaf(Kind k) { return k==Kind::Number || k==Kind::Name; }
bool isPower(const MathNode &n) { return n.kind==Kind::Binary && n.children.size()==2 && (n.text==u"^" || n.text==u"**"); }
bool isFraction(const MathNode &n) { return n.kind==Kind::Binary && n.children.size()==2 && n.text==u"/"; }

struct Links { QVector<int> parent, slot; };

Links links(const MathTree &t)
{
    Links l; l.parent.fill(-1,t.nodes.size()); l.slot.fill(-1,t.nodes.size());
    for(int i=0;i<t.nodes.size();++i)
        for(int k=0;k<t.nodes[i].children.size();++k) { l.parent[t.nodes[i].children[k]]=i; l.slot[t.nodes[i].children[k]]=k; }
    return l;
}

bool isSlot(const MathTree &t,const Links &l,int i)
{
    const int p=l.parent[i];
    if(p<0) return true;
    const MathNode &n=t.nodes[p];
    return n.kind==Kind::Group || n.kind==Kind::Call || isFraction(n) || (isPower(n) && l.slot[i]==1);
}

int slotOf(const MathTree &t,const Links &l,int i)
{
    while(!isSlot(t,l,i)) i=l.parent[i];
    return i;
}

// The leaf offsets the layout shows (mathlayout.cpp name()): a Greek head is one glyph.
QVector<int> leafOffsets(const MathNode &n)
{
    static const QStringList greek{"alpha","beta","gamma","delta","epsilon","zeta","eta","theta","iota","kappa",
        "lambda","mu","nu","xi","omicron","pi","rho","sigma","tau","upsilon","phi","chi","psi","omega"};
    QVector<int> out;
    if(n.kind==Kind::Name) {
        int split=int(n.text.size());
        while(split>0 && n.text[split-1].isDigit()) --split;
        QString head=n.text.left(split);
        if(split==int(n.text.size()) || split==0 || (head.size()>1 && !greek.contains(head))) head=n.text;
        if(greek.contains(head)) {
            out<<0<<int(head.size());
            for(int k=int(head.size())+1;k<=n.text.size();++k) out<<k;
            return out;
        }
    }
    for(int k=0;k<=n.text.size();++k) out<<k;
    return out;
}

struct Stop { int node=-1, offset=0, column=0, slot=-1; };

void collect(const MathTree &t,const Links &l,int i,QVector<Stop> &out)
{
    const MathNode &n=t.nodes[i];
    const int s=slotOf(t,l,i);
    if(isLeaf(n.kind)) { for(int k:leafOffsets(n)) out<<Stop{i,k,n.begin+k,s}; return; }
    out<<Stop{i,0,n.begin,s};
    for(int c:n.children) collect(t,l,c,out);
    out<<Stop{i,1,n.end,s};
}

QVector<Stop> stopsOf(const MathTree &t,const Links &l)
{
    QVector<Stop> out;
    if(t.ok()) collect(t,l,t.root,out);
    return out;
}

// Of carets at one column, an empty slot first, then a leaf the caret is
// inside, then any leaf, then the innermost compound edge.
int representative(const MathTree &t,const QVector<Stop> &stops,const QVector<int> &run)
{
    int best=-1, bestRank=99;
    for(int k:run) {
        const MathNode &n=t.nodes[stops[k].node];
        const int rank=isLeaf(n.kind) ? (n.text.isEmpty() ? 0 : stops[k].offset<n.text.size() ? 1 : 2)
                                      : (stops[k].offset==1 ? 3 : 4);
        if(rank<bestRank || (rank==4 && bestRank==4)) { best=k; bestRank=rank; }
    }
    return best;
}

MathCaret caretOf(const MathTree &t,const Stop &s) { return {mathPath(t,s.node),s.offset}; }

int findStop(const MathTree &t,const QVector<Stop> &stops,const MathCaret &c)
{
    const int node=mathNodeAt(t,c.path);
    if(node<0) return -1;
    const bool leaf=isLeaf(t.nodes[node].kind);
    for(int k=0;k<stops.size();++k)
        if(stops[k].node==node && (leaf ? stops[k].offset==c.offset : stops[k].offset==(c.offset>0 ? 1 : 0))) return k;
    return -1;
}

// The caret standing for stop k: the representative of its column in its slot.
MathCaret normalised(const MathTree &t,const QVector<Stop> &stops,int k)
{
    QVector<int> run;
    for(int j=0;j<stops.size();++j)
        if(stops[j].column==stops[k].column && stops[j].slot==stops[k].slot) run<<j;
    return caretOf(t,stops[representative(t,stops,run)]);
}

MathCaret endOf(const MathTree &t,const Links &l,int node)
{
    const QVector<Stop> stops=stopsOf(t,l);
    const MathNode &n=t.nodes[node];
    const int offset=isLeaf(n.kind) ? int(n.text.size()) : 1;
    for(int k=0;k<stops.size();++k) if(stops[k].node==node && stops[k].offset==offset) return normalised(t,stops,k);
    return {mathPath(t,node),offset};
}

// want: a node the draft must hold (an inserted template), begin -1 for any begin.
struct Want { bool on=false; Kind kind=Kind::Name; QString text; int begin=-1, end=0; };
struct Candidate { QString text; QVector<int> holes; int column=0; Want want; };

// Replaces [b, e) and moves the empty slots after it; slots inside it go.
Candidate splice(const QString &text,const QVector<int> &holes,int b,int e,const QString &r)
{
    Candidate c;
    c.text=text.left(b)+r+text.mid(e);
    const int delta=int(r.size())-(e-b);
    for(int h:holes) {
        if(h<b) c.holes<<h;
        else if(h>=e) c.holes<<h+delta;
    }
    return c;
}

void addHole(Candidate &c,int at)
{
    if(!c.holes.contains(at)) c.holes<<at;
    std::sort(c.holes.begin(),c.holes.end());
}

MathEditResult accept(const Candidate &c,const MathTree &draft)
{
    MathEditResult r;
    r.text=c.text; r.caret=caretFromColumn(draft,c.column); r.ok=true; r.tree=draft;
    return r;
}

MathEditResult stay(const MathTree &t,const MathCaret &c)
{
    MathEditResult r; r.text=t.source; r.caret=c; r.ok=true; r.tree=t;
    return r;
}

bool sign(QChar q) { return q==u'-' || q==u'+'; }

// The first candidate whose draft parses with the caret's slot intact. An
// edit that would leave its slot (src/command.yac 198-213) wraps the slot in
// parentheses; text beside a compound node must not merge into it.
MathEditResult settle(const MathTree &t,const Links &l,int node,const MathCaret &caret,const QVector<Candidate> &candidates)
{
    const MathNode &n=t.nodes[node];
    const bool leaf=isLeaf(n.kind);
    const QString text=t.source;
    const int slot=slotOf(t,l,node);
    const QVector<int> slotPath=mathPath(t,slot);
    auto fits=[&](const MathTree &d,int b,int e) {
        const int k=mathNodeAt(d,slotPath);
        return k>=0 && d.nodes[k].begin==b && d.nodes[k].end==e;
    };
    for(Candidate c:candidates) {
        MathTree d=mathDraft(c.text,c.holes);
        if(!d.ok()) continue;
        const int delta=int(c.text.size()-text.size());
        bool wrapped=false;
        if(slot!=t.root) {
            const int sb=t.nodes[slot].begin, se=t.nodes[slot].end+delta;
            if(!fits(d,sb,se)) {
                Candidate w;
                w.text=c.text.left(sb)+QStringLiteral("(")+c.text.mid(sb,se-sb)+QStringLiteral(")")+c.text.mid(se);
                for(int h:c.holes) w.holes<<(h<sb ? h : h<=se ? h+1 : h+2);
                w.column=c.column+1; w.want=c.want;
                d=mathDraft(w.text,w.holes);
                if(!d.ok() || !fits(d,sb,se+2)) continue;
                c=w; wrapped=true;
            }
        }
        if(!leaf) {
            // Text typed beside a compound node must not merge into it (x^2 then 3 is not x^23).
            const int shift=(wrapped ? 1 : 0)+(caret.offset>0 ? 0 : delta);
            bool kept=false;
            for(const MathNode &m:d.nodes) kept=kept || (m.kind==n.kind && m.begin==n.begin+shift && m.end==n.end+shift);
            if(!kept) continue;
        }
        if(c.want.on) {
            // A template is one node of the draft, not part of a longer name or call.
            const int s=wrapped ? 1 : 0;
            bool found=false;
            for(const MathNode &m:d.nodes)
                found=found || (m.kind==c.want.kind && m.end==c.want.end+s && (c.want.begin<0 || m.begin==c.want.begin+s) &&
                                (c.want.text.isEmpty() || m.text==c.want.text));
            if(!found) continue;
        }
        return accept(c,d);
    }
    return {};
}

}

QVector<int> mathPath(const MathTree &t,int node)
{
    QVector<int> path;
    if(!t.ok() || node<0 || node>=t.nodes.size()) return path;
    const Links l=links(t);
    for(int i=node;l.parent[i]>=0;i=l.parent[i]) path.prepend(l.slot[i]);
    return path;
}

int mathNodeAt(const MathTree &t,const QVector<int> &path)
{
    if(!t.ok()) return -1;
    int i=t.root;
    for(int k:path) {
        if(k<0 || k>=t.nodes[i].children.size()) return -1;
        i=t.nodes[i].children[k];
    }
    return i;
}

bool isMathHole(const MathTree &t,int node)
{
    return node>=0 && node<t.nodes.size() && t.nodes[node].kind==Kind::Name && t.nodes[node].text.isEmpty();
}

QVector<int> mathHoles(const MathTree &t)
{
    QVector<int> out;
    for(int i=0;i<t.nodes.size();++i) if(isMathHole(t,i)) out<<t.nodes[i].begin;
    std::sort(out.begin(),out.end());
    return out;
}

// Each empty slot is parsed as a placeholder name " _h " and then mapped back
// to a zero-width Name node, so print() returns `text` exactly.
MathTree mathDraft(QStringView text,const QVector<int> &holesIn)
{
    QVector<int> holes=holesIn;
    std::sort(holes.begin(),holes.end());
    holes.erase(std::unique(holes.begin(),holes.end()),holes.end());
    if(holes.isEmpty()) return MathTree::parse(text);
    MathTree out; out.source=text.toString();
    if(holes.first()<0 || holes.last()>text.size()) return out;
    constexpr int L=4;
    QString padded; QVector<int> starts; int at=0;
    for(int h:holes) { padded+=text.mid(at,h-at); starts<<int(padded.size()); padded+=QStringLiteral(" _h "); at=h; }
    padded+=text.mid(at);
    MathTree p=MathTree::parse(padded);
    if(!p.ok()) return out;
    auto map=[&](int pos) {
        int shift=0;
        for(int i=0;i<starts.size();++i) {
            if(pos>=starts[i]+L) shift+=L;
            else if(pos>starts[i]) return holes[i];
            else break;
        }
        return pos-shift;
    };
    int found=0;
    for(MathNode &n:p.nodes) {
        bool mark=false;
        for(int s:starts) mark=mark || (n.kind==Kind::Name && n.begin==s+1 && n.end==s+3);
        n.begin=map(n.begin); n.end=map(n.end);
        if(mark) { n.text.clear(); n.edited=false; ++found; }
    }
    if(found!=holes.size()) return out;
    out.nodes=p.nodes; out.root=p.root;
    return out;
}

int columnFromCaret(const MathTree &t,const MathCaret &c)
{
    const int node=mathNodeAt(t,c.path);
    if(node<0) return 0;
    const MathNode &n=t.nodes[node];
    if(isLeaf(n.kind)) return std::clamp(n.begin+c.offset,n.begin,n.end);
    return c.offset>0 ? n.end : n.begin;
}

MathCaret caretFromColumn(const MathTree &t,int column)
{
    if(!t.ok()) return {};
    const QVector<Stop> stops=stopsOf(t,links(t));
    int best=-1;
    for(int k=0;k<stops.size();++k)
        if(best<0 || std::abs(stops[k].column-column)<std::abs(stops[best].column-column)) best=k;
    QVector<int> run;
    for(int k=0;k<stops.size();++k) if(stops[k].column==stops[best].column) run<<k;
    return caretOf(t,stops[representative(t,stops,run)]);
}

MathCaret mathMove(const MathTree &t,const MathCaret &caret,int dx,int dy)
{
    if(!t.ok()) return caret;
    const Links l=links(t);
    const int node=mathNodeAt(t,caret.path);
    if(node<0) return caretFromColumn(t,0);
    if(dy!=0) {
        // Up from a denominator or a base, down from a numerator or an exponent.
        for(int cur=node;l.parent[cur]>=0;cur=l.parent[cur]) {
            const MathNode &p=t.nodes[l.parent[cur]];
            const int k=l.slot[cur];
            int target=-1;
            if(isFraction(p) && ((dy<0 && k==1) || (dy>0 && k==0))) target=p.children[1-k];
            if(isPower(p) && ((dy<0 && k==0) || (dy>0 && k==1))) target=p.children[1-k];
            if(target>=0) return endOf(t,l,target);
        }
        return caret;
    }
    if(dx==0) return caret;
    const QVector<Stop> stops=stopsOf(t,l);
    int cur=findStop(t,stops,caret);
    if(cur<0) cur=findStop(t,stops,caretFromColumn(t,columnFromCaret(t,caret)));
    if(cur<0) return caret;
    const int step=dx>0 ? 1 : -1;
    for(int k=cur+step;k>=0 && k<stops.size();k+=step)
        if(stops[k].column!=stops[cur].column || stops[k].slot!=stops[cur].slot) return normalised(t,stops,k);
    return caret;      // the edge: the caller leaves the field
}

MathEditResult mathInsert(const MathTree &t,const MathCaret &caret,QStringView typed)
{
    if(!t.ok() || typed.isEmpty()) return {};
    const Links l=links(t);
    const int node=mathNodeAt(t,caret.path);
    if(node<0) return {};
    const bool hole=isMathHole(t,node);
    const int col=columnFromCaret(t,caret);
    const QString text=t.source, s=typed.toString();
    const QVector<int> holes=mathHoles(t);

    // `)` steps out of the innermost group or call around the caret.
    if(s==u")") {
        for(int p=l.parent[node];p>=0;p=l.parent[p])
            if(t.nodes[p].kind==Kind::Group || t.nodes[p].kind==Kind::Call) return stay(t,{mathPath(t,p),1});
        return {};
    }
    QVector<Candidate> candidates;
    const bool operand=std::all_of(s.begin(),s.end(),[](QChar q) { return q.isLetterOrNumber() || q==u'_' || q==u'.'; });
    if(s==u"(") {
        // Pairs with an empty slot inside; after sqrt or abs it is that call.
        QVector<int> h=holes; h.removeAll(col);
        Candidate c=splice(text,h,col,col,QStringLiteral("()"));
        addHole(c,col+1); c.column=col+1;
        candidates<<c;
    } else if(operand) {
        QVector<int> h=holes; if(hole) h.removeAll(col);
        Candidate c=splice(text,h,col,col,s); c.column=col+int(s.size());
        candidates<<c;
    } else {
        // An operator opens an empty right operand unless one follows already.
        QString ins=s;
        if(col>0 && sign(text[col-1]) && sign(s[0])) ins.prepend(u' ');   // never ++ or --
        Candidate plain=splice(text,holes,col,col,ins); plain.column=col+int(ins.size());
        Candidate open=plain; addHole(open,plain.column);
        candidates<<open<<plain;
    }
    return settle(t,l,node,caret,candidates);
}

// Task 8: a template is spliced at the caret (replacing an empty slot there)
// and settled like typed text. Fraction and power after an operand are the
// keys `/` and `^` (the previous operand becomes the numerator or base).
MathEditResult mathInsertTemplate(const MathTree &t,const MathCaret &caret,const MathTemplate &m)
{
    if(!t.ok()) return {};
    const int node=mathNodeAt(t,caret.path);
    if(node<0) return {};
    const bool hole=isMathHole(t,node);
    using T=MathTemplate::Kind;
    if(m.kind==T::Operator) return m.text.isEmpty() ? MathEditResult{} : mathInsert(t,caret,m.text);
    if(!hole && (m.kind==T::Fraction || m.kind==T::Power)) return mathInsert(t,caret,m.kind==T::Fraction ? u"/" : u"^");
    if((m.kind==T::Call || m.kind==T::Symbol) && m.text.isEmpty()) return {};

    // The template's text, its empty slots and the caret, relative to its start.
    QString body; QVector<int> rel; int at=0; Want want; want.on=true;
    const int len=int(m.text.size());
    switch(m.kind) {
    case T::Fraction: case T::Power:
        body=m.kind==T::Fraction ? QStringLiteral("/") : QStringLiteral("^"); rel={0,1}; at=0;
        want.kind=Kind::Binary; want.text=body; want.begin=0; want.end=1;
        break;
    case T::Call:
        body=m.text+QStringLiteral("()"); rel={len+1}; at=len+1;
        want.kind=Kind::Call; want.text=m.text; want.begin=0; want.end=len+2;
        break;
    case T::Group:
        body=QStringLiteral("()"); rel={1}; at=1;
        want.kind=Kind::Group; want.begin=0; want.end=2;
        break;
    case T::Symbol:
        body=m.text; at=len;
        want.kind=Kind::Name; want.text=m.text; want.begin=0; want.end=len;
        break;
    case T::Conditional:
        // The previous operand is the condition, as `/` takes the numerator.
        if(hole) { body=QStringLiteral(" ?  : "); rel={0,3,6}; at=0; }
        else { body=QStringLiteral(" ?  : "); rel={3,6}; at=3; }
        want.kind=Kind::Conditional; want.end=6;
        break;
    case T::Operator: return {};
    }

    const Links l=links(t);
    const int col=columnFromCaret(t,caret);
    QVector<int> holes=mathHoles(t);
    if(hole) holes.removeAll(col);
    auto make=[&](const QString &before,const QString &after,int pos) {
        Candidate c=splice(t.source,holes,pos,pos,before+body+after);
        const int b=pos+int(before.size());
        for(int r:rel) addHole(c,b+r);
        c.column=b+at; c.want=want;
        if(c.want.begin>=0) c.want.begin+=b;
        c.want.end+=b;
        return c;
    };
    QVector<Candidate> candidates{make({},{},col)};
    // Beside an operand an operand template gets a product, never a longer name.
    const bool operand=m.kind==T::Call || m.kind==T::Group || m.kind==T::Symbol;
    if(!hole && operand) candidates<<make(QStringLiteral("*"),{},col)<<make({},QStringLiteral("*"),col);
    // Mid-chain (x+1 with the caret after x) the conditional goes at the end
    // of the caret's slot: the whole slot is the condition.
    // A slot that is itself a conditional (x ? 1 : 2) gets no second one at its end.
    if(!hole && m.kind==T::Conditional) {
        const MathNode &slot=t.nodes[slotOf(t,l,node)];
        if(slot.kind!=Kind::Conditional && slot.end!=col) candidates<<make({},{},slot.end);
    }
    return settle(t,l,node,caret,candidates);
}

MathKey mathKeyAction(const MathTree &t,const MathCaret &caret,QStringView typed)
{
    if(!t.ok() || typed.isEmpty()) return MathKey::Ignore;
    const int column=columnFromCaret(t,caret);
    const MathNode &root=t.nodes[t.root];
    // A caret in an empty slot is inside the field wherever the slot is
    // (column 0 after Backspace from x, x*1 or x/2 too).
    const bool inSlot=isMathHole(t,mathNodeAt(t,caret.path));
    const bool draft=!mathHoles(t).isEmpty();
    const bool edge=!inSlot && (column<=root.begin || (!draft && column>=root.end));
    if(typed.trimmed().isEmpty()) return edge ? MathKey::Editor : MathKey::Ignore;
    if(mathInsert(t,caret,typed).ok) return MathKey::Edit;
    return edge ? MathKey::Editor : MathKey::Ignore;
}

MathEditResult mathBackspace(const MathTree &t,const MathCaret &caret)
{
    if(!t.ok()) return {};
    const Links l=links(t);
    const int node=mathNodeAt(t,caret.path);
    if(node<0) return {};
    const MathNode &n=t.nodes[node];
    const bool leaf=isLeaf(n.kind);
    const int col=columnFromCaret(t,caret);
    const QString text=t.source;
    const QVector<int> holes=mathHoles(t);
    QVector<Candidate> candidates;

    if(isMathHole(t,node)) {
        // An empty slot takes the structure that opened it: 1/□ is 1, x+□ is x.
        const int p=l.parent[node];
        if(p<0) return {};
        const MathNode &pn=t.nodes[p];
        const int k=l.slot[node];
        QVector<int> h=holes; h.removeAll(col);
        Candidate c;
        if((pn.kind==Kind::Binary || pn.kind==Kind::Relation) && pn.children.size()==2) {
            const MathNode &other=t.nodes[pn.children[1-k]];
            if(k==1) { c=splice(text,h,other.end,col,{}); c.column=other.end; }
            else { c=splice(text,h,col,other.begin,{}); c.column=col; }
        } else if(pn.kind==Kind::Unary || ((pn.kind==Kind::Group || pn.kind==Kind::Call) && pn.children.size()==1)) {
            c=splice(text,h,pn.begin,pn.end,{}); addHole(c,pn.begin); c.column=pn.begin;
        } else {
            return {};
        }
        candidates<<c;
    } else if(leaf && caret.offset>0) {
        Candidate c=splice(text,holes,col-1,col,{}); c.column=col-1;
        Candidate emptied=c; addHole(emptied,col-1);
        candidates<<c<<emptied;
    } else if(!leaf && caret.offset>0) {
        // Backspace into a fraction removes it and keeps its numerator; into
        // any other structure it moves to the end of its last part.
        if(isFraction(n)) {
            const MathNode &num=t.nodes[n.children[0]];
            const QString keep=text.mid(num.begin,num.end-num.begin);
            QVector<int> h;
            for(int x:holes) {
                if(x<n.begin) h<<x;
                else if(x>=num.begin && x<=num.end) h<<x-(num.begin-n.begin);
                else if(x>=n.end) h<<x-(n.end-n.begin)+int(keep.size());
            }
            Candidate c; c.text=text.left(n.begin)+keep+text.mid(n.end); c.holes=h; c.column=n.begin+int(keep.size());
            candidates<<c;
        } else if(!n.children.isEmpty()) {
            return stay(t,endOf(t,l,n.children.last()));
        }
    } else {
        // At the start of a slot: out of an exponent or denominator, or unwrap a group or one-argument call.
        const int s=slotOf(t,l,node), p=l.parent[s];
        if(p>=0 && col==t.nodes[s].begin) {
            const MathNode &pn=t.nodes[p];
            const int k=l.slot[s];
            if((isFraction(pn) || isPower(pn)) && k==1) return stay(t,endOf(t,l,pn.children[0]));
            if(pn.kind==Kind::Call && k>0) return stay(t,endOf(t,l,pn.children[k-1]));
            if(pn.kind==Kind::Group || (pn.kind==Kind::Call && pn.children.size()==1)) {
                const MathNode &in=t.nodes[s];
                const QString keep=text.mid(in.begin,in.end-in.begin);
                QVector<int> h;
                for(int x:holes) {
                    if(x<pn.begin) h<<x;
                    else if(x>=in.begin && x<=in.end) h<<x-(in.begin-pn.begin);
                    else if(x>=pn.end) h<<x-(pn.end-pn.begin)+int(keep.size());
                }
                Candidate c; c.text=text.left(pn.begin)+keep+text.mid(pn.end); c.holes=h; c.column=pn.begin;
                candidates<<c;
            }
        }
        // At the start of a right operand, deleting the operator would join two
        // operands into one token (a+b -> ab, 2+3 -> 23): step to the end of
        // the left operand instead. The operator goes once the right side is empty.
        if(candidates.isEmpty()) {
            for(int cur=node;l.parent[cur]>=0 && t.nodes[cur].begin==col;cur=l.parent[cur]) {
                const MathNode &pn=t.nodes[l.parent[cur]];
                if((pn.kind==Kind::Binary || pn.kind==Kind::Relation) && pn.children.size()==2 && l.slot[cur]==1)
                    return stay(t,endOf(t,l,pn.children[0]));
            }
        }
        if(candidates.isEmpty()) {
            if(col<=0) return {};
            Candidate c=splice(text,holes,col-1,col,{}); c.column=col-1;
            Candidate emptied=c; addHole(emptied,col-1);
            candidates<<c<<emptied;
        }
    }
    for(const Candidate &c:candidates) {
        const MathTree d=mathDraft(c.text,c.holes);
        if(d.ok()) return accept(c,d);
    }
    return {};
}

}
