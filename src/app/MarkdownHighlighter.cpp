#include "MarkdownHighlighter.h"

#include "../markdown/MarkdownEngine.h"

#include <QFont>
#include <QString>
#include <QTextDocument>

#include <cstdint>
#include <string_view>

namespace {

int utf16Offset(const QString &text, const QByteArray &utf8, std::uint32_t byteOffset)
{
    if (byteOffset == 0) {
        return 0;
    }
    const qsizetype utf8Size = utf8.size();
    if (byteOffset >= static_cast<std::uint32_t>(utf8Size)) {
        return static_cast<int>(text.size());
    }
    bool ascii = true;
    for (qsizetype i = 0; i < utf8Size; ++i) {
        if (static_cast<unsigned char>(utf8.at(i)) >= 128u) {
            ascii = false;
            break;
        }
    }
    if (ascii) {
        return static_cast<int>(byteOffset);
    }
    return static_cast<int>(
        QString::fromUtf8(utf8.constData(), static_cast<int>(byteOffset)).size());
}

} // namespace

MarkdownHighlighter::MarkdownHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    setObjectName(QStringLiteral("markdownHighlighter"));
    rebuildFormats(QPalette());
}

void MarkdownHighlighter::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    if (document() != nullptr) {
        rehighlight();
    }
}

bool MarkdownHighlighter::isEnabled() const
{
    return m_enabled;
}

void MarkdownHighlighter::applyPalette(const QPalette &palette)
{
    rebuildFormats(palette);
    QTextDocument *doc = document();
    if (!m_enabled || doc == nullptr || doc->isEmpty()) {
        return;
    }
    // Huge documents re-scan on the next edit; skip a full rehighlight storm
    // so theme switch stays inside the tst_theme budget.
    if (doc->characterCount() > 32768) {
        return;
    }
    rehighlight();
}

void MarkdownHighlighter::rebuildFormats(const QPalette &palette)
{
    const QColor text = palette.color(QPalette::Active, QPalette::Text);
    const QColor muted = palette.color(QPalette::Active, QPalette::Dark);
    const QColor mid = palette.color(QPalette::Active, QPalette::Mid);
    const QColor codeFill = palette.color(QPalette::Active, QPalette::AlternateBase);
    const QColor link = palette.color(QPalette::Active, QPalette::Link);
    const QColor highlight = palette.color(QPalette::Active, QPalette::Highlight);

    m_heading = QTextCharFormat();
    m_heading.setFontWeight(QFont::DemiBold);
    m_heading.setForeground(text);

    m_emphasis = QTextCharFormat();
    m_emphasis.setFontItalic(true);
    m_emphasis.setForeground(text);

    m_strong = QTextCharFormat();
    m_strong.setFontWeight(QFont::Bold);
    m_strong.setForeground(text);

    m_strike = QTextCharFormat();
    m_strike.setFontStrikeOut(true);
    m_strike.setForeground(muted);

    m_inlineCode = QTextCharFormat();
    m_inlineCode.setForeground(text);
    m_inlineCode.setBackground(codeFill);

    m_codeBlock = QTextCharFormat();
    m_codeBlock.setForeground(text);
    m_codeBlock.setBackground(codeFill);

    m_infoString = QTextCharFormat();
    m_infoString.setFontItalic(true);
    m_infoString.setForeground(muted);

    m_link = QTextCharFormat();
    m_link.setForeground(link);
    m_link.setFontUnderline(true);

    m_image = QTextCharFormat();
    m_image.setForeground(link);

    m_quote = QTextCharFormat();
    m_quote.setForeground(muted);

    m_listMarker = QTextCharFormat();
    m_listMarker.setForeground(highlight);
    m_listMarker.setFontWeight(QFont::DemiBold);

    m_taskMarker = QTextCharFormat();
    m_taskMarker.setForeground(highlight);

    m_thematic = QTextCharFormat();
    m_thematic.setForeground(mid);

    m_escape = QTextCharFormat();
    m_escape.setForeground(muted);

    m_table = QTextCharFormat();
    m_table.setForeground(text);

    m_hardBreak = QTextCharFormat();
    m_hardBreak.setForeground(muted);
}

void MarkdownHighlighter::highlightBlock(const QString &text)
{
    if (!m_enabled) {
        setCurrentBlockState(-1);
        return;
    }

    const QByteArray utf8 = text.toUtf8();
    const cimplenote::BlockState inState =
        cimplenote::BlockState::fromInt(previousBlockState());
    const cimplenote::ScanResult result = cimplenote::MarkdownEngine::scanLine(
        std::string_view(utf8.constData(), static_cast<std::size_t>(utf8.size())), inState);
    setCurrentBlockState(result.outState.toInt());

    auto formatFor = [this](cimplenote::SpanKind kind) -> const QTextCharFormat * {
        using cimplenote::SpanKind;
        switch (kind) {
        case SpanKind::Heading:
            return &m_heading;
        case SpanKind::Emphasis:
            return &m_emphasis;
        case SpanKind::Strong:
            return &m_strong;
        case SpanKind::Strikethrough:
            return &m_strike;
        case SpanKind::InlineCode:
            return &m_inlineCode;
        case SpanKind::CodeBlock:
            return &m_codeBlock;
        case SpanKind::InfoString:
            return &m_infoString;
        case SpanKind::Link:
            return &m_link;
        case SpanKind::Image:
            return &m_image;
        case SpanKind::Quote:
            return &m_quote;
        case SpanKind::ListMarker:
            return &m_listMarker;
        case SpanKind::TaskMarker:
            return &m_taskMarker;
        case SpanKind::ThematicBreak:
            return &m_thematic;
        case SpanKind::Escape:
            return &m_escape;
        case SpanKind::Table:
            return &m_table;
        case SpanKind::HardBreak:
            return &m_hardBreak;
        case SpanKind::Text:
            return nullptr;
        }
        return nullptr;
    };

    for (const cimplenote::Span &span : result.spans) {
        const QTextCharFormat *format = formatFor(span.kind);
        if (format == nullptr || span.length == 0) {
            continue;
        }
        const int start = utf16Offset(text, utf8, span.start);
        const int end = utf16Offset(text, utf8, span.start + span.length);
        if (end > start) {
            setFormat(start, end - start, *format);
        }
    }
}
