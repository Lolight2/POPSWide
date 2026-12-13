#include "database.h"
#include <string.h>

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned int le16(const unsigned char *p) { return p[0] | (unsigned int)p[1] << 8; }

uint32_t pw_crc32(const void *data, size_t size) {
    const unsigned char *p = data;
    uint32_t crc = UINT32_MAX;
    size_t i;
    for (i = 0; i < size; ++i) {
        unsigned int bit;
        crc ^= p[i];
        for (bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1)));
    }
    return ~crc;
}

int pw_db_find(const unsigned char *data, size_t size, const char *serial, PwPatch *patch) {
    size_t at = 16, match = 0;
    unsigned int n, records;
    if (!data || !serial || !patch || size < 16 || size > PW_MAX_DB ||
        memcmp(data, "PWDB", 4) || le16(data + 4) != 2 ||
        le32(data + 8) != size - 16 || pw_crc32(data + 16, size - 16) != le32(data + 12)) return -1;
    records = le16(data + 6);
    if (!records || records > 64) return -1;
    memset(patch, 0, sizeof(*patch));
    for (n = 0; n < records; ++n) {
        unsigned int count, sigs, flags, i;
        size_t length, cursor;
        if (size - at < 116) return -1;
        length = le32(data + at);
        flags = data[at + 15];
        count = le16(data + at + 16); sigs = le16(data + at + 18);
        if (length > size - at || length != 116 + count * 16U + sigs * 12U ||
            count == 0 || count > PW_MAX_WRITES || sigs < 2 || sigs > PW_MAX_SIGNATURES ||
            flags != 3 || data[at + 14] || data[at + 83]) return -1;
        /* Validate every record, including titles that are not selected. */
        cursor = at + 116;
        for (i = 0; i < count; ++i, cursor += 16) {
            uint32_t address = le32(data + cursor), expected = le32(data + cursor + 8);
            uint32_t replacement = le32(data + cursor + 12);
            unsigned int width = data[cursor + 4];
            if ((width != 1 && width != 2 && width != 4) || address % width ||
                address >= 0x200000 || width > 0x200000 - address ||
                data[cursor + 5] || le16(data + cursor + 6) ||
                (width < 4 && ((expected | replacement) >> (width * 8)))) return -1;
            {
                unsigned int j;
                for (j = 0; j < i; ++j) {
                    size_t previous = at + 116 + j * 16U;
                    uint32_t address2 = le32(data + previous);
                    unsigned int width2 = data[previous + 4];
                    if (address < address2 + width2 && address2 < address + width) return -1;
                }
            }
        }
        for (i = 0; i < sigs; ++i, cursor += 12) {
            uint32_t address = le32(data + cursor), length2 = le16(data + cursor + 4);
            if (!length2 || length2 > 256 || address >= 0x200000 || length2 > 0x200000 - address ||
                le16(data + cursor + 6)) return -1;
            {
                unsigned int j;
                for (j = 0; j < count; ++j) {
                    size_t operation = at + 116 + j * 16U;
                    uint32_t destination = le32(data + operation);
                    if (address < destination + data[operation + 4] && destination < address + length2) return -1;
                }
            }
        }
        if (strncmp((const char *)data + at + 4, serial, 11) == 0) {
            if (match++) return -1;
            memcpy(patch->serial, data + at + 4, 11);
            memcpy(patch->name, data + at + 20, 64);
            memcpy(patch->executable_sha256, data + at + 84, 32);
            patch->flags = flags; patch->count = count; patch->signature_count = sigs;
            cursor = at + 116;
            for (i = 0; i < count; ++i, cursor += 16) {
                PwWrite *w = patch->writes + i;
                w->address = le32(data + cursor); w->width = data[cursor + 4];
                w->expected = le32(data + cursor + 8); w->replacement = le32(data + cursor + 12);
            }
            for (i = 0; i < sigs; ++i, cursor += 12) {
                patch->signatures[i].address = le32(data + cursor);
                patch->signatures[i].length = le16(data + cursor + 4);
                patch->signatures[i].crc32 = le32(data + cursor + 8);
            }
        }
        at += length;
    }
    return at == size ? (int)match : -1;
}
