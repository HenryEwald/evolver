// gui/tests/textreader.h
#pragma once
#include <QString>
#include <QStringList>
#include <cmath>
#include <functional>

namespace TestText {
// Reads the emitted integrand text the way the engine's grammar does for the
// operators the generator writes: ?: < + - * / ^, unary minus, sqrt, numbers
// and the names x, y, z, gx, gy, gz. Parsed once, evaluated many times.
using Node = std::function<double(const double *)>;
class TextReader {
public:
    explicit TextReader(const QString &text) : m_text(text) {}
    Node parse()
    {
        Node node = conditional();
        if (m_at != m_text.size())
            m_failed = true;
        return node;
    }
    bool failed() const { return m_failed; }

private:
    QChar peek() const { return m_at < m_text.size() ? m_text[m_at] : QChar(); }
    bool take(QChar c)
    {
        if (peek() != c)
            return false;
        ++m_at;
        return true;
    }
    Node conditional()
    {
        Node test = comparison();
        if (!take('?'))
            return test;
        Node yes = conditional();
        if (!take(':'))
            m_failed = true;
        Node no = conditional();
        return [test, yes, no](const double *v) { return test(v) != 0 ? yes(v) : no(v); };
    }
    Node comparison()
    {
        Node left = sum();
        if (!take('<'))
            return left;
        Node right = sum();
        return [left, right](const double *v) { return left(v) < right(v) ? 1.0 : 0.0; };
    }
    Node sum()
    {
        Node left = product();
        while (peek() == '+' || peek() == '-') {
            const bool plus = take('+');
            if (!plus)
                take('-');
            Node right = product();
            Node previous = left;
            left = [previous, right, plus](const double *v) { return plus ? previous(v) + right(v) : previous(v) - right(v); };
        }
        return left;
    }
    Node product()
    {
        Node left = unary();
        while (peek() == '*' || peek() == '/') {
            const bool times = take('*');
            if (!times)
                take('/');
            Node right = unary();
            Node previous = left;
            left = [previous, right, times](const double *v) { return times ? previous(v) * right(v) : previous(v) / right(v); };
        }
        return left;
    }
    Node unary()
    {
        if (take('-')) {
            Node inner = unary();
            return [inner](const double *v) { return -inner(v); };
        }
        return power();
    }
    Node power()
    {
        Node base = atom();
        if (!take('^'))
            return base;
        Node exponent = unary();
        return [base, exponent](const double *v) { return std::pow(base(v), exponent(v)); };
    }
    Node atom()
    {
        if (take('(')) {
            Node inner = conditional();
            if (!take(')'))
                m_failed = true;
            return inner;
        }
        const int start = m_at;
        if (peek().isDigit() || peek() == '.') {
            while (peek().isDigit() || peek() == '.')
                ++m_at;
            if (peek() == 'e') {
                ++m_at;
                if (peek() == '-' || peek() == '+')
                    ++m_at;
                while (peek().isDigit())
                    ++m_at;
            }
            const double value = m_text.mid(start, m_at - start).toDouble();
            return [value](const double *) { return value; };
        }
        while (peek().isLetter())
            ++m_at;
        const QString name = m_text.mid(start, m_at - start);
        if (name == "sqrt") {
            Node inner = atom();
            return [inner](const double *v) { return std::sqrt(inner(v)); };
        }
        const QStringList names = {"x", "y", "z", "gx", "gy", "gz"};
        const int index = names.indexOf(name);
        if (index < 0) {
            m_failed = true;
            return [](const double *) { return 0.0; };
        }
        return [index](const double *v) { return v[index]; };
    }
    QString m_text;
    int m_at = 0;
    bool m_failed = false;
};
}
