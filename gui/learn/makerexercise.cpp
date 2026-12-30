// D-297 Task 43: the maker's form for a blank and a repair step. The author
// works on a copy in the Editor; the draft holds what was kept of it.
#include "learn/advice.h"
#include "learn/makerrows.h"

#include "atomicwrite.h"
#include "authoring/validation.h"
#include "ide/feeditor.h"
#include "learn/exercisemake.h"
#include "learn/learncard.h"
#include "learn/stepchoices.h"
#include "theme.h"
#include "tutorial/enginerun.h"
#include "tutorial/exerciseview.h"

#include <Qsci/qsciscintillabase.h>

#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>
#include <cmath>

namespace Learn {

namespace {

const QJsonValue none(QJsonValue::Undefined);
using SB = QsciScintillaBase;
using Tutorial::BlankRange;

QByteArray plainLines(QByteArray bytes) { return bytes.replace("\r\n", "\n"); }

class ExerciseForm : public StepForm
{
public:
    ExerciseForm(const QString &kind, Draft &draft, QObject *keys) : StepForm(kind, draft, keys), repair_(kind == "repair") {}

protected:
    void addOwn() override
    {
        auto label = new QLabel("Datafile");
        label->setContentsMargins(0, 8, 0, 0);
        column_->addWidget(label);
        const auto button = [this](const QString &name, const QString &text, const QString &icon, auto run) {
            auto b = new EnterButton(text);
            b->setObjectName(name);
            Theme::setRole(b, "command", icon);
            connect(b, &QPushButton::clicked, this, run);
            return b;
        };
        const auto line = [this](std::initializer_list<QWidget *> widgets) {
            auto row = new QHBoxLayout;
            row->setSpacing(6);
            for (auto w : widgets) row->addWidget(w);
            row->addStretch();
            column_->addLayout(row);
        };
        open_ = button("makerExerciseOpen", "Open in the Editor", "file-text", [this] { openCopy(); });
        choose_ = button("makerExerciseChoose", "Choose file", "folder-open", [this] { chooseFile(); });
        line({open_, choose_});
        state_ = note({});
        state_->setObjectName("makerExerciseState");
        column_->addWidget(state_);
        if (repair_) {
            keep_ = button("makerExerciseKeep", "Use as the faulty file", "save", [this] { keep(); });
            line({keep_});
            problem_ = combo("makerRepairProblem");
            problem_->setPlaceholderText("Choose the error the learner is shown");
            connect(problem_, &QComboBox::activated, this, [this](int i) { set("exercise.repair.problem", problem_->itemData(i)
                                                                                    .toString()); });
            field("Error in Problems", problem_);
        } else {
            blank_ = button("makerBlank", "Make this a blank", "plus", [this] { makeBlank(); });
            line({blank_});
            keep_ = button("makerExerciseKeep", "Keep the edits", "save", [this] { keep(); });
            line({keep_});
            blanks_ = new BlankRows("makerBlank", "exercise.blanks", access(), true);
            blanks_->title = [](int i, const QJsonObject &b) { return QString("Blank %1: %2").arg(i + 1).arg(solutionOf(b)); };
            blanks_->remove = [this](int i) { removeBlank(i); };
            blanks_->judged = [this](int i, bool engine) { setJudge(i, engine); };
            blanks_->setContentsMargins(0, 8, 0, 0);
            column_->addWidget(blanks_);
        }
        auto reads = new QLabel(repair_ ? "What the engine must read from the repaired file" : "What the engine must read from the file");
        reads->setWordWrap(true);
        reads->setContentsMargins(0, 8, 0, 0);
        column_->addWidget(reads);
        auto list = new QWidget;
        reads_ = plainColumn(list);
        reads_->setSpacing(10);
        column_->addWidget(list);
        readAdd_ = addButton("makerReadAdd", "Add value", column_);
        connect(readAdd_, &QPushButton::clicked, this, [this] {
            const int i = int(readRows_.size());
            set(QString("exercise.engine[%1]").arg(i), QJsonObject{{"value", ""}});
            if (i < readRows_.size()) readRows_[i].value->setFocus();
            readValues();
        });
        explanation_ = lines("makerExerciseExplanation", "Shown when the check passes");
        connect(explanation_, &QPlainTextEdit::textChanged, this, [this] { setText(explanationPath(), explanation_->toPlainText()); });
        field("Explanation", explanation_);
        check_ = button("makerExerciseCheck", "Check with the engine", "check", [this] { check(); });
        line({check_});
        result_ = note({});
        result_->setObjectName("makerExerciseResult");
        result_->hide();
        column_->addWidget(result_);

        look_ = new QTimer(this);   // the Editor changes and checks its copy by itself
        look_->setInterval(400);
        connect(look_, &QTimer::timeout, this, [this] { if (isVisible()) showState(); });
        look_->start();
    }

