#ifndef POPSWIDE_PATCH_ENGINE_H
#define POPSWIDE_PATCH_ENGINE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t address;  /* PS1 RAM offset, not a PSP pointer */
    uint16_t expected;
    uint16_t replacement;
    unsigned char owned;
} PwA7;

/* All entries are checked before a single write. This models DuckStation's
 * A7 compare/write/restore behavior for one frame, not an end-frame hook. */
int pw_a7_apply(unsigned char *ram, size_t ram_size, PwA7 *codes, size_t count);
void pw_a7_restore(unsigned char *ram, size_t ram_size, PwA7 *codes, size_t count);

#define PW_OK 0
#define PW_MISMATCH (-1)
#define PW_INVALID (-2)

/* Portable guarded operations. Platform callbacks provide aligned, atomic
 * stores and cache maintenance; the engine never treats a PS1 offset as a PSP
 * pointer. Every enabled operation is checked before any write. */
typedef struct {
    uint32_t address, expected, replacement;
    uint8_t width, owned;
} PwWrite;

typedef struct {
    void *context;
    size_t size;
    uint32_t (*read)(void *context, uint32_t address, unsigned int width);
    void (*write)(void *context, uint32_t address, unsigned int width, uint32_t value);
} PwBus;

int pw_apply(const PwBus *bus, PwWrite *codes, size_t count, unsigned int *changed);
int pw_restore(const PwBus *bus, PwWrite *codes, size_t count, unsigned int *changed);

#endif
