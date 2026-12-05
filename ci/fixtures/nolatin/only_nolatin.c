/* Throwaway interposer. Core Text does not read QT_QPA_FONTDIR, and the
 * macOS font server still serves system faces when those files are unreadable.
 * This library makes every CTFont the face in CIMPLENOTE_ONLY_FONT.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>
#include <dlfcn.h>
#include <stdlib.h>

#define DYLD_INTERPOSE(replacement, replacee)                                 \
    __attribute__((used)) static struct {                                     \
        const void *replacement;                                              \
        const void *replacee;                                                 \
    } _interpose_##replacee __attribute__((section("__DATA,__interpose"))) = { \
        (const void *)(unsigned long)&(replacement),                          \
        (const void *)(unsigned long)&(replacee),                             \
    }

typedef CTFontRef (*CreateDescFn)(CTFontDescriptorRef, CGFloat, const CGAffineTransform *);

static CTFontDescriptorRef descriptor = NULL;
static int ready = 0;
static int depth = 0;

static CreateDescFn real_create(void)
{
    return (CreateDescFn)dlsym(RTLD_NEXT, "CTFontCreateWithFontDescriptor");
}

static CTFontRef only_font(CGFloat size)
{
    CreateDescFn real = real_create();
    if (descriptor == NULL || real == NULL) {
        return NULL;
    }
    if (size <= 0.0) {
        size = 12.0;
    }
    depth += 1;
    CTFontRef font = real(descriptor, size, NULL);
    depth -= 1;
    return font;
}

__attribute__((constructor)) static void load_only_font(void)
{
    const char *path = getenv("CIMPLENOTE_ONLY_FONT");
    CFStringRef string;
    CFURLRef url;
    CFArrayRef list;
    if (path == NULL) {
        return;
    }
    string = CFStringCreateWithFileSystemRepresentation(NULL, path);
    url = CFURLCreateWithFileSystemPath(NULL, string, kCFURLPOSIXPathStyle, false);
    list = CTFontManagerCreateFontDescriptorsFromURL(url);
    if (list != NULL && CFArrayGetCount(list) > 0) {
        descriptor = (CTFontDescriptorRef)CFRetain(CFArrayGetValueAtIndex(list, 0));
    }
    if (list != NULL) {
        CFRelease(list);
    }
    CFRelease(url);
    CFRelease(string);
    ready = 1;
}

typedef CTFontRef (*CreateNameFn)(CFStringRef, CGFloat, const CGAffineTransform *);
typedef CTFontRef (*CreateUiFn)(CTFontUIFontType, CGFloat, CFStringRef);

static CTFontRef real_name(CFStringRef name, CGFloat size, const CGAffineTransform *matrix)
{
    CreateNameFn real = (CreateNameFn)dlsym(RTLD_NEXT, "CTFontCreateWithName");
    return real == NULL ? NULL : real(name, size, matrix);
}

static CTFontRef real_ui(CTFontUIFontType type, CGFloat size, CFStringRef language)
{
    CreateUiFn real = (CreateUiFn)dlsym(RTLD_NEXT, "CTFontCreateUIFontForLanguage");
    return real == NULL ? NULL : real(type, size, language);
}

static CTFontRef fake_name(CFStringRef name, CGFloat size, const CGAffineTransform *matrix)
{
    if (!ready || depth > 0) {
        return real_name(name, size, matrix);
    }
    (void)name;
    (void)matrix;
    return only_font(size);
}

static CTFontRef fake_desc(CTFontDescriptorRef requested, CGFloat size, const CGAffineTransform *matrix)
{
    CreateDescFn real;
    if (!ready || depth > 0) {
        real = real_create();
        return real == NULL ? NULL : real(requested, size, matrix);
    }
    (void)requested;
    (void)matrix;
    return only_font(size);
}

static CTFontRef fake_ui(CTFontUIFontType type, CGFloat size, CFStringRef language)
{
    if (!ready || depth > 0) {
        return real_ui(type, size, language);
    }
    (void)type;
    (void)language;
    return only_font(size);
}

DYLD_INTERPOSE(fake_name, CTFontCreateWithName);
DYLD_INTERPOSE(fake_desc, CTFontCreateWithFontDescriptor);
DYLD_INTERPOSE(fake_ui, CTFontCreateUIFontForLanguage);
