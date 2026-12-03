// D-221: the console's local aids, wired into the shell.  Every engine
// command still leaves through Shell::dispatch; help text and AI answers are
// printed as bracketed local notes and are never sent to the engine.
#include "../shell.h"
#include "../actions.h"
#include "../engine.h"
#include "aihelp.h"
#include "assist.h"
#include "consoleinput.h"
#include "../theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QInputDialog>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSettings>
#include <QStatusBar>
#include <QTextBlock>

namespace {

Console::HelpIndex &helpIndex()
{
    static Console::HelpIndex index;
    static bool loaded=false;
    if(!loaded) {
        loaded=true;
        const auto root=Actions::documentationRoot();
        if(!root.isEmpty()) index.load(QDir(root).filePath("evhelp.txt"));
    }
    return index;
}

QString categoryText(const QString &category)
{
    if(category=="command") return "a command keyword";
    if(category=="toggle") return "a toggle (turn it on or off by name)";
    if(category=="variable") return "an internal read/write variable";
    if(category=="function") return "a math function";
    if(category=="constant") return "a constant";
    if(category=="color") return "a color name";
    if(category=="datafile") return "a datafile keyword";
    if(category=="user") return "a name defined by the loaded model";
    if(category=="topic") return "a help topic";
    return {};
}

constexpr int transcriptTailBlocks=40;

// A verification run neither reads nor writes the user's saved history.
bool persistentHistory()
{
    static const bool persistent=[] {
        for(const auto &argument:QCoreApplication::arguments())
            if(argument.startsWith("--verify") || argument=="--author-fluid-templates") return false;
        return true;
    }();
    return persistent;
}

} // namespace

void Shell::setupConsoleAssist()
{
    consoleInput->vocabulary.setHelp(&helpIndex());
    QSettings settings("SurfaceEvolver","evolver-gui");
    if(persistentHistory()) consoleInput->setHistory(settings.value("console/history").toStringList());
    consoleInput->describe=[this](const QString &word) { return describeConsoleWord(word); };
    consoleInput->hintChanged=[this](const QString &text,int severity) {
        if(!consoleHint) return;
        consoleHint->setText(text.isEmpty()?QString("Ctrl+Space lists matches; Tab completes; Up/Down history; help <topic> or help <question>"):text);
        consoleHint->setProperty("severity",severity);
        const auto &tokens=Theme::tokens(Theme::current());
        const QColor colour=severity==1?tokens.error:severity==0?tokens.warning:tokens.mutedText;
        consoleHint->setStyleSheet("color: "+colour.name()+";");
    };
    consoleInput->hintChanged({},-1);
    new TranscriptHighlighter(transcript->document());
}

QString Shell::describeConsoleWord(const QString &word) const
{
    auto summary=helpIndex().summary(word);
    const auto category=consoleInput->vocabulary.category(word);
    if(category=="user" && engine) {
        for(const auto &item:engine->stateValues.value("symbols").toArray()) {
            const auto o=item.toObject();
            if(o.value("name").toString()==word) return "defined by the model ("+o.value("kind").toString().replace('_',' ')+")";
        }
        for(const auto &item:engine->stateValues.value("parameters").toArray())
            if(item.toObject().value("name").toString()==word) return "model parameter = "+item.toObject().value("value").toString();
        for(const auto &item:engine->stateValues.value("quantities").toArray())
            if(item.toObject().value("name").toString()==word) return "named quantity = "+item.toObject().value("value").toString();
    }
    if(!summary.isEmpty()) return summary;
    return categoryText(category);
}

void Shell::refreshConsoleVocabulary()
{
    if(!consoleInput) return;
    QStringList names;
    if(engine) {
        auto add=[&](const char *key) {
            for(const auto &item:engine->stateValues.value(key).toArray()) {
                const auto name=item.toObject().value("name").toString();
                if(!name.isEmpty() && !names.contains(name)) names<<name;
            }
        };
        for(const auto &letter:engine->stateValues.value("redefined_letters").toArray())
            names<<letter.toString();
        add("symbols"); add("parameters"); add("quantities"); add("constraints"); add("boundaries");
        names.append(engine->stateValues.value("extra_symbol_names").toString().split(u' ',Qt::SkipEmptyParts));
        names.removeDuplicates();
    }
    const bool changed=consoleInput->vocabulary.setUserNames(names);
    const bool main=!engine || engine->inputContext().isEmpty();
    if(consoleInput->assistEnabled()!=main) consoleInput->setAssistEnabled(main);
    else if(changed) consoleInput->refresh();
}

