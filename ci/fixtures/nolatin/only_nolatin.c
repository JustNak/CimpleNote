/* Throwaway interposer. Core Text does not read QT_QPA_FONTDIR, and
 * replacing CTFont objects crashed the process. This library leaves the
 * app's font in place and reports that Latin letters have no glyph, which
 * is what a face with no Latin cmap does to QFontMetrics::inFontUcs4.
 * The real function is taken from the CoreText image so this file does
 * not call itself.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>
#include <dlfcn.h>

#define DYLD_INTERPOSE(replacement, replacee)                                 \
    __attribute__((used)) static struct {                                     \
        const void *replacement;                                              \
        const void *replacee;                                                 \
    } _interpose_##replacee __attribute__((section("__DATA,__interpose"))) = { \
        (const void *)(unsigned long)&(replacement),                          \
        (const void *)(unsigned long)&(replacee),                             \
    }

typedef Boolean (*GlyphsFn)(CTFontRef, const UniChar[], CGGlyph[], CFIndex);

static GlyphsFn real_glyphs(void)
{
    static GlyphsFn function = NULL;
    if (function == NULL) {
        void *image = dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_LAZY | RTLD_LOCAL);
        if (image != NULL) {
            function = (GlyphsFn)dlsym(image, "CTFontGetGlyphsForCharacters");
        }
    }
    return function;
}

static Boolean hide_latin(CTFontRef font, const UniChar characters[], CGGlyph glyphs[], CFIndex count)
{
    GlyphsFn real = real_glyphs();
    Boolean ok = real == NULL ? false : real(font, characters, glyphs, count);
    CFIndex index;
    for (index = 0; index < count; ++index) {
        UniChar code = characters[index];
        if ((code >= 0x41 && code <= 0x5A) || (code >= 0x61 && code <= 0x7A)) {
            glyphs[index] = 0;
            ok = false;
        }
    }
    return ok;
}

DYLD_INTERPOSE(hide_latin, CTFontGetGlyphsForCharacters);
