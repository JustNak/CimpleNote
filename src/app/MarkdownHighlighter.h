#ifndef CIMPLENOTE_MARKDOWNHIGHLIGHTER_H
#define CIMPLENOTE_MARKDOWNHIGHLIGHTER_H

#include <QPalette>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class MarkdownHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit MarkdownHighlighter(QTextDocument *parent = nullptr);

    void setEnabled(bool enabled);
    bool isEnabled() const;
    void applyPalette(const QPalette &palette);

protected:
    void highlightBlock(const QString &text) override;

private:
    void rebuildFormats(const QPalette &palette);

    bool m_enabled = true;
    QTextCharFormat m_heading;
    QTextCharFormat m_emphasis;
    QTextCharFormat m_strong;
    QTextCharFormat m_strike;
    QTextCharFormat m_inlineCode;
    QTextCharFormat m_codeBlock;
    QTextCharFormat m_infoString;
    QTextCharFormat m_link;
    QTextCharFormat m_image;
    QTextCharFormat m_quote;
    QTextCharFormat m_listMarker;
    QTextCharFormat m_taskMarker;
    QTextCharFormat m_thematic;
    QTextCharFormat m_escape;
    QTextCharFormat m_table;
    QTextCharFormat m_hardBreak;
};

#endif