    void readOwn(const QJsonObject &o) override
    {
        const auto e = o.value("exercise").toObject();
        const QString id = draft_.stepId(step_);
        const QByteArray stored = document();
        if (id != id_ || e != seen_ || stored != seenFile_) {   // what was checked is no longer what is there
            cancel();
            tell({});
        }
        if (id != id_) values_.clear();
        if (id != id_) detach();
        id_ = id;
        seen_ = e;
        seenFile_ = stored;
        follow();
        if (blanks_) blanks_->read(blankList());
        readReads(e.value("engine").toArray());
        fill(explanation_, (repair_ ? e.value("repair").toObject() : e).value("explanation").toString());
        showState();
    }

    QWidget *ownField(const QString &name) override
    {
        if (!name.startsWith("exercise")) return nullptr;
        const QString part = name.section('.', 1).section('[', 0, 0);
        if (part.endsWith("explanation")) return explanation_;
        if (part == "repair.problem" || part == "repair") return problem_ ? static_cast<QWidget *>(problem_) : open_;
        if (part == "blanks" && blanks_) {
            auto w = blanks_->at(name.mid(15));
            return w ? w : blank_;
        }
        if (part == "engine") {
            const int i = name.section('[', 1).section(']', 0, 0).toInt();
            if (!name.contains('[') || i >= readRows_.size()) return readAdd_;
            const auto &row = readRows_[i];
            const QString key = name.section(']', 1);
            return key == ".equals" ? static_cast<QWidget *>(row.equals) : key == ".tolerance" ? row.tolerance
                 : key == ".wrong" ? static_cast<QWidget *>(row.wrong) : row.value;
        }
        return document().isEmpty() && !canOpen() ? choose_ : open_;
    }

private:
    // ---- The files

    QJsonObject exercise() const { return step().value("exercise").toObject(); }
    QJsonArray blankList() const { return exercise().value("blanks").toArray(); }
    QString explanationPath() const { return repair_ ? "exercise.repair.explanation" : "exercise.explanation"; }
    QString documentName() const { return exercise().value("document").toString(); }
    QString solvedName() const { return exercise().value("repair").toObject().value("solved").toString(); }
    bool detached() const { return documentName() == "detached"; }
    QString practiceName() const { return draft_.lesson().value("practice").toObject().value("model").toString(); }

    // The step's own file, with its edits made; empty when it has none.
    QByteArray document(QString *why = nullptr) const
    {
        const QByteArray bytes = plainLines(draft_.files().value(documentName()));
        const auto list = exercise().value("edits").toArray();
        if (bytes.isEmpty() || list.isEmpty()) return bytes;
        QList<Tutorial::TemplateEdit> edits;
        for (const auto v : list) edits << Tutorial::TemplateEdit{v.toObject().value("find").toString(), v.toObject().value("replace").toString()};
        QByteArray out;
        QString problem;
        if (Tutorial::applyEdits(bytes, edits, &out, &problem)) return out;
        if (why) *why = problem;
        return {};
    }
    // What a new copy starts from: the step's file, or the one it is made from.
    QString baseName() const { return !documentName().isEmpty() ? documentName() : !solvedName().isEmpty() ? solvedName() : practiceName(); }
    QByteArray base() const { return documentName().isEmpty() ? plainLines(draft_.files().value(baseName())) : document(); }
    bool canOpen() const { return !detached() && !base().isEmpty(); }
    // The name of the step's own file, made from the first one's.
    QString ownName(const QByteArray &bytes) const
    {
        const QString now = documentName();
        if (!now.isEmpty() && !usedElsewhere(draft_, step_, now)) return now;
        const QFileInfo info(baseName());
        const QString ending = repair_ ? "-fault" : "-blanks";
        QString stem = info.completeBaseName();
        if (!stem.endsWith(ending)) stem += ending;
        return freeName(draft_, stem + ".fe", bytes);
    }

