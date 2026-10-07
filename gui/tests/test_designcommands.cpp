#include "unit.h"
#include "fluid/designcommands.h"
#include <QUndoStack>
#include <QJsonDocument>
UNIT_SUITE(designUndo) {
    auto document=Fluid::FluidDesign::empty();const auto empty=document.serialize();QUndoStack stack;int changes=0;
    auto push=[&](QString name,int id){auto before=document,after=document;after.name=name;stack.push(new SetDesignCommand(document,before,after,"Edit name",[&]{++changes;},id));};
    push("one",7);push("two",7);u.check(stack.count()==1&&document.name=="two","consecutive same field edits merge");
    const auto edited=document.serialize();stack.undo();u.check(document.serialize()==empty,"merged Undo byte-identical");stack.redo();u.check(document.serialize()==edited,"merged Redo byte-identical");
    stack.setClean();push("three",7);u.check(stack.count()==2&&!stack.isClean(),"saved boundary prevents merging across clean mark");
    push("four",8);u.check(stack.count()==3,"different fields do not merge");
    while(stack.canUndo())stack.undo();u.check(document.serialize()==empty,"all Undo byte-identical");
    while(stack.canRedo())stack.redo();u.check(document.name=="four"&&changes==12,"redo invokes document refresh only");
    auto other=Fluid::FluidDesign::empty();const auto before=other,after=document;
    SetDesignCommand first(document,document,document,"one",[]{},9),second(other,before,after,"two",[]{},9);
    u.check(!first.mergeWith(&second),"different document histories cannot merge");
    {
        auto target=Fluid::FluidDesign::empty();
        auto edited=target;
        edited.userText="vertices\n1 0 0 0\n";
        SetDesignCommand text(target,target,edited,"Edit datafile",[]{},-1);
        text.redo();
        u.check(target.userText==edited.userText,"redo applies a text edit");
        text.undo();
        u.check(target.userText.isEmpty(),"undo restores the text");
        u.check(!target.sameDocument(edited)&&edited.sameDocument(edited),"sameDocument compares the text too");
        u.check(!QJsonDocument(edited.toJson()).toJson().contains("vertices"),"user text is not part of the design JSON");
    }
}
