#ifndef JSONSYNTAXHIGHLIGHTER_H
#define JSONSYNTAXHIGHLIGHTER_H

#include <QColor>
#include <QList>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>

class JsonSyntaxHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(QColor valueColor READ valueColor WRITE setValueColor NOTIFY styleChanged)
    Q_PROPERTY(QColor errorColor READ errorColor WRITE setErrorColor NOTIFY styleChanged)
    Q_PROPERTY(QList<int> errorLines READ errorLines WRITE setErrorLines NOTIFY styleChanged)

public:
    explicit JsonSyntaxHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *textDocument() const;
    void setTextDocument(QQuickTextDocument *document);

    QColor valueColor() const;
    void setValueColor(const QColor &color);

    QColor errorColor() const;
    void setErrorColor(const QColor &color);

    QList<int> errorLines() const;
    void setErrorLines(const QList<int> &lines);

signals:
    void textDocumentChanged();
    void styleChanged();

protected:
    void highlightBlock(const QString &text) override;

private:
    QPointer<QQuickTextDocument> m_textDocument;
    QColor m_valueColor;
    QColor m_errorColor;
    QList<int> m_errorLines;
};

#endif // JSONSYNTAXHIGHLIGHTER_H