    void chooseFile()
    {
        const QString path = desk_->chooseFile ? desk_->chooseFile() : QString();
        if (path.isEmpty()) return;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return tell(QDir::toNativeSeparators(path) + " could not be read: " + file.errorString(), true);
        const QByteArray bytes = file.readAll();
        const QString name = freeName(draft_, QFileInfo(path).fileName(), bytes);
        detach();
        together("Choose datafile", [&] {
            draft_.addFile(name, bytes);
            set("exercise.edits", none);
            if (repair_) {
                set("exercise.document", none);
                set("exercise.repair.problem", none);
                set("exercise.repair.solved", name);
            } else {
                set("exercise.document", name);
                set("exercise.blanks", none);
                dropTarget();
                auto kept = QJsonArray();
                for (const auto v : exercise().value("engine").toArray())
                    if (!v.toObject().contains("blank")) kept << v;
                set("exercise.engine", kept.isEmpty() ? none : QJsonValue(kept));
            }
        });
    }

    // ---- The copy in the Editor

    Ide::FeEditor *editor() const { return view_ && view_->alive() ? view_->editor() : nullptr; }

    // The view marks the blanks and keeps their places while the author types.
    void attach(Ide::FeEditor *e, const QString &path, const QList<BlankRange> &ranges)
    {
        Tutorial::Exercise shown;
        ids_.clear();
        for (const auto v : blankList()) {
            Tutorial::BlankDef b;
            b.id = v.toObject().value("id").toString();
            b.label = v.toObject().value("label").toString();
            shown.blanks << b;
            ids_ << b.id;
        }
        view_.reset();
        view_ = std::make_unique<Tutorial::ExerciseView>(e, shown, ranges);
        path_ = path;
        desk_->copies.insert(id_, path);
    }
    void detach()
    {
        view_.reset();
        path_.clear();
        ids_.clear();
    }

    // After a change of the draft: the marks follow it when the copy still has its text.
    void follow()
    {
        if (view_ && !view_->alive()) detach();
        QStringList ids;
        for (const auto v : blankList()) ids << v.toObject().value("id").toString();
        if (view_ && ids == ids_) return;
        const QString path = view_ ? path_ : desk_->copies.value(id_);
        auto e = view_ ? editor() : !path.isEmpty() && desk_->shown ? desk_->shown(path) : nullptr;
        QList<BlankRange> ranges;
        const QByteArray text = filledIn(base(), blankList(), true, &ranges);
        if (e && e->text().toUtf8() == text) attach(e, path, ranges);
        else detach();
    }

    bool openCopy()
    {
        QString why;
        if (auto e = editor()) {   // only to the front, with what was typed in it
            desk_->open(path_, &why);
            e->setFocus();
            return true;
        }
        if (detached()) return tell("This exercise uses the source that the learner opens with Detach, so there is no file to open here.", true), false;
        if (!documentName().isEmpty() && document(&why).isEmpty())
            return tell("The step's file cannot be opened: " + (why.isEmpty() ? documentName() + " is empty or missing" : why) + ".", true), false;
        if (!canOpen()) {
            tell("Choose a datafile first, or a practice file under About.", true);
            choose_->setFocus();
            return false;
        }
        QList<BlankRange> ranges;
        const QByteArray text = filledIn(base(), blankList(), true, &ranges);
        const QFileInfo name(documentName().isEmpty() ? ownName(text) : documentName());
        QDir().mkpath(desk_->folder);
        QString path = desk_->folder + "/" + name.fileName();
        for (int n = 2;; ++n) {
            auto there = desk_->shown(path);
            if (!there || there->text().toUtf8() == text) break;   // an open one may have edits
            path = QString("%1/%2-%3.fe").arg(desk_->folder, name.completeBaseName()).arg(n);
        }
        auto e = desk_->shown(path);
        if (!e && !AtomicWrite::replace(path, text, &why))
            return tell("The copy could not be written: " + QDir::toNativeSeparators(path), true), false;
        e = desk_->open(path, &why);
        if (!e) return tell("The Editor did not open the copy. " + why, true), false;
        if (e->text().toUtf8() != text) return tell("The Editor shows other text than the file has, so it cannot be used here. Save the file as UTF-8.", true), false;
        attach(e, path, ranges);
        tell({});
        showState();
        e->setFocus();
        return true;
    }

