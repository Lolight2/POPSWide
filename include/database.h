#ifndef POPSWIDE_DATABASE_H
#define POPSWIDE_DATABASE_H
#include "patch_engine.h"
#define PW_MAX_DB 16384
#define PW_MAX_WRITES 32
#define PW_MAX_SIGNATURES 8
typedef struct { uint32_t address, length, crc32; } PwSignature;
typedef struct {
    char serial[11], name[64];
    unsigned char executable_sha256[32];
    unsigned int flags, count, signature_count;
    PwWrite writes[PW_MAX_WRITES];
    PwSignature signatures[PW_MAX_SIGNATURES];
} PwPatch;
uint32_t pw_crc32(const void *data, size_t size);
/* 1 = unique match, 0 = no match, -1 = corrupt/unsupported/ambiguous database. */
int pw_db_find(const unsigned char *data, size_t size, const char *serial, PwPatch *patch);
#endif
