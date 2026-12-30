// D-297 Tasks 42 and 43: the rows several step forms share (see makerrows.h).
#include "learn/makerrows.h"

#include "learn/learncard.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QDoubleValidator>
#include <QFocusEvent>
#include <QHBoxLayout>
#include <QLocale>

namespace Learn {

namespace {
const QJsonValue none(QJsonValue::Undefined);
}

NumberField::NumberField(const QString &name)
{
    setObjectName(name);
    auto number = new QDoubleValidator(this);
    QLocale plain = QLocale::c();
    plain.setNumberOptions(QLocale::RejectGroupSeparator);
    number->setLocale(plain);
    setValidator(number);
    connect(this, &QLineEdit::textEdited, this, [this] { if (typed) typed(value()); });
}

QJsonValue NumberField::value() const
{
    bool ok = false;
    const double x = text().trimmed().toDouble(&ok);
    return ok ? QJsonValue(x) : none;
}

void NumberField::setValue(const QJsonValue &v)
{
    const auto now = value();
    if (v.isDouble() ? now == v : now.isUndefined() && hasFocus()) return;
    fill(this, v.isDouble() ? QLocale::c().toString(v.toDouble(), 'g', QLocale::FloatingPointShortest) : v.toString());
}

void NumberField::focusOutEvent(QFocusEvent *e)
{
    QLineEdit::focusOutEvent(e);
    if (value().isUndefined()) clear();
}

QPlainTextEdit *whyLines(const QString &name)
{
    auto e = lines(name, "Shown when the learner gives this answer");
    e->setFixedHeight(e->fontMetrics().lineSpacing() * 2 + 14);
    return e;
}

QToolButton *removeButton(const QString &name, const QString &text, const QString &what)
{
    auto b = new QToolButton;
    b->setObjectName(name);
    b->setAutoRaise(true);
    b->setToolTip(text);
    b->setAccessibleName(text + ", " + what);
    Theme::themed(b, "trash-2");
    return b;
}

QLabel *bold(const QString &text)
{
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setStyleSheet("font-weight: bold;");
    return label;
}

QPushButton *addButton(const QString &name, const QString &text, QVBoxLayout *column)
{
    auto b = new EnterButton(text);
    b->setObjectName(name);
    Theme::setRole(b, "command", "plus");
    auto line = new QHBoxLayout;
    line->addWidget(b);
    line->addStretch();
    column->addLayout(line);
    return b;
}

// ---- Values ------------------------------------------------------------------

ValueBox::ValueBox(const QString &name)
{
    setObjectName(name);
    setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    setMinimumContentsLength(12);
    setFocusPolicy(Qt::StrongFocus);
}

void ValueBox::show(QList<ValueChoice> list, const QString &path)
{
    bool there = false;
    for (const auto &v : std::as_const(list)) there |= v.path == path;
    if (!there) list << ValueChoice{path, path.isEmpty() ? QString("Choose a value") : valueLabel(path), {}};   // of a model that is not open
    while (count() > list.size()) removeItem(count() - 1);
    for (int i = 0; i < list.size(); ++i) {
        const auto &v = list[i];
        bool number = false;
        const double x = v.value.toDouble(&number);
        const QString now = v.path.isEmpty() ? QString() : v.value.isEmpty() ? QString(" (no value now)") : ": " + (number ? QString::number(x, 'g', 6) : v.value);
        if (i >= count()) addItem({});
        setItemText(i, v.label + now);
        setItemData(i, v.path);
        setItemData(i, v.path, Qt::ToolTipRole);
    }
    setCurrentIndex(findData(path));
}

void ValueBox::showPopup()
{
    refresh();
    view()->setMinimumWidth(view()->sizeHintForColumn(0) + 24);
    QComboBox::showPopup();
}

void ValueBox::focusInEvent(QFocusEvent *e)
{
    refresh();
    QComboBox::focusInEvent(e);
}

// ---- Wrong answers -----------------------------------------------------------

WrongAnswers::WrongAnswers(const QString &base, bool number, const FormAccess &form) : base_(base), number_(number), form_(form)
{
    auto column = plainColumn(this);
    column->addWidget(new QLabel("Wrong answers to expect"));
    auto list = new QWidget;
    column_ = plainColumn(list);
    column_->setSpacing(10);
    column->addWidget(list);
    add_ = addButton("makerWrongAdd", "Add wrong answer", column);
    connect(add_, &QPushButton::clicked, this, [this] {
        const auto i = rows_.size();
        form_.set(QString("%1[%2]").arg(base_).arg(i), number_ ? QJsonObject{{"text", ""}} : QJsonObject{{"answer", ""}, {"text", ""}});
        if (i < rows_.size()) rows_[i].answer->setFocus();
    });
}

void WrongAnswers::read(const QJsonArray &list)
{
    fitRows(column_, rows_, list.size(), [this] { addRow(); });
    for (int i = 0; i < list.size(); ++i) {
        const auto o = list[i].toObject();
        if (number_) static_cast<NumberField *>(rows_[i].answer)->setValue(o.value("value"));
        else fill(rows_[i].answer, o.value("answer").toVariant().toString());
        fill(rows_[i].why, o.value("text").toString());
    }
}

QWidget *WrongAnswers::at(const QString &rest) const
{
    const int i = rest.section('[', 1).section(']', 0, 0).toInt();
    if (!rest.contains('[') || i >= rows_.size()) return add_;
    return rest.endsWith(".text") ? static_cast<QWidget *>(rows_[i].why) : rows_[i].answer;
}

void WrongAnswers::addRow()
{
    const int i = int(rows_.size());
    const QString path = QString("%1[%2]").arg(base_).arg(i), name = QString("wrong answer %1").arg(i + 1);
    Row row;
    row.box = new QWidget;
    auto column = plainColumn(row.box);
    auto head = new QHBoxLayout;
    head->setSpacing(4);
    if (number_) {
        auto number = new NumberField("makerWrongAnswer");
        number->typed = [this, path](const QJsonValue &v) { form_.set(path + ".value", v); };
        row.answer = number;
    } else {
        row.answer = new QLineEdit;
        row.answer->setObjectName("makerWrongAnswer");
        connect(row.answer, &QLineEdit::textEdited, this, [this, path](const QString &t) { form_.set(path + ".answer", t); });
    }
    row.answer->setPlaceholderText("A wrong answer");
    row.answer->setAccessibleName("W" + name.mid(1));
    head->addWidget(row.answer, 1);
    auto remove = removeButton("makerWrongRemove", "Remove the wrong answer", name);
    connect(remove, &QToolButton::clicked, this, [this, path] {
        add_->setFocus();
        form_.set(rows_.size() == 1 ? base_ : path, none);
    });
    head->addWidget(remove);
    column->addLayout(head);
    column->addWidget(new QLabel("Why not"));
    row.why = whyLines("makerWrongWhy");
    row.why->setAccessibleName("Why not, " + name);
    connect(row.why, &QPlainTextEdit::textChanged, this, [this, path, e = row.why] { form_.set(path + ".text", e->toPlainText()); });
    column->addWidget(row.why);
    column_->addWidget(row.box);
    rows_ << row;
    form_.watch(row.box);
}

// ---- Blanks ------------------------------------------------------------------

BlankRows::BlankRows(const QString &prefix, const QString &base, const FormAccess &form, bool judge)
    : prefix_(prefix), base_(base), form_(form), judge_(judge)
{
    column_ = plainColumn(this);
    column_->setSpacing(10);
}

QJsonObject BlankRows::blank(int row) const
{
    QJsonValue v = form_.step();
    for (const auto &key : base_.split('.')) v = v.toObject().value(key);
    return v.toArray().at(row).toObject();
}

QStringList BlankRows::answersOf(const QJsonObject &blank)
{
    QStringList list;
    for (const auto a : blank.value("check").toObject().value("accept").toArray()) list << a.toVariant().toString();
    return list;
}

void BlankRows::read(const QJsonArray &blanks)
{
    fitRows(column_, rows_, blanks.size(), [this] { addRow(); });
    for (int i = 0; i < blanks.size(); ++i) {
        const auto b = blanks[i].toObject(), check = b.value("check").toObject();
        const auto &row = rows_[i];
        const QString type = check.value("type").toString();
        row.id->setText(title(i, b));
        fill(row.name, b.value("label").toString());
        row.answers->setLines(answersOf(b));
        row.capitals->setChecked(check.value("case").toString() != "insensitive");
        row.capitals->setVisible(type != "integer");
        if (row.judge) row.judge->setCurrentIndex(type == "engine" ? 1 : 0);
        row.local->setVisible(type != "engine");
        row.wrong->read(b.value("feedback").toArray());
    }
}

QWidget *BlankRows::at(const QString &rest) const
{
    const int i = rest.section('[', 1).section(']', 0, 0).toInt();
    if (!rest.contains('[') || i >= rows_.size()) return nullptr;
    const QString part = rest.section(']', 1);
    if (part.startsWith(".feedback")) return rows_[i].wrong->at(part.mid(9));
    if (part.startsWith(".check")) return rows_[i].local->isVisibleTo(rows_[i].box) ? static_cast<QWidget *>(rows_[i].answers) : rows_[i].judge;
    return rows_[i].name;
}

void BlankRows::focusAnswer(int row)
{
    if (row < rows_.size()) rows_[row].answers->edits[0]->setFocus();
}

void BlankRows::addRow()
{
    const int i = int(rows_.size());
    const QString path = QString("%1[%2]").arg(base_).arg(i), what = prefix_.mid(5).toLower();   // "gap" or "blank"
    Row row{};
    row.box = new QWidget;
    auto column = plainColumn(row.box);
    auto head = new QHBoxLayout;
    head->setSpacing(2);
    row.id = bold({});
    row.id->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // a long answer must not widen the dock
    head->addWidget(row.id, 1);
    auto button = removeButton(prefix_ + "Remove", "Remove the " + what, QString("%1 %2").arg(what).arg(i + 1));
    connect(button, &QToolButton::clicked, this, [this, i] { remove(i); });
    head->addWidget(button);
    column->addLayout(head);
    const auto field = [](const QString &text, QWidget *control, QVBoxLayout *in) {
        auto label = new QLabel(text);
        label->setBuddy(control);
        if (control->accessibleName().isEmpty()) control->setAccessibleName(text);
        in->addWidget(label);
        in->addWidget(control);
    };
    row.name = new QLineEdit;
    row.name->setObjectName(prefix_ + "Name");
    connect(row.name, &QLineEdit::textEdited, this, [this, path](const QString &t) { form_.set(path + ".label", t); });
    field("Name in messages", row.name, column);
    if (judge_) {
        row.judge = combo(prefix_ + "Judge");
        row.judge->addItem("A list of right answers", false);
        row.judge->addItem("What the engine reads from the file", true);
        connect(row.judge, &QComboBox::activated, this, [this, i](int n) {
            if ((blank(i).value("check").toObject().value("type").toString() == "engine") != (n == 1)) judged(i, n == 1);
        });
        field("Judged by", row.judge, column);
    }
    row.local = new QWidget;
    auto inside = plainColumn(row.local);
    row.answers = new HintLines(prefix_ + "Answer", "Right answer", 6);
    row.answers->edits[0]->setPlaceholderText("Any of these is right");
    row.answers->typed = [this, i](int line, const QString &t) { setAnswer(i, line, t); };
    row.answers->left = [this, i, path] {
        if (blank(i).value("check").toObject().value("type").toString() == "engine") return;
        QStringList kept;
        const auto all = answersOf(blank(i));
        for (const auto &a : all) if (!a.trimmed().isEmpty()) kept << a;
        if (kept != all) form_.set(path + ".check.accept", QJsonArray::fromStringList(kept));
    };
    field("Right answers", row.answers, inside);
    row.capitals = new QCheckBox("Capital letters must match");
    row.capitals->setObjectName(prefix_ + "Capitals");
    connect(row.capitals, &QCheckBox::clicked, this, [this, path](bool on) { form_.set(path + ".check.case", on ? none : QJsonValue("insensitive")); });
    inside->addWidget(row.capitals);
    column->addWidget(row.local);
    row.wrong = new WrongAnswers(path + ".feedback", false, form_);
    column->addWidget(row.wrong);
    column_->addWidget(row.box);
    rows_ << row;
    form_.watch(row.box);
}

// Whole numbers are compared as numbers, so that 03 is 3; the rest as text.
void BlankRows::setAnswer(int row, int line, const QString &text)
{
    const QString path = QString("%1[%2].check").arg(base_).arg(row), item = QString("%1.accept[%2]").arg(path).arg(line);
    const auto now = blank(row);
    auto answers = answersOf(now);
    while (answers.size() <= line) answers << QString();
    answers[line] = text;
    bool whole = true;
    int given = 0;
    for (const auto &a : std::as_const(answers)) {
        if (a.trimmed().isEmpty()) continue;
        ++given;
        bool ok = false;
        a.trimmed().toLongLong(&ok);
        whole &= ok;
    }
    const QString type = given && whole ? "integer" : "token";
    if (type == now.value("check").toObject().value("type").toString()) return form_.set(item, text);
    form_.together("Edit step", [&] {
        form_.set(item, text);
        form_.set(path + ".type", type);
    });
}

} // namespace Learn
