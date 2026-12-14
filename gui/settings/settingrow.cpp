// gui/settings/settingrow.cpp: D-275 Task 15, one setting as a row.
#include "settings/settingrow.h"
#include "settings/previews.h"
#include "settings/settingsstore.h"
#include "settings/settingssearch.h"
#include "settings/enginesettings.h"
#include "theme.h"

#include <QCheckBox>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <limits>

using namespace Settings;

namespace {
constexpr int iconSize=18,badgeSize=14,barWidth=3;

bool engineRow(const Spec &spec) { return spec.scope==Scope::Engine; }

int choiceIndex(const QComboBox *combo,const QVariant &value)
{
    const auto text=value.toString();
    for(int i=0;i<combo->count();++i) if(combo->itemData(i).toString()==text) return i;
    return -1;
}
} // namespace

// Task 24: set by the Shell; finds the page and flashes its control.
std::function<void(QWidget *,const QString &,const QString &)> SettingRow::revealer;

QString SettingRow::objectSuffix(const QString &key)
{
    QString name=key;
    name.replace('/','_').replace('.','_');
    return name;
}

SettingRow::SettingRow(const Spec &spec,SettingsStore *store,QWidget *parent)
    : QFrame(parent),setting(spec),store(store)
{
    setObjectName("settingRow_"+objectSuffix(spec.key));
    setProperty("settingKey",spec.key);
    setAccessibleName(spec.title);

    auto outer=new QHBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    outer->setSpacing(0);
    bar=new QFrame;
    bar->setObjectName("settingModifiedBar");
    bar->setFixedWidth(barWidth);
    bar->setAutoFillBackground(true);
    auto keep=bar->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    bar->setSizePolicy(keep);
    outer->addWidget(bar);

    auto body=new QHBoxLayout;
    body->setContentsMargins(8,6,8,6);
    body->setSpacing(8);
    icon=new QLabel;
    icon->setFixedSize(iconSize,iconSize);
    body->addWidget(icon,0,Qt::AlignTop);

    auto text=new QVBoxLayout;
    text->setSpacing(3);
    auto head=new QHBoxLayout;
    title=new QLabel;
    title->setObjectName("settingTitle");
    title->setTextFormat(Qt::RichText);
    head->addWidget(title);
    head->addStretch();
    scopeMark=new QLabel;
    scopeMark->setFixedSize(badgeSize,badgeSize);
    head->addWidget(scopeMark);
    auto badge=new QLabel(scopeBadge(spec.scope));
    badge->setObjectName("settingScope");
    badge->setTextFormat(Qt::PlainText);
    head->addWidget(badge);
    text->addLayout(head);
    if(!spec.summary.isEmpty()) {
        summary=new QLabel;
        summary->setObjectName("settingSummary");
        summary->setTextFormat(Qt::RichText);
        summary->setWordWrap(true);
        summary->setForegroundRole(QPalette::PlaceholderText);
        text->addWidget(summary);
    }

    auto line=new QHBoxLayout;
    line->setSpacing(6);
    if(store && spec.hoverPreview && spec.scope!=Scope::Engine) hoverer=new Settings::HoverPreviewer(spec,*store,this);
    buildControl(line);
    line->addStretch();
    resetButton=new QToolButton;
    resetButton->setObjectName("settingReset_"+objectSuffix(spec.key));
    resetButton->setAutoRaise(true);
    resetButton->setToolTip(engineRow(spec)?"Return to the value at model load":"Return to the default");
    resetButton->setAccessibleName("Reset "+spec.title);
    Theme::themed(resetButton,"rotate-ccw");
    auto keepReset=resetButton->sizePolicy();
    keepReset.setRetainSizeWhenHidden(true);
    resetButton->setSizePolicy(keepReset);
    connect(resetButton,&QToolButton::clicked,this,[this] {
        if(!this->store) return;
        this->store->reset(setting.key);
        if(engineRow(setting)) {
            resultNote=this->store->lastRefused()?this->store->lastNote():QString();
            if(this->store->lastRefused()) showValue(this->store->value(setting.key));
        }
        refresh();
    });
    line->addWidget(resetButton);
    text->addLayout(line);
    // Task 20: the preview sits under the control line.
    preview=new QWidget(this);   // Task 32: parented, so show() below never makes a native top-level window
    preview->setObjectName("settingPreview_"+objectSuffix(spec.key));
    preview->hide();
    if(store)
        if(auto *made=makePreview(spec,*store,preview)) {
            auto holder=new QHBoxLayout(preview);
            holder->setContentsMargins(0,2,0,2);
            holder->addWidget(made);
            holder->addStretch();
            previewWidget=made;
            preview->show();
        }
    text->addWidget(preview);

    // Task 17: an Engine row's command chip, the command that sets the
    // control's value, read again as the user edits.
    if(engineRow(spec)) {
        commandChip=new QLabel;
        commandChip->setObjectName("settingCommand_"+objectSuffix(spec.key));
        commandChip->setTextFormat(Qt::PlainText);
        commandChip->setTextInteractionFlags(Qt::TextSelectableByMouse);
        commandChip->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        commandChip->setAutoFillBackground(true);
        commandChip->setBackgroundRole(QPalette::AlternateBase);
        commandChip->setContentsMargins(6,2,6,2);
        commandChip->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);
        commandChip->setToolTip("The command this setting sends");
        commandChip->hide();
        text->addWidget(commandChip,0,Qt::AlignLeft);
        if(auto *edit=qobject_cast<QLineEdit *>(editor))
            connect(edit,&QLineEdit::textEdited,this,[this] { updateCommand(); });
    }

    noteLabel=new QLabel;
    noteLabel->setObjectName("settingNote");
    noteLabel->setTextFormat(Qt::PlainText);
    noteLabel->setWordWrap(true);
    QFont italic=noteLabel->font();
    italic.setItalic(true);
    noteLabel->setFont(italic);   // token text colour: 4.5:1 is checked in test_theme
    noteLabel->hide();
    text->addWidget(noteLabel);

    // Task 24: each page is a link (settingAlsoOn_<key>_<n>, from 0) that
    // reveals the page's control through SettingRow::revealer.
    if(!spec.pages.isEmpty()) {
        auto also=new QWidget;
        also->setObjectName("settingAlsoOn");
        auto links=new QHBoxLayout(also);
        links->setContentsMargins(0,0,0,0);
        links->setSpacing(2);
        auto label=new QLabel("Also on:");
        label->setForegroundRole(QPalette::PlaceholderText);
        links->addWidget(label);
        for(int i=0;i<spec.pages.size();++i) {
            const QString page=spec.pages.at(i);
            auto link=new QToolButton;
            link->setObjectName(QString("settingAlsoOn_%1_%2").arg(objectSuffix(spec.key)).arg(i));
            link->setText(page);
            link->setAutoRaise(true);
            link->setCursor(Qt::PointingHandCursor);
            link->setToolTip("Show this setting on "+page);
            QFont underlined=link->font();
            underlined.setUnderline(true);
            link->setFont(underlined);
            connect(link,&QToolButton::clicked,this,[this,page] { if(revealer) revealer(this,setting.key,page); });
            links->addWidget(link);
        }
        links->addStretch(1);
        text->addWidget(also);
    }
    body->addLayout(text,1);
    outer->addLayout(body,1);

    if(store) connect(store,&SettingsStore::changed,this,[this](const QString &key,const QVariant &v) {
        if(key!=setting.key) return;
        resultNote.clear();
        showValue(v);
        updateModified();
        updateNote();
    });
    recolour();
    refresh();
}