    // What the copy holds now: the blanks that are still in it, with their answers.
    struct Copy {
        QByteArray text, templ;
        QJsonArray blanks;
        QStringList gone;
    };
    Copy copy() const
    {
        Copy c;
        c.text = view_->text();
        const auto list = blankList();
        const auto &ranges = view_->ranges();
        QList<BlankRange> left;
        for (int i = 0; i < list.size() && i < ranges.size(); ++i) {
            auto b = list[i].toObject();
            if (ranges[i].lost) { c.gone << b.value("id").toString(); continue; }
            const QString was = solutionOf(b), now = view_->answer(i);
            if (now != was) {
                b.insert("solution", now);
                auto check = b.value("check").toObject();
                const auto accept = check.value("accept").toArray();
                if (accept.size() == 1 && accept[0].toVariant().toString() == was) b.insert("check", localCheck(now));
            }
            c.blanks << b;
            left << ranges[i];
        }
        c.templ = markedUp(c.text, c.blanks, left);
        return c;
    }
    bool edited() const
    {
        if (!editor()) return false;
        const auto c = copy();
        return c.templ != base() || c.blanks != blankList();
    }

    static QJsonObject localCheck(const QString &answer)
    {
        bool whole = false;
        answer.toLongLong(&whole);
        QJsonObject check{{"type", whole ? "integer" : "token"}, {"accept", QJsonArray{answer}}, {"case", "insensitive"}};
        if (answer.contains(' ')) check.insert("whitespace", "collapse");
        return check;
    }

    void dropTarget()
    {
        const QString target = step().value("target").toString();
        if (!target.startsWith("blank:")) return;
        set("target", none);
        set("tag", none);
    }

    // Writes the file and the blanks into the draft, as one change.
    void store(const QString &what, const QByteArray &templ, const QJsonArray &blanks, const QStringList &gone = {}, const std::function<void()> &more = {})
    {
        const QString name = ownName(templ);
        together(what, [&] {
            draft_.addFile(name, templ);
            set("exercise.document", name);
            set("exercise.edits", none);
            if (!repair_) set("exercise.blanks", blanks.isEmpty() ? none : QJsonValue(blanks));
            if (!gone.isEmpty()) {
                QJsonArray kept;
                for (const auto v : exercise().value("engine").toArray())
                    if (!gone.contains(v.toObject().value("blank").toString())) kept << v;
                set("exercise.engine", kept.isEmpty() ? none : QJsonValue(kept));
                if (gone.contains(step().value("target").toString().mid(6))) dropTarget();
            }
            if (more) more();
        });
    }
    void saveCopy() { if (desk_->save && !path_.isEmpty()) desk_->save(path_); }

    void keep()
    {
        if (!editor()) {
            if (openCopy()) tell(repair_ ? "Add a fault to this copy, then choose Use as the faulty file." : "Edit this copy, then choose Keep the edits.");
            return;
        }
        if (!edited()) return tell(repair_ ? "Add a fault to the copy in the Editor first." : "The copy in the Editor has no new edits.", true);
        const auto c = copy();
        if (repair_) {
            const QString from = baseName();
            if (!solvedName().isEmpty() && c.text == plainLines(draft_.files().value(solvedName())))
                return tell("The copy has no fault now: it is the same as " + solvedName() + ".", true);
            const auto errors = desk_->problems(path_);
            store("Set faulty file", c.text, {}, {}, [&] {
                if (documentName() != from && solvedName().isEmpty()) set("exercise.repair.solved", from);
                const QString now = exercise().value("repair").toObject().value("problem").toString();
                bool listed = false;
                for (const auto &e : errors) listed |= finds(now, e);
                if (!listed && !errors.isEmpty()) set("exercise.repair.problem", problemPattern(errors.first()));
            });
            saveCopy();
            return tell(errors.isEmpty() ? QString("Kept. Choose the error when the Editor has listed it.") : QString("Kept as %1.").arg(documentName()));
        }
        store("Keep edits", c.templ, c.blanks, c.gone);
        saveCopy();
        tell(c.gone.isEmpty() ? QString("Kept.") : QString("Kept. %1 went with the text around it.").arg(c.gone.size() == 1 ? "A blank" : "Blanks"));
    }

    // ---- Blanks