QString Shell::consoleTopicNote(const QString &topic) const
{
    QStringList lines;
    const auto category=consoleInput->vocabulary.category(topic);
    const auto description=categoryText(category);
    const auto canonical=helpIndex().topic(topic);
    if(canonical.isEmpty()) {
        lines<<"[help] "+topic+" has no entry in doc/evhelp.txt"+(description.isEmpty()?QString():"; it is "+description)+".";
        const auto said=describeConsoleWord(topic);
        if(!said.isEmpty() && said!=description) lines<<"[help] "+topic+": "+said;
    } else if(!description.isEmpty()) lines<<"[help] "+canonical+" is "+description+".";
    const auto anchor=Console::manualAnchor(Actions::documentationRoot(),canonical.isEmpty()?topic:canonical);
    if(!anchor.isEmpty()) lines<<"[help] Manual: doc/"+anchor+" (Help > Command help opens it)";
    const auto related=helpIndex().mentioning(canonical.isEmpty()?topic:canonical,6);
    if(!related.isEmpty()) lines<<"[help] Mentioned in: "+related.join(", ");
    const auto similar=helpIndex().similar(canonical.isEmpty()?topic:canonical,4);
    if(!similar.isEmpty()) lines<<"[help] Similar topics: "+similar.join(", ");
    lines<<"[help] Ask in words for more: help how do I use "+(canonical.isEmpty()?topic:canonical)+"?";
    return lines.join('\n');
}

void Shell::showConsoleTips()
{
    const QStringList tips={
        "[Console] Console aids (local to this window; the engine sees only the lines you send):",
        "[Console]   Ctrl+Space       list matching commands and names; arrows select, Tab or Enter inserts",
        "[Console]   Tab or Right     accept the gray suggestion (newest matching history, then keywords and model names)",
        "[Console]   Up / Down        browse earlier commands; text already typed filters them",
        "[Console]   Esc              dismiss a suggestion, then clear the line",
        "[Console]   red underline    unmatched bracket or quote; orange: unrecognized name or incomplete statement",
        "[Console]   help <topic>     the engine's help entry, then its manual anchor and related topics",
        "[Console]   help <question>  ask the AI assistant in words, e.g. help how do I refine only long edges?",
        "[Console]   Errors and warnings the engine prints are shown in red and orange.",
        "[Console]   right-click      the console: Scroll to end, Clear console; a History row: Run again, Copy command",
    };
    transcript->appendPlainText(tips.join('\n')+
        (AiHelp::apiKey().isEmpty()?QString("\n[Console]   AI help needs a Gemini API key: Help > AI help key..., or GEMINI_API_KEY."):QString()));
}

void Shell::editAiKey()
{
    bool ok=false;
    const auto current=AiHelp::apiKey();
    const auto key=QInputDialog::getText(this,"AI help key",
        "Gemini API key for help <question> in the console.\n"
        "Stored in your user settings on this computer only; leave empty to remove it.\n"
        "The GEMINI_API_KEY environment variable, when set, takes precedence.",
        QLineEdit::Password,current,&ok);
    if(!ok) return;
    AiHelp::setApiKey(key);
    statusBar()->showMessage(key.trimmed().isEmpty()?"AI help key removed":"AI help key saved",4000);
}

