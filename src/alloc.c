/* spdxc allocator: heap default plus allocation helpers and ASCII string
 * helpers. The default allocator is the ONLY place in the library that
 * calls malloc/realloc/free directly. */
#include "internal.h"

#include <stdlib.h>
#include <string.h>

static void *spdxc_heap_alloc(size_t size, void *ctx) {
    (void)ctx;
    return malloc(size == 0 ? 1 : size);
}

static void *spdxc_heap_realloc(void *ptr, size_t size, void *ctx) {
    (void)ctx;
    return realloc(ptr, size == 0 ? 1 : size);
}

static void spdxc_heap_free(void *ptr, void *ctx) {
    (void)ctx;
    free(ptr);
}

static const spdxc_allocator spdxc_heap_allocator = {
    spdxc_heap_alloc, spdxc_heap_realloc, spdxc_heap_free, NULL
};

int spdxc_alloc_init(spdxc_allocator *out, const spdxc_allocator *in) {
    if (in == NULL) {
        *out = spdxc_heap_allocator;
        return 0;
    }
    if (in->alloc == NULL || in->realloc == NULL || in->free == NULL) {
        return -1;
    }
    *out = *in;
    return 0;
}

void *spdxc_alloc(const spdxc_allocator *a, size_t size) {
    if (a == NULL || a->alloc == NULL) {
        return NULL;
    }
    return a->alloc(size, a->ctx);
}

void *spdxc_realloc(const spdxc_allocator *a, void *ptr, size_t size) {
    if (a == NULL || a->realloc == NULL) {
        return NULL;
    }
    return a->realloc(ptr, size, a->ctx);
}

void spdxc_free(const spdxc_allocator *a, void *ptr) {
    if (a == NULL || a->free == NULL || ptr == NULL) {
        return;
    }
    a->free(ptr, a->ctx);
}

char *spdxc_alloc_copy(const spdxc_allocator *a, const char *s, size_t len) {
    char *out;
    if (s == NULL) {
        return NULL;
    }
    out = (char *)spdxc_alloc(a, len + 1);
    if (out == NULL) {
        return NULL;
    }
    if (len > 0) {
        memcpy(out, s, len);
    }
    out[len] = '\0';
    return out;
}

int spdxc_ascii_tolower(int c) {
    if (c >= 'A' && c <= 'Z') {
        return c + ('a' - 'A');
    }
    return c;
}

int spdxc_ascii_strcasecmp(const char *a, const char *b) {
    unsigned char ca;
    unsigned char cb;
    if (a == NULL || b == NULL) {
        return (a == NULL) ? (b == NULL ? 0 : -1) : 1;
    }
    for (;;) {
        ca = (unsigned char)*a++;
        cb = (unsigned char)*b++;
        ca = (unsigned char)spdxc_ascii_tolower(ca);
        cb = (unsigned char)spdxc_ascii_tolower(cb);
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        if (ca == '\0') {
            return 0;
        }
    }
}

int spdxc_ascii_strncasecmp(const char *a, const char *b, size_t n) {
    size_t i;
    unsigned char ca;
    unsigned char cb;
    if (n == 0) {
        return 0;
    }
    if (a == NULL || b == NULL) {
        return (a == NULL) ? (b == NULL ? 0 : -1) : 1;
    }
    for (i = 0; i < n; i++) {
        ca = (unsigned char)a[i];
        cb = (unsigned char)b[i];
        ca = (unsigned char)spdxc_ascii_tolower(ca);
        cb = (unsigned char)spdxc_ascii_tolower(cb);
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        if (ca == '\0') {
            return 0;
        }
    }
    return 0;
}

int spdxc_ascii_is_id_char(int c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '.';
}