    void makeBlank()
    {
        if (!editor()) {
            if (openCopy()) tell("Select the text that the learner has to fill in, then choose Make this a blank again.");
            return;
        }
        auto e = editor();
        const QByteArray text = view_->text();
        qint64 begin = e->SendScintilla(SB::SCI_GETSELECTIONSTART), end = e->SendScintilla(SB::SCI_GETSELECTIONEND);
        const auto space = [&](qint64 at) { return QByteArray(" \t\r\n").contains(text.at(at)); };
        while (begin < end && space(begin)) ++begin;
        while (end > begin && space(end - 1)) --end;
        if (begin == end) return tell("Select the text that the learner has to fill in first.", true);
        const QByteArray picked = text.mid(begin, end - begin);
        if (picked.contains('\n')) return tell("A blank is a part of one line. Select less.", true);
        for (const auto &r : view_->ranges())
            if (!r.lost && begin <= r.end && end >= r.begin) return tell("This touches another blank. Leave some text between them.", true);
        auto c = copy();
        QStringList ids;
        for (const auto v : blankList()) ids << v.toObject().value("id").toString();
        int n = 1;
        while (ids.contains("blank" + QString::number(n))) ++n;
        const QString id = "blank" + QString::number(n), answer = QString::fromUtf8(picked);
        c.blanks << QJsonObject{{"id", id}, {"label", QString("Blank %1").arg(n)}, {"solution", answer}, {"check", localCheck(answer)}};
        QList<BlankRange> ranges;
        for (const auto &r : view_->ranges()) if (!r.lost) ranges << r;
        ranges << BlankRange{begin, end, false};
        const int row = int(c.blanks.size()) - 1;
        store("Make a blank", markedUp(text, c.blanks, ranges), c.blanks, c.gone, [&] {
            if (step().value("target").toString().isEmpty()) set("target", "blank:" + id);   // the card stands beside it
        });
        saveCopy();
        tell({});
        blanks_->focusAnswer(row);
    }

    // The answer stays in the file as plain text.
    void removeBlank(int i)
    {
        const QString id = blankList().at(i).toObject().value("id").toString();
        auto c = editor() ? copy() : Copy{{}, base(), blankList(), {}};   // with what was typed in the copy
        for (int k = int(c.blanks.size()) - 1; k >= 0; --k) {
            const auto b = c.blanks[k].toObject();
            if (b.value("id").toString() != id) continue;
            c.templ.replace("{{blank:" + id.toUtf8() + "}}", solutionOf(b).toUtf8());
            c.blanks.removeAt(k);
        }
        blank_->setFocus();
        store("Remove blank", c.templ, c.blanks, c.gone + QStringList{id});
    }

    void setJudge(int i, bool engine)
    {
        const auto b = blankList().at(i).toObject();
        const QString id = b.value("id").toString(), path = QString("exercise.blanks[%1]").arg(i);
        auto reads = exercise().value("engine").toArray();
        if (!engine)
            for (int k = int(reads.size()) - 1; k >= 0; --k)
                if (reads[k].toObject().value("blank").toString() == id) reads.removeAt(k);
        together("Change judge", [&] {
            set(path + ".check", engine ? QJsonObject{{"type", "engine"}} : localCheck(solutionOf(b)));
            if (engine) set(path + ".choices", none);   // a list to choose from needs its own right answers
            if (engine) reads << QJsonObject{{"value", ""}, {"blank", id}};
            set("exercise.engine", reads.isEmpty() ? none : QJsonValue(reads));
        });
        if (engine) readValues();
    }

    // ---- What the engine must read

    struct Read {
        QWidget *box;
        QLabel *name;
        QComboBox *value;
        NumberField *equals, *tolerance;
        QPlainTextEdit *wrong;
    };

    void readReads(const QJsonArray &list)
    {
        fitRows(reads_, readRows_, list.size(), [this] { addRead(); });
        const auto blanks = blankList();
        for (int i = 0; i < list.size(); ++i) {
            const auto o = list[i].toObject();
            const auto &row = readRows_[i];
            QString name = QString("Value %1").arg(i + 1);
            for (int b = 0; b < blanks.size(); ++b)
                if (const QString id = blanks[b].toObject().value("id").toString(); !id.isEmpty() && id == o.value("blank").toString())
                    name += QString(", for blank %1").arg(b + 1);
            row.name->setText(name);
            row.equals->setValue(o.value("equals"));
            row.tolerance->setValue(o.value("tolerance"));
            fill(row.wrong, o.value("wrong").toString());
        }
        listValues();
    }

