#ifndef AF_DISPLAY_NAME_H
#define AF_DISPLAY_NAME_H
#include <stddef.h>
#include <string.h>

/* Display only: never replace the complete filename used by file operations. */
static inline void af_display_name(const char *name, int directory,
                                   char *out, size_t capacity, size_t width) {
    if (!capacity) return;
    if (width >= capacity) width = capacity - 1;
    const char *shown = name;
    const char *suffix = directory ? NULL : strrchr(name, '.');
    if (suffix == name || (suffix && !suffix[1])) suffix = NULL;
    if (suffix && suffix > name + 4 && !strncmp(suffix - 4, ".tar", 4)) suffix -= 4;
    int unicode = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
        if (*p < 32 || *p > 126) { unicode = 1; break; }
    if (unicode) {
        shown = "[Unicode]";
        if (suffix) {
            for (const unsigned char *p = (const unsigned char *)suffix; *p; p++)
                if (*p < 32 || *p > 126) { suffix = NULL; break; }
        }
        size_t prefix = strlen(shown), tail = suffix ? strlen(suffix) : 0;
        if (prefix + tail <= width) {
            memcpy(out, shown, prefix);
            if (tail) memcpy(out + prefix, suffix, tail);
            out[prefix + tail] = 0;
            return;
        }
    }
    size_t length = strlen(shown);
    if (!unicode && length <= width) {
        memcpy(out, shown, length + 1);
        return;
    }
    if (width <= 3) { memset(out, '.', width); out[width] = 0; return; }
    size_t tail = suffix ? strlen(suffix) : 0;
    if (tail > width - 3) { suffix += tail - (width - 3); tail = width - 3; }
    size_t prefix = width - 3 - tail;
    if (prefix > length) prefix = length;
    memcpy(out, shown, prefix);
    memcpy(out + prefix, "...", 3);
    if (tail) memcpy(out + prefix + 3, suffix, tail);
    out[prefix + 3 + tail] = 0;
}
#endif
