#pragma once
// D-297 Task 40: the fields the maker's About tab and step forms share.
#include <QComboBox>
#include <QFontMetrics>
#include <QLabel>
#include <QPlainTextEdit>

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

} // namespace Learn
