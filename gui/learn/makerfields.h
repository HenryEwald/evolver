#pragma once
// D-297 Task 40: the fields the maker's About tab and step forms share.
#include "theme.h"

#include <QComboBox>
#include <QFontMetrics>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace Learn {

inline QLabel *note(const QString &text)
{
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setProperty("mutedNote", true);
    return label;
}

inline QPlainTextEdit *lines(const QString &name, const QString &placeholder)
{
    auto edit = new QPlainTextEdit;
    edit->setObjectName(name);
    edit->setPlaceholderText(placeholder);
    edit->setTabChangesFocus(true);
    Theme::frameFocus(edit);
    edit->setFixedHeight(edit->fontMetrics().lineSpacing() * 3 + 14);
    return edit;
}

// A longer name must not widen the dock.
inline QComboBox *combo(const QString &name)
{
    auto box = new QComboBox;
    box->setObjectName(name);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(12);
    box->setFocusPolicy(Qt::StrongFocus);
    return box;
}

// A field that already says it keeps its cursor.
inline void fill(QLineEdit *e, const QString &t) { if (e->text() != t) e->setText(t); }
inline void fill(QPlainTextEdit *e, const QString &t) { if (e->toPlainText() != t) e->setPlainText(t); }

inline QVBoxLayout *plainColumn(QWidget *owner)
{
    auto column = new QVBoxLayout(owner);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    return column;
}

} // namespace Learn