void SettingRow::buildControl(QHBoxLayout *line)
{
    const auto &spec=setting;
    switch(spec.type) {
    case Type::Bool: {
        auto box=new QCheckBox;
        box->setAccessibleName(spec.title);
        connect(box,&QCheckBox::toggled,this,[this](bool on) { commit(on); });
        // Task 22: hovering the box previews the other state.
        if(hoverer) hoverer->watch(box,[this] { return QVariant(!store->value(setting.key).toBool()); });
        editor=box;
        break;
    }
    case Type::Choice: {
        auto combo=new QComboBox;
        for(const auto &c : spec.choices) {
            if(c.icon.isEmpty()) combo->addItem(c.label,c.value);
            else combo->addItem(Theme::icon(c.icon),c.label,c.value);
        }
        combo->setAccessibleName(spec.title);
        connect(combo,&QComboBox::currentIndexChanged,this,[this,combo](int i) {
            if(i>=0) commit(combo->itemData(i));
        });
        // Task 20: the preview shows the choice the open list highlights.
        connect(combo,&QComboBox::highlighted,this,[this,combo](int i) {
            if(previewWidget && i>=0) setCandidate(previewWidget,combo->itemData(i));
            if(hoverer && i>=0) hoverer->hover(combo->itemData(i));
        });
        combo->view()->installEventFilter(this);
        editor=combo;
        break;
    }
    case Type::Int: {
        auto spin=new QSpinBox;
        const bool limited=spec.maximum>spec.minimum;
        spin->setRange(limited?int(spec.minimum):0,limited?int(spec.maximum):std::numeric_limits<int>::max());
        spin->setSingleStep(qMax(1,int(spec.step)));
        spin->setKeyboardTracking(false);   // one change per committed number, not per key
        spin->setAccessibleName(spec.title);
        connect(spin,&QSpinBox::valueChanged,this,[this](int n) { commit(n); });
        editor=spin;
        break;
    }
    case Type::Real:
        if(engineRow(spec)) {
            // The engine publishes exact text; the row sends what was typed
            // and the Evolution panel's "No change" rule compares texts.
            auto edit=new QLineEdit;
            edit->setAccessibleName(spec.title);
            edit->setMaximumWidth(160);
            connect(edit,&QLineEdit::editingFinished,this,[this,edit] {
                if(edit->isModified()) { edit->setModified(false); commit(edit->text().trimmed()); }
            });
            editor=edit;
        } else {
            auto spin=new QDoubleSpinBox;
            const bool limited=spec.maximum>spec.minimum;
            spin->setDecimals(3);
            spin->setRange(limited?spec.minimum:-1e9,limited?spec.maximum:1e9);
            spin->setSingleStep(spec.step>0?spec.step:0.1);
            spin->setKeyboardTracking(false);
            spin->setAccessibleName(spec.title);
            connect(spin,&QDoubleSpinBox::valueChanged,this,[this](double x) { commit(x); });
            editor=spin;
        }
        break;
    case Type::Text: case Type::Path: {
        auto edit=new QLineEdit;
        edit->setAccessibleName(spec.title);
        edit->setMinimumWidth(240);
        connect(edit,&QLineEdit::editingFinished,this,[this,edit] {
            if(edit->isModified()) { edit->setModified(false); commit(edit->text()); }
        });
        editor=edit;
        edit->setObjectName("settingControl_"+objectSuffix(spec.key));
        line->addWidget(edit,1);
        if(spec.type==Type::Path) {
            auto browse=new QPushButton("Browse…");
            browse->setObjectName("settingBrowse_"+objectSuffix(spec.key));
            browse->setAccessibleName("Browse for "+spec.title);
            connect(browse,&QPushButton::clicked,this,[this,edit] {
                const auto path=QFileDialog::getOpenFileName(this,setting.title,edit->text());
                if(!path.isEmpty()) { edit->setText(path); commit(path); }
            });
            line->addWidget(browse);
        }
        return;
    }
    case Type::Secret: {
        // The value never reaches a widget: only whether one is stored.
        secretState=new QLabel;
        secretState->setObjectName("settingSecretState");
        line->addWidget(secretState);
        actionButton=new QPushButton("Edit…");
        editor=actionButton;
        break;
    }
    case Type::Action:
        actionButton=new QPushButton("Open…");
        editor=actionButton;
        break;
    }
    if(actionButton) {
        actionButton->setObjectName("settingAction_"+objectSuffix(spec.key));
        actionButton->setAccessibleName(spec.title);   // Task 31: the row title, whatever the button says
        actionButton->setEnabled(false);
        actionButton->setToolTip("Not available here");
        connect(actionButton,&QPushButton::clicked,this,[this] { if(runAction) runAction(); refresh(); });
    }
    if(editor && !actionButton) editor->setObjectName("settingControl_"+objectSuffix(spec.key));
    line->addWidget(editor);
}

