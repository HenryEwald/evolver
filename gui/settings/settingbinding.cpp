// gui/settings/settingbinding.cpp: D-275 setting bindings (plan Task 8).
#include "settings/settingbinding.h"
#include "settings/settingsstore.h"
#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSpinBox>

namespace Settings {

namespace {
const QString pageSource=QStringLiteral("page");

int comboIndex(const QComboBox *combo,const Spec &spec,const QVariant &value)
{
    const auto text=value.toString();
    for(int i=0;i<combo->count();++i)
        if(combo->itemData(i).isValid() && combo->itemData(i).toString()==text) return i;
    for(int i=0;i<spec.choices.size() && i<combo->count();++i)
        if(spec.choices.at(i).value==text) return i;
    return -1;
}

QVariant comboValue(const QComboBox *combo,const Spec &spec,int index)
{
    if(index<0) return {};
    const auto data=combo->itemData(index);
    if(data.isValid()) return data;
    return index<spec.choices.size()?QVariant(spec.choices.at(index).value):QVariant();
}

// Connects the store's changed signal to show, scoped to the control.
template<class Show> void follow(QObject *control,const QString &key,SettingsStore &store,Show show)
{
    QObject::connect(&store,&SettingsStore::changed,control,[key,show](const QString &changed,const QVariant &v) {
        if(changed==key) show(v);
    });
    show(store.value(key));
}
} // namespace

bool bind(QObject *control,const QString &key,SettingsStore &store)
{
    const auto *spec=find(key);
    if(!control || !spec || spec->type==Type::Secret || spec->type==Type::Action) return false;
    SettingsStore *s=&store;

    if(auto *box=qobject_cast<QCheckBox *>(control)) {
        follow(box,key,store,[box](const QVariant &v) { QSignalBlocker b(box);box->setChecked(v.toBool()); });
        QObject::connect(box,&QCheckBox::toggled,s,[s,key](bool on) { s->setValue(key,on,pageSource); });
    } else if(auto *combo=qobject_cast<QComboBox *>(control)) {
        follow(combo,key,store,[combo,spec](const QVariant &v) {
            QSignalBlocker b(combo);
            int i=comboIndex(combo,*spec,v);
            if(i<0) i=comboIndex(combo,*spec,spec->defaultValue);
            combo->setCurrentIndex(i);
        });
        QObject::connect(combo,&QComboBox::currentIndexChanged,s,[s,key,combo,spec](int i) {
            const auto v=comboValue(combo,*spec,i);
            if(v.isValid()) s->setValue(key,v,pageSource);
        });
    } else if(auto *dspin=qobject_cast<QDoubleSpinBox *>(control)) {
        follow(dspin,key,store,[dspin](const QVariant &v) { QSignalBlocker b(dspin);dspin->setValue(v.toDouble()); });
        QObject::connect(dspin,&QDoubleSpinBox::valueChanged,s,[s,key](double x) { s->setValue(key,x,pageSource); });
    } else if(auto *spin=qobject_cast<QSpinBox *>(control)) {
        follow(spin,key,store,[spin](const QVariant &v) { QSignalBlocker b(spin);spin->setValue(v.toInt()); });
        QObject::connect(spin,&QSpinBox::valueChanged,s,[s,key](int n) { s->setValue(key,n,pageSource); });
    } else if(auto *edit=qobject_cast<QLineEdit *>(control)) {
        if(spec->type!=Type::Text && spec->type!=Type::Path) return false;
        follow(edit,key,store,[edit](const QVariant &v) { QSignalBlocker b(edit);if(edit->text()!=v.toString()) edit->setText(v.toString()); });
        QObject::connect(edit,&QLineEdit::editingFinished,s,[s,key,edit] { s->setValue(key,edit->text(),pageSource); });
    } else if(auto *group=qobject_cast<QActionGroup *>(control)) {
        follow(group,key,store,[group,spec](const QVariant &v) {
            QAction *target=nullptr,*fallback=nullptr;
            for(auto *a : group->actions()) {
                if(a->data().toString()==v.toString()) target=a;
                if(a->data().toString()==spec->defaultValue.toString()) fallback=a;
            }
            if(!target) target=fallback;
            // No signal blocker: the group tracks its checked action through the
            // action's signals, and setChecked does not emit triggered.
            if(target) target->setChecked(true);
        });
        QObject::connect(group,&QActionGroup::triggered,s,[s,key](QAction *a) { s->setValue(key,a->data(),pageSource); });
        for(auto *a : group->actions()) a->setProperty("settingKey",key);
    } else if(auto *action=qobject_cast<QAction *>(control)) {
        if(!action->isCheckable()) return false;
        follow(action,key,store,[action](const QVariant &v) { QSignalBlocker b(action);action->setChecked(v.toBool()); });
        QObject::connect(action,&QAction::toggled,s,[s,key](bool on) { s->setValue(key,on,pageSource); });
    } else {
        return false;
    }
    control->setProperty("settingKey",key);
    return true;
}

} // namespace Settings
