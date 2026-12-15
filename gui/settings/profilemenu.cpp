// gui/settings/profilemenu.cpp: D-275 Task 26, settings profiles in the GUI.
#include "settings/profilemenu.h"
#include "settings/settingsstore.h"
#include "theme.h"
#include <QAction>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

namespace Settings {

QString profileValueText(const Spec &spec,const QVariant &value)
{
    if(!value.isValid()) return QString();
    if(spec.type==Type::Bool) return value.toBool()?QStringLiteral("On"):QStringLiteral("Off");
    if(spec.type==Type::Choice)
        for(const auto &c : spec.choices) if(c.value==value.toString()) return c.label;
    if(spec.type==Type::Real) return QString::number(value.toDouble());
    return value.toString();
}

QDialog *showProfileDiff(SettingsStore *store,const Profile &profile,QWidget *parent)
{
    const auto changes=diff(*store,profile);
    auto dialog=new QDialog(parent);
    dialog->setObjectName("profileDiff");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setWindowTitle("Apply profile: "+profile.name);
    dialog->setProperty("profileName",profile.name);
    auto layout=new QVBoxLayout(dialog);
    int changing=0;
    for(const auto &c : changes) if(c.status==ProfileChange::Change) ++changing;
    auto heading=new QLabel(changing
        ?QString("Applying %1 changes %2 setting%3. Undo restores them all.").arg(profile.name).arg(changing).arg(changing==1?"":"s")
        :QString("%1 changes no settings.").arg(profile.name));
    heading->setObjectName("profileDiffSummary");
    heading->setWordWrap(true);
    layout->addWidget(heading);
    auto table=new QTableWidget(changes.size(),3);
    table->setObjectName("profileDiffTable");
    table->setHorizontalHeaderLabels({"Setting","Now","After"});
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    for(int i=0;i<changes.size();++i) {
        const auto &c=changes.at(i);
        const auto *spec=find(c.key);
        auto name=new QTableWidgetItem(spec && c.status==ProfileChange::Change?spec->title:c.key);
        name->setData(Qt::UserRole,c.key);
        if(spec && c.status==ProfileChange::Change && !spec->icon.isEmpty()) name->setIcon(Theme::icon(spec->icon));
        table->setItem(i,0,name);
        if(c.status==ProfileChange::Change && spec) {
            table->setItem(i,1,new QTableWidgetItem(profileValueText(*spec,c.before)));
            auto after=new QTableWidgetItem(profileValueText(*spec,c.after));
            QFont bold=after->font();bold.setBold(true);after->setFont(bold);
            table->setItem(i,2,after);
        } else {
            table->setItem(i,1,new QTableWidgetItem(QString()));
            auto note=new QTableWidgetItem(c.note);
            QFont italic=note->font();italic.setItalic(true);note->setFont(italic);
            table->setItem(i,2,note);
        }
    }
    table->setVisible(!changes.isEmpty());
    layout->addWidget(table,1);
    auto buttons=new QDialogButtonBox;
    auto apply=buttons->addButton("Apply",QDialogButtonBox::AcceptRole);
    apply->setObjectName("profileDiffApply");
    Theme::setRole(apply,"command","check");
    auto cancel=buttons->addButton(QDialogButtonBox::Cancel);
    cancel->setObjectName("profileDiffCancel");
    layout->addWidget(buttons);
    QList<SettingsStore::Change> apply_;
    for(const auto &c : changes) if(c.status==ProfileChange::Change) apply_<<SettingsStore::Change{c.key,c.before,c.after};
    const QString name=profile.name;
    QPointer<SettingsStore> guard(store);
    QObject::connect(buttons,&QDialogButtonBox::accepted,dialog,[dialog,guard,name,apply_] {
        if(guard) guard->applyProfile(name,apply_);
        dialog->accept();
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    dialog->resize(520,qMin(560,160+28*int(changes.size())));
    dialog->open();
    return dialog;
}

void attachProfileMenu(QMenu *menu,SettingsStore *store,QWidget *parent)
{
    QPointer<SettingsStore> guard(store);
    QPointer<QWidget> owner(parent);
    QObject::connect(menu,&QMenu::aboutToShow,menu,[menu,guard,owner] {
        menu->clear();
        if(!guard) return;
        SettingsStore *store=guard;
        const QString active=store->activeProfile();
        auto add=[&](const QString &name,bool builtIn) {
            auto action=menu->addAction(name);
            action->setObjectName("profileMenu_"+QString(name).replace(' ','_'));
            action->setCheckable(true);
            action->setChecked(name==active);
            action->setToolTip(builtIn?QStringLiteral("Built-in profile"):QStringLiteral("Your profile"));
            QObject::connect(action,&QAction::triggered,menu,[guard,owner,name] {
                Profile p;
                if(guard && findProfile(*guard,name,&p)) showProfileDiff(guard,p,owner);
            });
        };
        for(const auto &p : builtInProfiles()) add(p.name,true);
        const auto mine=store->userProfileNames();
        if(!mine.isEmpty()) menu->addSection("Your profiles");
        for(const auto &name : mine) add(name,false);
        menu->addSeparator();
        auto save=menu->addAction(Theme::icon("ev-save"),"Save current as…");
        save->setObjectName("profileSaveAs");
        QObject::connect(save,&QAction::triggered,menu,[guard,owner] { if(guard) saveCurrentProfile(guard,owner); });
        auto exp=menu->addAction(Theme::icon("file-text"),"Export…");
        exp->setObjectName("profileExport");
        QObject::connect(exp,&QAction::triggered,menu,[guard,owner] { if(guard) exportProfileFile(guard,owner); });
        auto imp=menu->addAction(Theme::icon("folder-open"),"Import…");
        imp->setObjectName("profileImport");
        QObject::connect(imp,&QAction::triggered,menu,[guard,owner] { if(guard) importProfileFile(guard,owner); });
        auto manage=menu->addAction("Manage…");
        manage->setObjectName("profileManage");
        manage->setEnabled(!mine.isEmpty());
        QObject::connect(manage,&QAction::triggered,menu,[guard,owner] { if(guard) manageProfiles(guard,owner); });
    });
}

void saveCurrentProfile(SettingsStore *store,QWidget *parent)
{
    bool ok=false;
    const QString name=QInputDialog::getText(parent,"Save profile","Profile name:",QLineEdit::Normal,QString(),&ok).trimmed();
    if(!ok || name.isEmpty()) return;
    if(isBuiltIn(name)) {
        QMessageBox::warning(parent,"Save profile",QString("%1 is a built-in profile. Choose another name.").arg(name));
        return;
    }
    if(store->userProfileNames().contains(name) &&
       QMessageBox::question(parent,"Save profile",QString("Replace your profile %1?").arg(name))!=QMessageBox::Yes) return;
    const auto json=QJsonDocument(exportProfile(*store,name,false)).toJson(QJsonDocument::Indented);
    if(!store->saveUserProfile(name,json)) {
        QMessageBox::warning(parent,"Save profile","A profile name cannot be empty or contain / or \\.");
        return;
    }
    store->setActiveProfile(name);
}

void exportProfileFile(SettingsStore *store,QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName("profileExportDialog");
    dialog.setWindowTitle("Export settings");
    auto layout=new QVBoxLayout(&dialog);
    auto text=new QLabel("Exports Application and Window settings. Engine settings and the AI help key are never exported.");
    text->setWordWrap(true);
    layout->addWidget(text);
    auto modifiedOnly=new QCheckBox("Only settings changed from their defaults");
    modifiedOnly->setObjectName("profileExportModifiedOnly");
    modifiedOnly->setChecked(true);
    layout->addWidget(modifiedOnly);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton("Save…",QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted) return;
    const QString name=store->activeProfile()==QLatin1String("Default")?QStringLiteral("My settings"):store->activeProfile();
    const QString folder=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString path=QFileDialog::getSaveFileName(parent,"Export settings",folder+"/"+name+".evsettings.json",
                                              "Settings profile (*.evsettings.json)");
    if(path.isEmpty()) return;
    if(!path.endsWith(".evsettings.json")) path+=".evsettings.json";
    QFile file(path);
    if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) {
        QMessageBox::warning(parent,"Export settings","Cannot write "+path+": "+file.errorString());
        return;
    }
    file.write(QJsonDocument(exportProfile(*store,name,modifiedOnly->isChecked())).toJson(QJsonDocument::Indented));
}

void importProfileFile(SettingsStore *store,QWidget *parent)
{
    const QString folder=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path=QFileDialog::getOpenFileName(parent,"Import settings",folder,
                                                    "Settings profile (*.evsettings.json *.json)");
    if(path.isEmpty()) return;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(parent,"Import settings","Cannot read "+path+": "+file.errorString());
        return;
    }
    const auto bytes=file.read(4*1024*1024);
    Profile profile;
    QString error;
    if(!readProfile(bytes,&profile,&error)) {
        QMessageBox::warning(parent,"Import settings",QFileInfo(path).fileName()+": "+error);
        return;
    }
    profile.defaults=false;     // only the built-in Default resets every row
    QString name=profile.name.trimmed();
    name.remove('/');name.remove('\\');
    if(name.isEmpty()) name=QFileInfo(path).fileName().section('.',0,0);
    if(isBuiltIn(name)) name+=" (imported)";
    profile.name=name;
    store->saveUserProfile(name,bytes);
    showProfileDiff(store,profile,parent);
}

void manageProfiles(SettingsStore *store,QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName("profileManageDialog");
    dialog.setWindowTitle("Manage profiles");
    auto layout=new QVBoxLayout(&dialog);
    auto list=new QListWidget;
    list->setObjectName("profileManageList");
    list->addItems(store->userProfileNames());
    layout->addWidget(list,1);
    auto row=new QHBoxLayout;
    auto remove=new QPushButton("Delete");
    remove->setObjectName("profileManageDelete");
    Theme::setRole(remove,"command","trash-2");
    remove->setEnabled(false);
    row->addWidget(remove);
    row->addStretch();
    auto close=new QPushButton("Close");
    row->addWidget(close);
    layout->addLayout(row);
    QObject::connect(list,&QListWidget::currentRowChanged,remove,[remove](int r) { remove->setEnabled(r>=0); });
    QObject::connect(remove,&QPushButton::clicked,&dialog,[store,list,&dialog] {
        auto item=list->currentItem();
        if(!item) return;
        if(QMessageBox::question(&dialog,"Delete profile",QString("Delete your profile %1? Settings stay as they are.").arg(item->text()))!=QMessageBox::Yes) return;
        store->removeUserProfile(item->text());
        delete item;
    });
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    dialog.resize(360,300);
    dialog.exec();
}

} // namespace Settings
