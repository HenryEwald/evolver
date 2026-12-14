// gui/settings/settingswindow.cpp: D-275 Task 14, the Settings window.
#include "settings/settingswindow.h"
#include "settings/settingsstore.h"
#include "settings/settingspec.h"
#include "appsettings.h"
#include "theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

using namespace Settings;

namespace {

constexpr int categoryRole=Qt::UserRole;

QLabel *iconLabel(const QString &name,int size)
{
    auto label=new QLabel;
    if(!name.isEmpty()) label->setPixmap(Theme::icon(name).pixmap(size,size));
    label->setFixedSize(size,size);
    return label;
}

// Task 15 replaces this with SettingRow.
QWidget *placeholderRow(const Spec &spec)
{
    auto row=new QFrame;
    row->setObjectName(SettingsWindow::rowName(spec.key));
    row->setProperty("settingKey",spec.key);
    auto layout=new QHBoxLayout(row);
    layout->setContentsMargins(8,6,8,6);
    layout->setSpacing(8);
    layout->addWidget(iconLabel(spec.icon,18),0,Qt::AlignTop);
    auto text=new QVBoxLayout;
    text->setSpacing(2);
    auto head=new QHBoxLayout;
    auto title=new QLabel(spec.title.toHtmlEscaped().prepend("<b>").append("</b>"));
    head->addWidget(title);
    head->addStretch();
    head->addWidget(iconLabel(scopeIcon(spec.scope),14));
    head->addWidget(new QLabel(scopeBadge(spec.scope)));
    text->addLayout(head);
    if(!spec.summary.isEmpty()) {
        auto summary=new QLabel(spec.summary);
        summary->setTextFormat(Qt::PlainText);
        summary->setWordWrap(true);
        summary->setForegroundRole(QPalette::PlaceholderText);
        text->addWidget(summary);
    }
    layout->addLayout(text,1);
    return row;
}

} // namespace

QString SettingsWindow::rowName(const QString &key)
{
    QString name=key;
    name.replace('/','_').replace('.','_');
    return "settingRow_"+name;
}

SettingsWindow::SettingsWindow(SettingsStore *store,std::function<QString()> engineLabel,QWidget *parent)
    : QDialog(parent),store(store),engineLabel(std::move(engineLabel))
{
    setObjectName("settingsWindow");
    setWindowTitle("Settings");
    setModal(false);
    setSizeGripEnabled(true);
    resize(900,640);
    build();
    refresh();
    if(store) connect(store,&SettingsStore::changed,this,[this] { refresh(); });
}

void SettingsWindow::build()
{
    auto root=new QVBoxLayout(this);
    root->setContentsMargins(10,10,10,8);
    root->setSpacing(8);

    auto top=new QHBoxLayout;
    search=new QLineEdit;
    search->setObjectName("settingsSearch");
    search->setPlaceholderText("Search settings…");
    search->setClearButtonEnabled(true);
    search->addAction(Theme::icon("search"),QLineEdit::LeadingPosition);
    top->addWidget(search,1);
    auto chip=[&](const QString &name,const QString &text,const QString &icon,const QString &tip) {
        auto button=new QToolButton;
        button->setObjectName(name);
        button->setText(text);
        button->setToolTip(tip);
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        Theme::themed(button,icon);
        top->addWidget(button);
        return button;
    };
    modifiedChip=chip("settingsFilterModified","Modified","circle-dot","Show only settings that differ from their default");
    engineChip=chip("settingsFilterEngine","Engine","cpu","Show only the loaded model's engine settings");
    restartChip=chip("settingsRestartChip","0","refresh-cw","Changes waiting for an engine restart");
    restartChip->setCheckable(false);
    restartChip->hide();
    connect(modifiedChip,&QToolButton::toggled,this,[this] { applyFilter(); });
    connect(engineChip,&QToolButton::toggled,this,[this] { applyFilter(); });
    root->addLayout(top);

    auto body=new QHBoxLayout;
    body->setSpacing(8);
    categoriesList=new QListWidget;
    categoriesList->setObjectName("settingsCategories");
    categoriesList->setIconSize(QSize(18,18));
    categoriesList->setFixedWidth(230);
    pages=new QStackedWidget;
    pages->setObjectName("settingsPages");
    bool divided=false;
    for(const auto &category : categories()) {
        if(category.engine && !divided) {
            auto divider=new QListWidgetItem;
            divider->setFlags(Qt::NoItemFlags);
            divider->setData(Qt::AccessibleTextRole,"Engine settings");
            categoriesList->addItem(divider);
            divided=true;
        }
        auto item=new QListWidgetItem(Theme::icon(category.icon),category.title);
        item->setData(categoryRole,category.id);
        categoriesList->addItem(item);

        auto page=new QWidget;
        auto layout=new QVBoxLayout(page);
        layout->setContentsMargins(12,8,12,12);
        layout->setSpacing(4);
        auto heading=new QLabel(category.title);
        QFont font=heading->font();
        font.setPointSizeF(font.pointSizeF()*1.4);
        font.setBold(true);
        heading->setFont(font);
        layout->addWidget(heading);
        for(const auto *spec : inCategory(category.id)) {
            auto row=placeholderRow(*spec);
            rows.insert(spec->key,row);
            layout->addWidget(row);
        }
        layout->addStretch();
        auto scroll=new QScrollArea;
        scroll->setObjectName("settingsPage_"+category.id);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(page);
        pageIndex.insert(category.id,pages->addWidget(scroll));
    }
    connect(categoriesList,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *item) {
        if(!item) return;
        const QString id=item->data(categoryRole).toString();
        if(pageIndex.contains(id)) { pages->setCurrentIndex(pageIndex.value(id)); lastCategory=id; }
    });
    body->addWidget(categoriesList);
    body->addWidget(pages,1);
    root->addLayout(body,1);

    auto footer=new QHBoxLayout;
    auto button=[&](const QString &name,const QString &text,const QString &icon) {
        auto b=new QPushButton(text);
        b->setObjectName(name);
        Theme::setRole(b,"command",icon);
        b->setEnabled(false);
        b->setToolTip("Not available yet");
        footer->addWidget(b);
        return b;
    };
    button("settingsProfileButton","Profile: Default",QString());
    button("settingsHistoryButton","History","history");
    button("settingsExport","Export…","file-text");
    button("settingsImport","Import…","folder-open");
    footer->addStretch();
    storage=new QLabel;
    storage->setObjectName("settingsStorageLabel");
    storage->setTextInteractionFlags(Qt::TextSelectableByMouse);
    footer->addWidget(storage);
    root->addLayout(footer);

    selectCategory(categories().first().id);
}

