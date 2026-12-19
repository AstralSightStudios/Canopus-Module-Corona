#ifndef RH_N67_IMAGES_H
#define RH_N67_IMAGES_H
#include <stdint.h>

#define RH_N67_CALENDAR_PATH "/system/image/launcher/calendar_icon.bin"

/* Takes ownership of an already opened, read-only POSIX handle on failure. */
int rh_n67_check_image(int handle, const char *key, uint32_t *length);

/* LVGL consumes "S:" before dispatch. Store the same absolute key for
 * declarations with and without the drive prefix. */
static inline int rh_n67_drive(const char *s, uint32_t n) {
    static const char root[] = "S:/system/image/";
    if (n < sizeof(root)-1u) return 0;
    for (unsigned i = 0; i < sizeof(root)-1u; ++i)
        if (root[i] != s[i]) return 0;
    return 1;
}

/* Only image keys belong to this profile. Directory declarations are
 * allowed, but each expansion is checked again at lookup time. */
static inline int rh_n67_image_key(const char *s, uint32_t n) {
    if (!n || s[0] != '/') return 0;
    if (s[n-1u] == '/') return 1;
    if (n < 5u || s[n-4u] != '.') return 0;
    return (s[n-3u]=='b' && s[n-2u]=='i' && s[n-1u]=='n') ||
           (s[n-3u]=='r' && s[n-2u]=='l' && s[n-1u]=='e');
}
#endif