void Shell::submitConsoleLine()
{
    if(!engine) return;
    const auto text=input->text();
    const bool main=engine->inputContext().isEmpty();
    auto accepted=[this,&text] {
        consoleInput->remember(text);
        if(persistentHistory()) QSettings("SurfaceEvolver","evolver-gui").setValue("console/history",consoleInput->history());
        input->clear();
    };
    if(main && text.simplified().compare("help console",Qt::CaseInsensitive)==0) {
        accepted(); showConsoleTips(); return;
    }
    if(main) {
        const auto request=Console::classifyHelp(text,helpIndex(),consoleInput->vocabulary);
        switch(request.kind) {
        case Console::HelpRequest::Overview:
            if(dispatch(text,"Console")) { accepted(); consolePendingNote="[help] Console aids: type help console, or see Help > Console tips."; }
            return;
        case Console::HelpRequest::Topic:
            if(dispatch(text,"Console")) { accepted(); consolePendingNote=consoleTopicNote(request.topic); }
            return;
        case Console::HelpRequest::Unknown: {
            accepted();
            QStringList lines{"[help] No help topic is named '"+request.topic+"'."};
            if(!request.suggestions.isEmpty()) {
                lines<<"[help] Did you mean: "+request.suggestions.join(", ")+"?";
                for(const auto &s:request.suggestions.mid(0,3)) {
                    const auto summary=helpIndex().summary(s);
                    if(!summary.isEmpty()) lines<<"[help]   "+s+" - "+summary;
                }
                consoleInput->setSuggestion("help "+request.suggestions.first());
            }
            lines<<"[help] Ask a question in words with help <question>.";
            transcript->appendPlainText(lines.join('\n'));
            return;
        }
        case Console::HelpRequest::Question:
            accepted();
            askConsoleAi(request.question);
            return;
        case Console::HelpRequest::NotHelp: break;
        }
    }
    // A line the check flags is still sent: the engine is the authority and
    // reports its own error, which the transcript then shows in red.
    if(dispatch(text,main?QString("Console"):"Reply ("+engine->inputContext()+")")) {
        if(main) accepted(); else input->clear();
    }
}

void Shell::consoleCommandFinished()
{
    refreshConsoleVocabulary();
    if(consolePendingNote.isEmpty()) return;
    transcript->appendPlainText(consolePendingNote);
    consolePendingNote.clear();
}

void Shell::askConsoleAi(const QString &question)
{
    auto &index=helpIndex();
    if(AiHelp::apiKey().isEmpty()) {
        QStringList lines{"[help] AI help needs a Gemini API key: Help > AI help key..., or set GEMINI_API_KEY."};
        const auto matches=index.search(question,5);
        if(!matches.isEmpty()) lines<<"[help] Help topics that match your question:";
        for(const auto &m:matches) lines<<"[help]   "+m+" - "+index.summary(m);
        transcript->appendPlainText(lines.join('\n'));
        return;
    }
    if(!aiHelp) aiHelp=new AiHelp(this);
    transcript->appendPlainText("[AI help] Asking "+AiHelp::model()+": "+question+
        " (sends the question, matching help entries, published model state and recent console text to Google)");
    // The end of the transcript, so "why did that fail?" has its subject.
    QStringList tail;
    auto block=transcript->document()->lastBlock();
    for(int n=0;n<transcriptTailBlocks && block.isValid();++n,block=block.previous()) tail.prepend(block.text());
    if(!tail.isEmpty()) tail.removeLast();   // the "Asking" line itself
    const auto prompt=Console::aiUserPrompt(question,index,engine?engine->stateValues:QJsonObject(),
                                            tail.join('\n'),consoleInput->vocabulary.userNames());
    const auto model=AiHelp::model();
    aiHelp->ask(Console::aiSystemPrompt(),prompt,[this,model](const QString &answer,const QString &error) {
        if(!error.isEmpty()) {
            transcript->appendPlainText("[AI help failed: "+error+"]");
            return;
        }
        transcript->appendPlainText("[AI help - "+model+"; advice, not engine output: check a command before you run it]\n"+
                                    answer+"\n[end AI help]");
        // The first suggested command the check accepts is offered on the
        // empty command line; Tab inserts it, Enter then sends it as usual.
        for(const auto &span:Console::codeSpans(answer)) {
            if(span.startsWith("help",Qt::CaseInsensitive)) continue;
            if(!Console::lint(span,consoleInput->vocabulary).isEmpty()) continue;
            if(input->text().isEmpty()) consoleInput->setSuggestion(span);
            break;
        }
    });
}
