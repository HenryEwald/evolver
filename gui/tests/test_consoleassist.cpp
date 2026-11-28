#include "unit.h"
#include "console/assist.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>

namespace {

const char *sampleHelp=
    "evhelp.txt\nRun-time help file used by Surface Evolver.\n\n"
    "<-------------------- g ---------------------------->\n\n"
    "Single letter main command. Does one iteration step. Followed by a count.\n\n"
    "<-------------------- refine ---------------------------->\n\n"
    "Main prompt command. For subdividing sets of edges or facets. Syntax:\n  REFINE generator\n\n"
    "<-------------------- equiangulate ---------------------------->\n\n"
    "Main prompt command. Flips edges to improve triangles; see refine.\n\n"
    "<-------------------- aggregate functions ---------------------------->\n\n"
    "Max, min, sum and avg over generated elements.\n\n"
    "<-------------------- corona_state --------(MPI Evolver)---------------->\n\n"
    "Internal variable of the MPI version.\n";

} // namespace

UNIT_SUITE(consoleHelpIndex)
{
    Console::HelpIndex index;
    index.loadText(sampleHelp);
    u.check(index.topics().size()==5,"five entries are read from the headings");
    u.check(index.topic("REFINE")=="refine","topic lookup ignores case for words");
    u.check(index.topic("G").isEmpty() && index.topic("g")=="g","single letters are case-sensitive");
    u.check(index.topic("corona_state")=="corona_state","a heading's trailing MPI note is not part of the name");
    u.check(index.topic("aggregate functions")=="aggregate functions","multi-word topics are kept");
    u.check(index.summary("refine")=="Main prompt command.","summary is the entry's first sentence");
    u.check(index.similar("refin").value(0)=="refine","a misspelling finds the topic");
    u.check(index.similar("equiangulat").value(0)=="equiangulate","a truncated word finds the topic");
    u.check(index.search("how do I subdivide edges").value(0)=="refine","a question finds the entry that answers it ("+index.search("how do I subdivide edges").join(", ")+")");
    u.check(index.mentioning("refine").contains("equiangulate"),"entries that mention a topic are listed");
    // The real file the engine reads.
    Console::HelpIndex real;
    const bool loaded=real.load(QDir(QStringLiteral(EVOLVER_SOURCE_ROOT)).filePath("doc/evhelp.txt"));
    u.check(loaded && real.topics().size()>1000,"doc/evhelp.txt has over 1000 topics");
    u.check(!real.entry("refine").isEmpty() && !real.entry("a").isEmpty() && !real.entry("A").isEmpty(),
            "refine, a and A each have an entry");
}

UNIT_SUITE(consoleVocabulary)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    Console::Vocabulary v; v.setHelp(&index);
    u.check(Console::builtinKeywords().size()>700,"the engine keyword tables are compiled in");
    u.check(v.category("refine")=="command" && v.category("REFINE")=="command","keywords match in any case");
    u.check(v.category("autochop_length")=="variable","internal variables are known");
    u.check(v.category("sqrt")=="function","math functions are known");
    u.check(!v.known("my_proc"),"an unpublished name is unknown");
    u.check(v.setUserNames({"my_proc","Gap"}) && !v.setUserNames({"my_proc","Gap"}),"user names report a change once");
    u.check(v.category("my_proc")=="user","published model names are known");
    u.check(v.complete("refi",true).value(0)=="refine","statement start completes a command");
    u.check(v.complete("my_",false).value(0)=="my_proc","model names complete inside expressions");
    const auto all=v.complete({},true,-1,true);
    u.check(all.contains("replace_load") && all.contains("detorus") && all.contains("r") && all.contains("R"),
            "the compiled 2.70a catalog includes current commands and both cases of single letters");
    u.check(v.complete("replace_load",true,-1,true).contains("replace_load"),"explicit completion includes an exact match");
    u.check(v.closest("refien")=="refine","a transposition finds the nearest word");
}

UNIT_SUITE(consoleSuggestion)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    Console::Vocabulary v; v.setHelp(&index);
    const QStringList history={"g 10","refine edges where length > 0.3","g 5"};
    u.check(Console::suggestion("g",history,v)==" 5","the newest history entry that extends the line comes first");
    u.check(Console::suggestion("refine e",history,v)=="dges where length > 0.3","history completes a long line");
    u.check(Console::suggestion("equi",{},v)=="angulate","a keyword completes the word");
    u.check(Console::suggestion("print autoch",{},v)=="op_length","an expression completes an internal variable");
    u.check(Console::suggestion("",history,v).isEmpty(),"an empty line has no ghost");
    u.check(Console::suggestion("print \"refi",{},v).isEmpty(),"no ghost inside a string");
    int start=-1;
    u.check(Console::wordBefore("print x.refi",12,&start)=="refi" && start==8,"wordBefore finds the identifier");
    u.check(Console::atStatementStart("g 5; refi",5) && !Console::atStatementStart("print refi",6),
            "statement starts follow ; and the line start");
}

