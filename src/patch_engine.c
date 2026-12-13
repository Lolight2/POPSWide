#include "patch_engine.h"

static int valid_write(const PwBus *bus, const PwWrite *code) {
    unsigned int w = code->width;
    uint32_t mask;
    if ((w != 1 && w != 2 && w != 4) || code->address % w ||
        code->address >= bus->size || bus->size - code->address < w) return 0;
    mask = w == 4 ? UINT32_MAX : (1U << (w * 8)) - 1;
    return !(code->expected & ~mask) && !(code->replacement & ~mask);
}

int pw_apply(const PwBus *bus, PwWrite *codes, size_t count, unsigned int *changed) {
    size_t i, j;
    if (changed) *changed = 0;
    if (!bus || !bus->read || !bus->write || (count && !codes)) return PW_INVALID;
    for (i = 0; i < count; ++i) {
        if (!valid_write(bus, codes + i)) return PW_INVALID;
        for (j = 0; j < i; ++j)
            if (codes[i].address < codes[j].address + codes[j].width &&
                codes[j].address < codes[i].address + codes[i].width) return PW_INVALID;
    }
    for (i = 0; i < count; ++i) {
        uint32_t current = bus->read(bus->context, codes[i].address, codes[i].width);
        if (current != codes[i].expected && current != codes[i].replacement) {
            codes[i].owned = 0;
            return PW_MISMATCH;
        }
        /* Do not adopt another plugin's already-patched value. */
        if (current == codes[i].replacement && !codes[i].owned &&
            codes[i].expected != codes[i].replacement) return PW_MISMATCH;
    }
    for (i = 0; i < count; ++i) {
        if (codes[i].expected != codes[i].replacement &&
            bus->read(bus->context, codes[i].address, codes[i].width) == codes[i].expected) {
            bus->write(bus->context, codes[i].address, codes[i].width, codes[i].replacement);
            if (changed) ++*changed;
            codes[i].owned = bus->read(bus->context, codes[i].address, codes[i].width) == codes[i].replacement;
            if (!codes[i].owned) return PW_MISMATCH;
        }
    }
    return PW_OK;
}

int pw_restore(const PwBus *bus, PwWrite *codes, size_t count, unsigned int *changed) {
    size_t i;
    if (changed) *changed = 0;
    if (!bus || !bus->read || !bus->write || (count && !codes)) return PW_INVALID;
    for (i = 0; i < count; ++i)
        if (!valid_write(bus, codes + i)) return PW_INVALID;
    for (i = 0; i < count; ++i) {
        if (codes[i].owned && bus->read(bus->context, codes[i].address, codes[i].width) == codes[i].replacement) {
            bus->write(bus->context, codes[i].address, codes[i].width, codes[i].expected);
            if (changed) ++*changed;
        }
        codes[i].owned = 0;
    }
    return PW_OK;
}

static unsigned short read16(const unsigned char *ram, unsigned int at) {
    return (unsigned short)(ram[at] | ((unsigned short)ram[at + 1] << 8));
}

static void write16(unsigned char *ram, unsigned int at, unsigned short value) {
    ram[at] = (unsigned char)value;
    ram[at + 1] = (unsigned char)(value >> 8);
}

int pw_a7_apply(unsigned char *ram, size_t ram_size, PwA7 *codes, size_t count) {
    size_t i, j;
    if (ram == NULL || (count && codes == NULL)) return PW_INVALID;
    for (i = 0; i < count; ++i) {
        unsigned short current;
        if ((codes[i].address & 1U) || codes[i].address >= ram_size ||
            ram_size - codes[i].address < 2U) return PW_INVALID;
        for (j = 0; j < i; ++j) {
            if (codes[i].address == codes[j].address &&
                (codes[i].expected != codes[j].expected ||
                 codes[i].replacement != codes[j].replacement)) return PW_INVALID;
        }
        current = read16(ram, codes[i].address);
        if (current != codes[i].expected && current != codes[i].replacement)
            return PW_MISMATCH;
    }
    for (i = 0; i < count; ++i) {
        if (read16(ram, codes[i].address) == codes[i].expected &&
            codes[i].expected != codes[i].replacement) {
            write16(ram, codes[i].address, codes[i].replacement);
            codes[i].owned = 1;
        }
    }
    return PW_OK;
}

void pw_a7_restore(unsigned char *ram, size_t ram_size, PwA7 *codes, size_t count) {
    size_t i;
    if (ram == NULL || (count && codes == NULL)) return;
    for (i = 0; i < count; ++i) {
        if (!codes[i].owned) continue;
        if (!(codes[i].address & 1U) && codes[i].address < ram_size &&
            ram_size - codes[i].address >= 2U &&
            read16(ram, codes[i].address) == codes[i].replacement) {
            write16(ram, codes[i].address, codes[i].expected);
        }
        codes[i].owned = 0;
    }
}
