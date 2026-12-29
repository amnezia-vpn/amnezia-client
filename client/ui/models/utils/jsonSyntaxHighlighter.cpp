#include "jsonSyntaxHighlighter.h"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>

#include <utility>

#include "logger.h"

namespace
{
    Logger logger("JsonSyntaxHighlighter");
}

JsonSyntaxHighlighter::JsonSyntaxHighlighter(QObject *parent) : QSyntaxHighlighter(parent)
{
}

QQuickTextDocument *JsonSyntaxHighlighter::textDocument() const
{
    return m_textDocument;
}

void JsonSyntaxHighlighter::setTextDocument(QQuickTextDocument *document)
{
    if (m_textDocument == document) {
        return;
    }
    m_textDocument = document;
    setDocument(document ? document->textDocument() : nullptr);
    logger.info() << "setTextDocument:" << (document ? "attached" : "detached");
    emit textDocumentChanged();
}

QColor JsonSyntaxHighlighter::valueColor() const
{
    return m_valueColor;
}

void JsonSyntaxHighlighter::setValueColor(const QColor &color)
{
    if (m_valueColor == color) {
        return;
    }
    m_valueColor = color;
    emit styleChanged();
    rehighlight();
}

QColor JsonSyntaxHighlighter::errorColor() const
{
    return m_errorColor;
}

void JsonSyntaxHighlighter::setErrorColor(const QColor &color)
{
    if (m_errorColor == color) {
        return;
    }
    m_errorColor = color;
    emit styleChanged();
    rehighlight();
}

QList<int> JsonSyntaxHighlighter::errorLines() const
{
    return m_errorLines;
}

void JsonSyntaxHighlighter::setErrorLines(const QList<int> &lines)
{
    if (m_errorLines == lines) {
        return;
    }
    logger.info() << "setErrorLines:" << QString::number(m_errorLines.size()) << "->" << QString::number(lines.size());
    const QList<int> previous = std::exchange(m_errorLines, lines);
    emit styleChanged();
    if (!document()) {
        return;
    }
    for (const int number : previous + lines) {
        const QTextBlock block = document()->findBlockByNumber(number - 1);
        if (block.isValid() && previous.contains(number) != lines.contains(number)) {
            rehighlightBlock(block);
        }
    }
}

void JsonSyntaxHighlighter::highlightBlock(const QString &text)
{
    if (m_errorLines.contains(currentBlock().blockNumber() + 1)) {
        QTextCharFormat error;
        error.setForeground(m_errorColor);
        setFormat(0, text.size(), error);
        return;
    }

    QTextCharFormat value;
    value.setForeground(m_valueColor);

    static const QRegularExpression token(QStringLiteral(
            R"(("(?:\\.|[^"\\])*")(\s*:)?|(-?\b\d+(?:\.\d+)?(?:[eE][+-]?\d+)?\b)|\b(true|false|null)\b)"));
    QRegularExpressionMatchIterator it = token.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        if (match.capturedLength(1) > 0 && match.capturedLength(2) > 0) {
            continue;
        }
        setFormat(match.capturedStart(), match.capturedLength(), value);
    }
}
