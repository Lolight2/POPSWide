#ifndef POPSWIDE_INDEXED_DB_H
#define POPSWIDE_INDEXED_DB_H
#include "code_vm.h"
#define PW_IX_MAX_SIGNATURES 8
#define PW_IX_MAX_RECORD (104 + PW_VM_MAX_CODES * 8 + PW_IX_MAX_SIGNATURES * 12)
#define PW_IX_GUARDED 1
#define PW_IX_VALIDATED 2
#define PW_IX_MANUAL 4
#define PW_IX_ALTERNATIVE 8
/* Normal source Manual records stay blocked. In the separate experimental tier,
 * guarded+validated+Manual (flags 7) requires explicit arming each session. */
typedef struct { uint32_t address, length, crc32; } PwIxSignature;
typedef struct {
    uint32_t flags; unsigned int count, signature_count;
    char name[64]; unsigned char id[32];
    PwCode codes[PW_VM_MAX_CODES]; PwIxSignature signatures[PW_IX_MAX_SIGNATURES];
} PwProgram;
typedef struct {
    void *context;
    uint32_t size, count;
    int (*read)(void *context, uint32_t offset, void *buffer, unsigned int size);
} PwIndex;
/* All reads bounded, sorted index CRC checked once, selected record CRC checked
 * before decoding. The complete database is never allocated. */
int pw_index_open(PwIndex *index);
int pw_index_range(const PwIndex *index, const char *serial, uint32_t *first, uint32_t *end);
int pw_index_load(const PwIndex *index, uint32_t item, PwProgram *program);
int pw_program_signatures(const PwBus *bus, const PwProgram *program);
#endif
