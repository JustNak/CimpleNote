/* Throwaway interposer. Core Text does not read QT_QPA_FONTDIR.
 * Replacing CTFont objects, and calling back into CTFontGetGlyphsForCharacters,
 * both crashed the process. This library does not call Core Text. It reports
 * that Latin letters have no glyph, which is what a face with no Latin cmap
 * does to QFontMetrics::inFontUcs4. Other characters get a non-zero glyph id
 * so callers that only measure punctuation still see a face.
 */
#include <CoreText/CoreText.h>

#define DYLD_INTERPOSE(replacement, replacee)                                 \
    __attribute__((used)) static struct {                                     \
        const void *replacement;                                              \
        const void *replacee;                                                 \
    } _interpose_##replacee __attribute__((section("__DATA,__interpose"))) = { \
        (const void *)(unsigned long)&(replacement),                          \
        (const void *)(unsigned long)&(replacee),                             \
    }

static Boolean hide_latin(CTFontRef font, const UniChar characters[], CGGlyph glyphs[], CFIndex count)
{
    Boolean ok = true;
    CFIndex index;
    (void)font;
    if (characters == NULL || glyphs == NULL || count < 0) {
        return false;
    }
    for (index = 0; index < count; ++index) {
        UniChar code = characters[index];
        if ((code >= 0x41 && code <= 0x5A) || (code >= 0x61 && code <= 0x7A)) {
            glyphs[index] = 0;
            ok = false;
        } else {
            glyphs[index] = 3;
        }
    }
    return ok;
}

DYLD_INTERPOSE(hide_latin, CTFontGetGlyphsForCharacters);