    void listValues()
    {
        const auto list = exercise().value("engine").toArray();
        for (int i = 0; i < readRows_.size() && i < list.size(); ++i) {
            auto box = readRows_[i].value;
            const QString now = list[i].toObject().value("value").toString();
            QStringList want, have;
            auto choices = values_;
            bool known = now.isEmpty();
            for (const auto &c : std::as_const(choices)) known |= c.path == now;
            if (!known) choices << ValueChoice{now, valueLabel(now), {}};
            for (const auto &c : std::as_const(choices)) want << (c.value.isEmpty() ? c.label : c.label + ": " + QString::number(c.value.toDouble(), 'g', 8));
            for (int k = 0; k < box->count(); ++k) have << box->itemText(k);
            if (want != have) {
                box->clear();
                for (int k = 0; k < choices.size(); ++k) box->addItem(want[k], choices[k].path);
                box->view()->setMinimumWidth(box->view()->sizeHintForColumn(0) + 24);
            }
            box->setPlaceholderText(values_.isEmpty() ? "Check with the engine lists them" : "Choose a value");
            box->setCurrentIndex(now.isEmpty() ? -1 : box->findData(now));
        }
    }

    void addRead()
    {
        const int i = int(readRows_.size());
        const QString path = QString("exercise.engine[%1]").arg(i), what = QString("value %1").arg(i + 1);
        Read row{};
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        auto head = new QHBoxLayout;
        head->setSpacing(2);
        row.name = bold({});
        head->addWidget(row.name);
        head->addStretch();
        auto remove = removeButton("makerReadRemove", "Remove the value", what);
        connect(remove, &QToolButton::clicked, this, [this, path] {
            readAdd_->setFocus();
            set(exercise().value("engine").toArray().size() == 1 ? QString("exercise.engine") : path, none);
        });
        head->addWidget(remove);
        column->addLayout(head);
        row.value = combo("makerReadValue");
        row.value->setAccessibleName("V" + what.mid(1));
        connect(row.value, &QComboBox::activated, this, [this, path, box = row.value](int k) { chooseValue(path, box->itemData(k).toString()); });
        column->addWidget(row.value);
        row.equals = new NumberField("makerReadEquals");
        row.equals->typed = [this, path](const QJsonValue &v) { set(path + ".equals", v); };
        field("Right value", row.equals, column);
        row.tolerance = new NumberField("makerReadTolerance");
        row.tolerance->setPlaceholderText("How far off is still right");
        row.tolerance->typed = [this, path](const QJsonValue &v) { set(path + ".tolerance", v); };
        field("Tolerance", row.tolerance, column);
        row.wrong = whyLines("makerReadWrong");
        row.wrong->setPlaceholderText("Shown when it differs. {value} is what the engine read.");
        connect(row.wrong, &QPlainTextEdit::textChanged, this, [this, path, e = row.wrong] { setText(path + ".wrong", e->toPlainText()); });
        field("Why not", row.wrong, column);
        reads_->addWidget(row.box);
        readRows_ << row;
        watch(row.box);
    }

    // The right value is what the engine read from the author's own file.
    void chooseValue(const QString &path, const QString &value)
    {
        const int at = path.section('[', 1).section(']', 0, 0).toInt();
        if (exercise().value("engine").toArray().at(at).toObject().value("value").toString() == value) return;
        QJsonValue equals = none, tolerance = none;
        for (const auto &c : std::as_const(values_))
            if (c.path == value && !c.value.isEmpty()) {
                const double v = c.value.toDouble();
                const bool counted = value.startsWith("counts.") || value == "space_dimension";
                equals = v;
                tolerance = counted ? 0.0 : v == 0 ? 1e-9 : std::pow(10, std::floor(std::log10(std::abs(v))) - 6);
            }
        together("Choose value", [&] {
            set(path + ".value", value);
            set(path + ".equals", equals);
            set(path + ".tolerance", tolerance);
        });
    }

    // ---- The check