void SettingRow::setAction(const QString &label,std::function<void()> run)
{
    if(!actionButton) return;
    runAction=std::move(run);
    actionButton->setText(label);
    actionButton->setEnabled(bool(runAction));
    actionButton->setToolTip(QString());
}

void SettingRow::showValue(const QVariant &value)
{
    showing=true;
    if(auto *box=qobject_cast<QCheckBox *>(editor)) { QSignalBlocker b(box);box->setChecked(value.toBool()); }
    else if(auto *combo=qobject_cast<QComboBox *>(editor)) {
        QSignalBlocker b(combo);
        int i=choiceIndex(combo,value);
        if(i<0) i=choiceIndex(combo,setting.defaultValue);
        combo->setCurrentIndex(i);
    }
    else if(auto *spin=qobject_cast<QSpinBox *>(editor)) { QSignalBlocker b(spin);spin->setValue(value.toInt()); }
    else if(auto *dspin=qobject_cast<QDoubleSpinBox *>(editor)) { QSignalBlocker b(dspin);dspin->setValue(value.toDouble()); }
    else if(auto *edit=qobject_cast<QLineEdit *>(editor)) {
        QSignalBlocker b(edit);
        // Text being typed is kept until editing finishes.
        if(edit->hasFocus() && edit->isModified()) { showing=false;return; }
        if(edit->text()!=value.toString()) edit->setText(value.toString());
        edit->setModified(false);
    }
    if(secretState) secretState->setText(value.toString().trimmed().isEmpty()?"Not set":"Set");
    showing=false;
    updateCommand();
}