UNIT_SUITE(consoleLint)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    Console::Vocabulary v; v.setHelp(&index); v.setUserNames({"myproc"});
    u.check(Console::lint("g 10",v).isEmpty(),"a single-letter command is clean");
    u.check(Console::lint("refine edges where length > 0.2; g 5",v).isEmpty(),"two statements are clean");
    u.check(Console::lint("myproc",v).isEmpty(),"a published procedure is clean");
    u.check(Console::lint("newvar := 3",v).isEmpty(),"an assignment defines a new name");
    u.check(Console::lint("print \"a ) b\"",v).isEmpty(),"brackets inside a string are ignored");
    u.check(Console::lint("g 5 // trailing ) comment",v).isEmpty(),"a // comment ends the check");
    u.check(Console::lint("help how don't I (refine?",v).isEmpty(),"help text is free text");
    auto issues=Console::lint("refien edges",v);
    u.check(issues.size()==1 && issues[0].severity==Console::Issue::Warning && issues[0].start==0 &&
            issues[0].length==6 && issues[0].message.contains("did you mean refine"),
            "an unrecognized name gets an advisory spelling suggestion");
    issues=Console::lint("print (1+2]",v);
    u.check(Console::hasError(issues) && issues[0].start==10,"a mismatched bracket is an error at its column");
    issues=Console::lint("print 3)",v);
    u.check(Console::hasError(issues) && issues[0].start==7,"an unmatched close is an error");
    issues=Console::lint("print \"abc",v);
    u.check(Console::hasError(issues) && issues[0].start==6,"an unterminated string is an error");
    issues=Console::lint("foreach vertex vv do { print vv.x",v);
    u.check(!Console::hasError(issues) && issues.size()==1 && issues[0].severity==Console::Issue::Warning,
            "an unclosed brace is a warning: the engine asks for more");
}

UNIT_SUITE(consoleHelpRequests)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    Console::Vocabulary v; v.setHelp(&index);
    using K=Console::HelpRequest;
    u.check(Console::classifyHelp("g 10",index,v).kind==K::NotHelp,"a command is not help");
    u.check(Console::classifyHelp("helpme",index,v).kind==K::NotHelp,"helpme is not help");
    u.check(Console::classifyHelp("help",index,v).kind==K::Overview,"bare help is the overview");
    auto r=Console::classifyHelp("help Refine",index,v);
    u.check(r.kind==K::Topic && r.topic=="refine","help <topic> finds the canonical topic");
    r=Console::classifyHelp("help aggregate functions",index,v);
    u.check(r.kind==K::Topic,"a multi-word topic is a topic");
    r=Console::classifyHelp("help sqrt",index,v);
    u.check(r.kind==K::Topic,"a keyword without an entry is still a topic for the engine");
    r=Console::classifyHelp("help refin",index,v);
    u.check(r.kind==K::Unknown && r.suggestions.value(0)=="refine","a misspelt topic offers suggestions");
    r=Console::classifyHelp("help how do I make the mesh finer?",index,v);
    u.check(r.kind==K::Question && r.question=="how do I make the mesh finer?","words are a question");
    r=Console::classifyHelp("help qwertyuiop",index,v);
    u.check(r.kind==K::Question,"an unknown long word with no near topic goes to the assistant");
}

UNIT_SUITE(consoleTranscriptLines)
{
    using L=Console::LineKind;
    u.check(Console::classifyLine("> g 10")==L::Echo,"echoed commands");
    u.check(Console::classifyLine("ERROR 2033: Undefined variable foo")==L::Error,"engine errors");
    u.check(Console::classifyLine("SYNTAX ERROR 1001: bad token")==L::Error,"syntax errors");
    u.check(Console::classifyLine("WARNING 1059: volume constraint")==L::Warning,"engine warnings");
    u.check(Console::classifyLine("[Console not sent: the engine is busy | g]")==L::Error,"refused sends");
    u.check(Console::classifyLine("[AI help failed: timeout]")==L::Error,"failed AI help");
    u.check(Console::classifyLine("[AI help - model; advice]")==L::Assistant,"AI answers");
    u.check(Console::classifyLine("[help] Manual: doc/commands.htm#refine")==L::Note,"local help notes");
    u.check(Console::classifyLine("8. energy: 6.0000 area: 6.0000")==L::Plain,"ordinary output");
}