    QByteArray solvedText(QString *why) const
    {
        if (!repair_) return filledIn(base(), blankList(), true);
        if (const auto bytes = draft_.files().value(solvedName()); !bytes.isEmpty()) return plainLines(bytes);
        if (documentName().isEmpty()) return base();
        if (edited()) return view_->text();   // a copied tutorial has no such file: the author repairs the copy
        *why = "This tutorial has no repaired file to compare with. Open the file in the Editor, repair it there, then check again.";
        return {};
    }

    void readValues()
    {
        QString why;
        const QByteArray text = solvedText(&why);
        if (text.isEmpty()) return;
        run(text, "Reading the values.", [this](const Tutorial::EngineRun &r) {
            values_ = loadedChoices(r.state);
            listValues();
            tell(r.accepted ? QString() : "The engine does not load the file: " + (r.firstError.isEmpty() ? r.failure : r.firstError), !r.accepted);
        });
    }

    void check()
    {
        const auto e = exercise();
        if (detached()) return tell("This exercise uses the source that the learner opens with Detach. Test it instead.", true);
        if (documentName().isEmpty() || (!repair_ && blankList().isEmpty()))
            return tell(repair_ ? "Add a fault in the Editor and choose Use as the faulty file first." : "Make a blank first.", true);
        if (!repair_ && edited()) return tell("The copy in the Editor has edits. Choose Keep the edits first.", true);
        // The loader has the last word on the fields.
        QString problem;
        const auto parsed = Tutorial::parseExercise(e, "/lesson.json", [&](const QString &f, const QString &message) {
            if (problem.isEmpty()) problem = f + " " + message;
        });
        if (!problem.isEmpty() && !(problem.startsWith("exercise.engine") && values_.isEmpty()))
            return tell(problem.startsWith("exercise.repair.problem") ? QString("Choose the error the learner is shown first.")
                                                                       : "Something is still missing; Check lists it. " + problem + ".", true);
        QString why;
        const QByteArray solved = solvedText(&why);
        if (solved.isEmpty()) return tell(why.isEmpty() ? QString("The file is empty.") : why, true);
        if (repair_ && !edited() && editor()) {
            bool listed = false;
            const auto errors = desk_->problems(path_);
            for (const auto &p : errors) listed |= finds(parsed.repair.problem, p);
            if (!listed) return tell(errors.isEmpty() ? QString("Problems lists no error for the faulty file yet. Check again in a moment.")
                                                      : QString("Problems does not list the error you chose. Choose one from the list."), true);
        }
        const QByteArray start = repair_ ? document() : filledIn(base(), blankList(), false);
        QStringList answers;
        for (const auto v : blankList()) answers << solutionOf(v.toObject());
        QList<BlankRange> ranges;
        filledIn(base(), blankList(), true, &ranges);
        run(solved, "Loading both files in a separate engine.", [=, this](const Tutorial::EngineRun &first) {
            values_ = loadedChoices(first.state);
            listValues();
            if (!problem.isEmpty()) return tell("Something is still missing; Check lists it. " + problem + ".", true);
            run(start, "Loading both files in a separate engine.", [=, this](const Tutorial::EngineRun &second) {
                const auto made = compareRuns(parsed, answers, ranges, first, second);
                // Check lists a failure until the exercise or its files change.
                const QString id = draft_.stepId(step_);
                if (made.ok || first.infrastructure || second.infrastructure) desk_->failed.remove(id);
                else desk_->failed.insert(id, {exerciseKey(draft_, step_), made.text});
                tell(made.text, !made.ok);
            });
        });
    }

    // One file in an engine of its own. The live model is never touched.
    void run(const QByteArray &text, const QString &saying, const std::function<void(const Tutorial::EngineRun &)> &then)
    {
        cancel();
        const QString exe = desk_->engineExecutable ? desk_->engineExecutable() : QString();
        if (exe.isEmpty()) return tell("Could not check: there is no engine program.", true);
        QDir().mkpath(desk_->folder);
        auto v = new Authoring::DisposableValidation(this);
        v->runCommands = true;   // as the learner's own check: an answer can be in the read section
        running_ = v;
        QPointer<Authoring::DisposableValidation> self(v);
        v->completed = [this, self, then](const Authoring::ValidationResult &) {
            QTimer::singleShot(0, this, [this, self, then] {   // not inside its own call: it is deleted here
                if (!self || self != running_) return;
                const auto r = Tutorial::engineRun(self->result());
                running_ = nullptr;
                self->deleteLater();
                check_->setEnabled(true);
                then(r);
            });
        };
        check_->setEnabled(false);
        tell(saying);
        v->startDatafile(text, exe, desk_->folder);
    }
    void cancel()
    {
        if (running_) delete running_.data();
        running_ = nullptr;
        check_->setEnabled(true);
    }