void SettingRow::commit(const QVariant &value)
{
    if(showing || !store) return;
    resultNote.clear();
    store->setValue(setting.key,value,QStringLiteral("you"));
    if(engineRow(setting)) {
        // A refused send changes nothing: show the published value again and why.
        if(store->lastRefused()) { resultNote=store->lastNote();showValue(store->value(setting.key)); }
    } else if(!SettingsStore::validated(setting,value).isValid()) {
        showValue(store->value(setting.key));
        resultNote=setting.title+": value not accepted.";
    }
    updateModified();
    updateNote();
    updateCommand();
}

bool SettingRow::resettable() const
{
    return setting.type!=Type::Secret && setting.type!=Type::Action;
}

void SettingRow::updateModified()
{
    const bool modified=store && store->isModified(setting.key);
    bar->setVisible(modified);
    resetButton->setVisible(modified && resettable());
}

void SettingRow::updateNote()
{
    const auto text=note();
    noteLabel->setText(text);
    noteLabel->setVisible(!text.isEmpty());
}

QString SettingRow::note() const
{
    return availabilityNote.isEmpty()?resultNote:availabilityNote;
}

void SettingRow::refresh()
{
    if(store) showValue(store->value(setting.key));
    availabilityNote=engineRow(setting) && engineNote?engineNote(setting):QString();
    // A disabled engine row says why on its note line, not in a tooltip only.
    if(engineRow(setting) && editor) editor->setEnabled(availabilityNote.isEmpty());
    updateModified();
    updateNote();
}