UNIT_SUITE(consoleAiShapes)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    QJsonObject state{{"model_present",true},{"total_energy","5.83"},{"secret_unrelated","x"}};
    const auto prompt=Console::aiUserPrompt("how do I subdivide edges?",index,state,"> g 10\n9. energy",{"myproc"});
    u.check(prompt.contains("=== refine ===") && prompt.contains("REFINE generator"),"matching help entries are fed");
    u.check(prompt.contains("\"total_energy\":\"5.83\"") && !prompt.contains("secret_unrelated"),
            "only selected state keys are fed");
    u.check(prompt.contains("g: ") && prompt.contains("> g 10") && prompt.contains("myproc"),
            "letters, transcript tail and model names are fed");
    u.check(prompt.trimmed().endsWith("Question: how do I subdivide edges?"),"the question comes last");
    const auto body=Console::geminiRequest("sys","user");
    u.check(body.value("systemInstruction").toObject().value("parts").toArray().at(0).toObject().value("text")=="sys" &&
            body.value("contents").toArray().at(0).toObject().value("role")=="user","request shape");
    QString error;
    const QByteArray reply=R"({"candidates":[{"content":{"parts":[{"text":"thinking","thought":true},{"text":"Use `refine edges where length > 0.2` then `g 10`."}]},"finishReason":"STOP"}]})";
    const auto answer=Console::geminiAnswer(reply,&error);
    u.check(answer=="Use `refine edges where length > 0.2` then `g 10`." && error.isEmpty(),"thought parts are dropped");
    u.check(Console::codeSpans(answer)==QStringList({"refine edges where length > 0.2","g 10"}),"code spans in order");
    u.check(Console::codeSpans("```\ng 5\nr\n```\nthen `g 5`")==QStringList({"g 5","r"}),"fenced lines, de-duplicated");
    Console::geminiAnswer(R"({"error":{"code":400,"message":"API key not valid."}})",&error);
    u.check(error=="API key not valid.","service errors are reported");
    error.clear(); Console::geminiAnswer("not json",&error);
    u.check(!error.isEmpty(),"a non-JSON reply is an error");
}

UNIT_SUITE(consoleManualAnchors)
{
    const auto doc=QDir(QStringLiteral(EVOLVER_SOURCE_ROOT)).filePath("doc");
    u.check(Console::manualAnchor(doc,"refine").startsWith("commands.htm#"),"refine has a commands.htm anchor");
    u.check(Console::manualAnchor(doc,"no_such_topic_xyz").isEmpty(),"unknown topics have no anchor");
}

UNIT_SUITE(consoleLintWhileTyping)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    Console::Vocabulary v; v.setHelp(&index);
    u.check(Console::lint("equi",v,4).isEmpty(),"a known word's prefix at the caret is not reported yet");
    u.check(!Console::lint("equi",v).isEmpty(),"the same prefix away from the caret is unknown");
    u.check(!Console::lint("zzzq",v,4).isEmpty(),"a word that begins nothing known is reported at once");
}

UNIT_SUITE(consoleSearchReal)
{
    Console::HelpIndex real;
    if(!real.load(QDir(QStringLiteral(EVOLVER_SOURCE_ROOT)).filePath("doc/evhelp.txt"))) { u.check(false,"doc/evhelp.txt loads"); return; }
    u.check(real.search("how do I subdivide the long edges?",4).contains("refine"),
            "subdividing long edges finds refine ("+real.search("how do I subdivide the long edges?",4).join(", ")+")");
    u.check(real.search("how do I fix the volume of a body",6).contains("body volume"),
            "fixing a body's volume finds body volume ("+real.search("how do I fix the volume of a body",6).join(", ")+")");
    u.check(real.search("turn on gravity",5).contains("gravity"),
            "gravity finds its entry ("+real.search("turn on gravity",5).join(", ")+")");
}

UNIT_SUITE(consoleSuggestionFinishedWord)
{
    Console::HelpIndex index; index.loadText(sampleHelp);
    Console::Vocabulary v; v.setHelp(&index);
    u.check(Console::suggestion("refine edges",{},v).isEmpty(),"a complete keyword gets no longer ghost");
}