    // ---- What is shown

    void tell(const QString &text, bool problem = false)
    {
        result_->setText(text);
        result_->setProperty("mutedNote", !problem);
        result_->style()->unpolish(result_);
        result_->style()->polish(result_);
        result_->setVisible(!text.isEmpty());
    }

    static bool finds(const QString &pattern, const QString &message)
    {
        return !pattern.isEmpty() && QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption).match(message).hasMatch();
    }

    void showState()
    {
        if (view_ && !view_->alive()) detach();   // its tab was closed
        const bool open = editor(), changed = edited();
        QString text;
        if (detached()) text = "The learner's own source, from Detach.";
        else if (!canOpen()) text = documentName().isEmpty() ? QString("No datafile yet.") : documentName() + " cannot be read.";
        else if (repair_ && documentName().isEmpty())
            text = open ? "Add a fault to the copy in the Editor, such as a wrong vertex number." : "From " + baseName() + ". Open it and add a fault.";
        else if (repair_) text = documentName() + " has the fault." + (changed ? " The copy in the Editor differs from it." : "");
        else if (changed) text = "The copy in the Editor has edits that are not kept.";
        else if (blankList().isEmpty()) text = open ? QString("Select the text that the learner has to fill in.") : "From " + baseName() + ". Open it and select the text to fill in.";
        else text = "The blanks are in " + documentName() + ".";
        if (state_->text() != text) state_->setText(text);
        open_->setEnabled(canOpen());
        keep_->setEnabled(repair_ ? changed || !open : changed);
        if (problem_) listProblems();
    }

    void listProblems()
    {
        if (problem_->view()->isVisible()) return;
        const QString now = exercise().value("repair").toObject().value("problem").toString();
        QStringList texts = editor() ? desk_->problems(path_) : QStringList(), patterns;
        texts.removeDuplicates();
        int at = -1;
        for (int i = 0; i < texts.size(); ++i) {
            patterns << problemPattern(texts[i]);
            if (at < 0 && finds(now, texts[i])) { at = i; patterns[i] = now; }
        }
        if (at < 0 && !now.isEmpty()) {
            at = int(texts.size());
            texts << QString(now).remove('\\');
            patterns << now;
        }
        QStringList have, had;
        for (int i = 0; i < problem_->count(); ++i) { have << problem_->itemText(i); had << problem_->itemData(i).toString(); }
        if (have != texts || had != patterns) {
            problem_->clear();
            for (int i = 0; i < texts.size(); ++i) {
                problem_->addItem(texts[i], patterns[i]);
                problem_->setItemData(i, texts[i], Qt::ToolTipRole);
            }
            problem_->view()->setMinimumWidth(qMin(600, problem_->view()->sizeHintForColumn(0) + 24));
        }
        if (problem_->currentIndex() != at) problem_->setCurrentIndex(at);
        problem_->setEnabled(problem_->count() > 0);
        problem_->setToolTip(at < 0 ? QString() : texts[at]);
    }

    const bool repair_;
    QPushButton *open_ = nullptr, *choose_ = nullptr, *blank_ = nullptr, *keep_ = nullptr, *readAdd_ = nullptr, *check_ = nullptr;
    QLabel *state_ = nullptr, *result_ = nullptr;
    QComboBox *problem_ = nullptr;
    BlankRows *blanks_ = nullptr;
    QVBoxLayout *reads_ = nullptr;
    QList<Read> readRows_;
    QPlainTextEdit *explanation_ = nullptr;
    QTimer *look_ = nullptr;

    std::unique_ptr<Tutorial::ExerciseView> view_;   // of the copy in the Editor
    QString path_, id_;
    QStringList ids_;                                // the blanks the view has
    QJsonObject seen_;
    QByteArray seenFile_;
    QList<ValueChoice> values_;                      // read from the solved file
    QPointer<Authoring::DisposableValidation> running_;
};

} // namespace

StepForm *makeExerciseForm(const QString &kind, Draft &draft, QObject *keys) { return new ExerciseForm(kind, draft, keys); }

} // namespace Learn