void SettingRow::recolour()
{
    if(!bar || !scopeMark) return;
    const auto tokens=Theme::tokens(Theme::current());
    QPalette p=bar->palette();
    p.setColor(QPalette::Window,tokens.accent);
    bar->setPalette(p);
    if(!setting.icon.isEmpty()) icon->setPixmap(Theme::icon(setting.icon).pixmap(iconSize,iconSize));
    scopeMark->setPixmap(Theme::icon(Settings::scopeIcon(setting.scope)).pixmap(badgeSize,badgeSize));
    renderText();
}

void SettingRow::changeEvent(QEvent *event)
{
    QFrame::changeEvent(event);
    if(event->type()==QEvent::PaletteChange || event->type()==QEvent::StyleChange) recolour();
}

void SettingRow::setHighlight(const QList<QPair<int,int>> &titleSpans,const QList<QPair<int,int>> &summarySpans)
{
    if(titleSpans==titleMarks && summarySpans==summaryMarks) return;
    titleMarks=titleSpans;
    summaryMarks=summarySpans;
    renderText();
}

// Matched words use the panel selection pair (selectedFill and the text
// colour readable on it), the same pair a selected list row uses.
void SettingRow::renderText()
{
    const auto fill=Theme::selectedFill(Theme::current());
    const auto ink=Theme::readableOn(fill);
    if(title) title->setText("<b>"+highlightHtml(setting.title,titleMarks,fill,ink)+"</b>");
    if(summary) summary->setText(highlightHtml(setting.summary,summaryMarks,fill,ink));
}

void SettingRow::setSelected(bool on)
{
    if(on==selected) return;
    selected=on;
    setProperty("settingSelected",on);
    update();
}

void SettingRow::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    if(!selected) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Theme::tokens(Theme::current()).accent,2));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),4,4);
}

QVariant SettingRow::controlValue() const
{
    if(auto *box=qobject_cast<QCheckBox *>(editor)) return box->isChecked();
    if(auto *combo=qobject_cast<QComboBox *>(editor)) return combo->currentData();
    if(auto *spin=qobject_cast<QSpinBox *>(editor)) return QString::number(spin->value());
    if(auto *dspin=qobject_cast<QDoubleSpinBox *>(editor)) return QString::number(dspin->value());
    if(auto *edit=qobject_cast<QLineEdit *>(editor)) return edit->text().trimmed();
    return QVariant();
}

QString SettingRow::commandText() const
{
    if(!commandChip || !engineState) return QString();
    const auto value=controlValue();
    if(!value.isValid() || (value.typeId()==QMetaType::QString && value.toString().isEmpty())) return QString();
    return EngineSettings::command(setting,value,engineState());
}

void SettingRow::updateCommand()
{
    if(!commandChip) return;
    const auto text=commandText();
    commandChip->setText(text);
    commandChip->setVisible(!text.isEmpty());
}

bool SettingRow::eventFilter(QObject *watched,QEvent *event)
{
    // Task 20: the list closed; the preview returns to the stored value.
    if(event->type()==QEvent::Hide)
        if(auto *combo=qobject_cast<QComboBox *>(editor); combo && watched==combo->view()) {
            if(previewWidget) setCandidate(previewWidget,QVariant());
            // Task 22: end a hover preview after a chosen item commits, so the
            // stored value is not drawn again between the two.
            if(hoverer) QTimer::singleShot(0,hoverer,[h=hoverer] { h->leave(); });
        }
    return QFrame::eventFilter(watched,event);
}

QString SettingRow::secretText() const
{
    return secretState ? secretState->text() : QString();
}

SettingRow *SettingRow::owning(QObject *object)
{
    for(auto *o=object; o; o=o->parent())
        if(auto *row=dynamic_cast<SettingRow *>(o)) return row;
    return nullptr;
}
