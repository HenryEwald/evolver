#include "unit.h"
#include "authoring/programsource.h"
#include "authoring/sourceimport.h"
using namespace Authoring;

UNIT_SUITE(programOperands)
{
    auto verify=[&](const QByteArray &source,const QString &expected=QString()) {
        const auto parsed=importProgramText(source);
        const auto diagnostics=parsed.program.validate();
        QStringList errors;
        for(const auto &d: diagnostics) if(d.severity==Diagnostic::Error) errors<<d.code;
        u.check(parsed.valid && parsed.opaque.isEmpty() &&
                (expected.isEmpty()?errors.isEmpty():errors.contains(expected)),
                QString::fromUtf8(source)+" -> "+errors.join(", "));
    };
    verify("num21 := 0\nnum21 := sprintf \"%d\", 4\n","string_into_number");
    verify("vv_21z := eprint 4 + 1\nprint sqrt(eprint 4)\nprint -eprint 3\nprint eprint 2^3\n");
    verify("print eprint 7 >> \"kept.txt\"\nwhile eprint (1 < 0) do print 3\n{ print 1 } eprint 2\n");
    verify("printf \"%d\", 1, 2\n","format_arity");
    verify("binary_printf \"%d%d\", 65\n","binary_arity");
    verify("w21 := warning_messages\nprintf \"%s\", warning_messages\nerrprintf \"%s\", transform_expr\n");
    verify("print sprintf \"%s\", sprintf \"%d\", 5\nprint sprintf \"%s\", evolver_version\n");
    verify("print sprintf \"%s\", 3\n","sprintf_argument");
    verify("printf \"%s %d\", sprintf \"%d\", 3, 4\n","sprintf_arity");
    const QByteArray rejected="q21 := \"a\"\nq21 := 7\n";
    verify(rejected,"number_into_string");
    u.check(importProgramText(rejected).program.stringVariables()==QStringList{"q21"},
            "ERROR 6002 preserves a string variable");
    const QByteArray matrix="define leftarray real[2][3]\ndefine rightarray real[3][2]\n";
    verify(matrix+"print leftarray[2]\n");
    verify(matrix+"print 1 + leftarray[1][4]\n","array_bound");
    verify(matrix+"print leftarray[0]\n","array_index_positive");
    verify(matrix+"print leftarray[3]\n","array_bound");
    verify(matrix+"print leftarray[1][1][1]\n","array_indexes");
    verify(matrix+"leftarray[1][4] := 5\n","array_bound");
    verify(matrix+"define resultarray real[2][2]\nresultarray := leftarray * rightarray\n");
    verify(matrix+"leftarray := leftarray * rightarray\n","array_product");
    verify(matrix+"rightarray := rightarray * rightarray\n","array_product");
    verify("define words string[2]\nwords[1] := \"hi\"\nprint words[1]\n");
    verify("define words string[2]\nwords[1] := \"hi\"\nprint words\n");
    verify("define words string[2]\nwords[1] := 3\n","string_element");
    verify(matrix+"leftarray[1][1] := \"hi\"\n","expression_type");
}

UNIT_SUITE(attributeDimensions)
{
    auto read=[](const QByteArray &shape) {
        return SourceDocument::importRoot("parameter pp = 2\ndefine vertex attribute testdim real"+
                                          shape+"\nvertices\n1 0 0 0\nedges\nfaces\n");
    };
    const auto doc=read("[2.5][1+2][pp+1]");
    u.check(doc.currentTextValid() && doc.document().attributes.size()==1 &&
            doc.document().attributes.first().sizes==QVector<int>({2,3,3}) &&
            doc.sourceBytes().contains("[2.5][1+2][pp+1]"),"retain spelling and resolve sizes");
    const auto fraction=read("[-0.5]");
    u.check(fraction.currentTextValid() && fraction.document().attributes.value(0).sizes==QVector<int>{0},
            "truncate toward zero before checking the sign");
    for(const QByteArray shape: {"[-1]","[unknown_size]","[1/0]","[2147483648]","[65536][65536]"}) {
        const auto bad=read(shape);
        bool refused=false;
        for(const auto &d: bad.diagnostics()) refused|=d.code=="attribute_size";
        u.check(!bad.currentTextValid() && refused,"reject size "+QString::fromLatin1(shape));
    }
}

UNIT_SUITE(elementReaderValues)
{
    const QByteArray triangle="vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3 ";
    for(const QByteArray tag: {"tag 3","tag 1.5"}) {
        const auto bytes=triangle+tag+" // retained\n";
        const auto doc=SourceDocument::importRoot(bytes);
        bool refused=false;
        for(const auto &d:doc.diagnostics())
            refused|=d.severity==Diagnostic::Error && d.message.contains("tag") && d.message.contains("2115");
        u.check(!doc.currentTextValid() && refused && doc.sourceBytes()==bytes,"preserve and diagnose discarded facet tag");
    }
    const auto bytes=triangle+"color 1 + 2 opacity 1 / 2 // keep\n";
    const auto doc=SourceDocument::importRoot(bytes);
    auto changed=doc.document();
    u.check(doc.currentTextValid() && changed.facets.value(0).properties.opacity=="1 / 2","read opacity expression");
    if(changed.facets.isEmpty()) return;
    changed.facets[0].properties.opacity="0.25";
    const auto patched=SourceDocument::patchModel(bytes,doc.document(),changed);
    u.check(patched && *patched==triangle+"color 1 + 2 opacity 0.25 // keep\n","patch only opacity");
}

UNIT_SUITE(programMemberWrites)
{
    for(const QString member: {"scale","delta","modulus"})
        u.check(ProgramDocument::attributeTargetProblem("opt","variable",member,":=").contains("3384"),
                "reject variable member "+member);
    for(const QString member: {"PScale","pdelta"})
        u.check(ProgramDocument::attributeTargetProblem("opt","variable",member,"+=").isEmpty(),
                "accept variable member "+member);
    for(const QString flag: {"axial_point","tetra_point","triple_point"}) {
        const auto info=findElementAttribute(flag);
        u.check(info && info->elements.contains("vertex") && info->setRefused.isEmpty() &&
                info->assignCode=="3574","set flag but reject direct assignment "+flag);
    }
}

UNIT_SUITE(authoringDimensions)
{
    auto model=SourceDocument::importRoot(
        "quantity qq energy method ackerman global\nconstraint 1\nformula: z=0\nvertices\n1 0 0 0\nedges\nfaces\n",
        "dimensions.fe").document();
    auto has=[&](const QString &code,const QString &fragment) {
        for(const auto &d:model.validate())
            if(d.code==code && d.message.contains(fragment)) return true;
        return false;
    };
    u.check(model.quantities.size()==1 && !has("method_model","1580"),"ackerman fits six phase coordinates");
    model.settings.spaceDimension=4;
    u.check(has("method_model","1580"),"ackerman exceeds MAXCOORD in four dimensions");
    model.settings.spaceDimension=3;
    if(model.constraints.isEmpty()) { u.check(false,"constraint imported"); return; }
    auto &energy=model.constraints[0].integrands.energy;
    energy.fill("0",9);
    u.check(has("integrand_components","1139"),"nine components parsed but ignored in R3");
    energy.append("0");
    u.check(has("integrand_components","1106"),"e10 is an illegal token");
}