QString SettingsWindow::storageText() const
{
    if(store && store->verification()) return "Stored in: memory (verification)";
    if(QSettings::defaultFormat()==QSettings::NativeFormat) return "Stored in: registry";
    return "Stored in: "+appSettings().fileName();
}

void SettingsWindow::refresh()
{
    int total=0;
    for(int i=0;i<categoriesList->count();++i) {
        auto item=categoriesList->item(i);
        const QString id=item->data(categoryRole).toString();
        if(id.isEmpty()) {
            item->setText("─  "+(engineLabel?engineLabel():QString("Engine · no model"))+"  ─");
            continue;
        }
        int count=0;
        for(const auto *spec : inCategory(id)) if(store && store->isModified(spec->key)) ++count;
        total+=count;
        QString title;
        for(const auto &category : categories()) if(category.id==id) title=category.title;
        item->setText(count?QString("%1   %2").arg(title).arg(count):title);
        item->setToolTip(count?QString("%1 modified").arg(count):QString());
    }
    modifiedChip->setText(total?QString("Modified %1").arg(total):QString("Modified"));
    storage->setText(storageText());
    applyFilter();
}

void SettingsWindow::applyFilter()
{
    const bool modifiedOnly=modifiedChip->isChecked(),engineOnly=engineChip->isChecked();
    for(auto it=rows.cbegin();it!=rows.cend();++it) {
        const Spec *spec=Settings::find(it.key());
        const bool engineRow=spec && (spec->scope==Scope::Engine || spec->scope==Scope::EngineStartup);
        it.value()->setVisible((!modifiedOnly || (store && store->isModified(it.key()))) && (!engineOnly || engineRow));
    }
}

QString SettingsWindow::currentCategory() const
{
    auto item=categoriesList->currentItem();
    return item?item->data(categoryRole).toString():QString();
}

bool SettingsWindow::selectCategory(const QString &category)
{
    for(int i=0;i<categoriesList->count();++i)
        if(categoriesList->item(i)->data(categoryRole).toString()==category) {
            categoriesList->setCurrentRow(i);
            return true;
        }
    return false;
}

void SettingsWindow::open(const QString &category)
{
    refresh();
    if(!category.isEmpty()) selectCategory(category);
    else if(!lastCategory.isEmpty()) selectCategory(lastCategory);
    if(!isVisible()) {
        // A move before show sets WA_Moved, so QDialog does not pull the
        // window onto the desktop: verification shells stay off-screen.
        if(lastGeometry.isValid()) setGeometry(lastGeometry);
        else if(auto *owner=parentWidget()) move(owner->frameGeometry().center()-QPoint(width()/2,height()/2));
    }
    show();
    raise();
    activateWindow();
}

void SettingsWindow::hideEvent(QHideEvent *event)
{
    lastGeometry=geometry();
    QDialog::hideEvent(event);
}
