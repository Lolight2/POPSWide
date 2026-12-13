#include "indexed_db.h"
#include "database.h"
#include <string.h>
static uint32_t u32(const unsigned char *p) { return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
static unsigned int u16(const unsigned char *p) { return p[0] | (unsigned int)p[1]<<8; }
static uint32_t crc_step(uint32_t crc, const unsigned char *p, unsigned int n) {
    unsigned int i, bit;
    for (i=0; i<n; ++i) {
        crc ^= p[i];
        for (bit=0; bit<8; ++bit) crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0);
    }
    return crc;
}
static int get(const PwIndex *db, uint32_t at, void *p, unsigned int size) {
    return at <= db->size && size <= db->size-at && db->read(db->context, at, p, size) == (int)size;
}
static int serial_ok(const unsigned char *s) {
    unsigned int i;
    for (i=0;i<4;++i) if (s[i] < 'A' || s[i] > 'Z') return 0;
    if (s[4] != '-' || s[10]) return 0;
    for (i=5;i<10;++i) if (s[i] < '0' || s[i] > '9') return 0;
    return 1;
}
int pw_index_open(PwIndex *db) {
    unsigned char h[32], e[24], previous[11] = {0};
    uint32_t count, i, crc=0xFFFFFFFFU, minimum;
    if (!db || !db->read || db->size > 8*1024*1024 || !get(db,0,h,32)) return PW_INVALID;
    count = u32(h+8);
    if (memcmp(h,"PWIX",4) || u16(h+4)!=3 || u16(h+6)!=24 || !count || count>10000 ||
        u32(h+12)!=db->size || u32(h+20)!=32+count*24 || u32(h+24) ||
        pw_crc32(h,28)!=u32(h+28) || u32(h+20)>db->size) return PW_INVALID;
    minimum = 32+count*24;
    for (i=0;i<count;++i) {
        uint32_t at, size;
        if (!get(db,32+i*24,e,24)) return PW_INVALID;
        crc=crc_step(crc,e,24); at=u32(e+12); size=u32(e+16);
        if (!serial_ok(e) || e[11] || memcmp(previous,e,11)>0 || at!=minimum ||
            size<112 || size>PW_IX_MAX_RECORD || at>db->size || size>db->size-at) return PW_INVALID;
        minimum=at+size; memcpy(previous,e,11);
    }
    if ((crc ^ 0xFFFFFFFFU)!=u32(h+16) || minimum!=db->size) return PW_INVALID;
    db->count=count; return PW_OK;
}
int pw_index_range(const PwIndex *db, const char *serial, uint32_t *first, uint32_t *end) {
    uint32_t low=0, high=db->count, middle;
    unsigned char e[24];
    if (!serial || strlen(serial)!=10 || !serial_ok((const unsigned char *)serial)) return PW_INVALID;
    while (low<high) {
        middle=low+(high-low)/2;
        if (!get(db,32+middle*24,e,24)) return PW_INVALID;
        if (memcmp(e,serial,11)<0) low=middle+1; else high=middle;
    }
    *first=low;
    while (low<db->count) {
        if (!get(db,32+low*24,e,24)) return PW_INVALID;
        if (memcmp(e,serial,11)) break;
        ++low;
    }
    *end=low; return low>*first ? 1 : 0;
}
int pw_index_load(const PwIndex *db, uint32_t item, PwProgram *p) {
    unsigned char e[24], header[104], row[12];
    uint32_t at, size, cursor, crc=0xFFFFFFFFU; unsigned int i, n;
    if (!p || item>=db->count || !get(db,32+item*24,e,24)) return PW_INVALID;
    at=u32(e+12); size=u32(e+16);
    if (size<112 || size>PW_IX_MAX_RECORD || !get(db,at,header,104)) return PW_INVALID;
    memset(p,0,sizeof(*p)); p->flags=u32(header); p->count=u16(header+4); p->signature_count=u16(header+6);
    if (p->flags & ~15U || !p->count || p->count>PW_VM_MAX_CODES || p->signature_count>8 ||
        size!=104+p->count*8+p->signature_count*12 || !memchr(header+8,0,64)) return PW_INVALID;
    if ((p->flags&PW_IX_VALIDATED) && p->signature_count<2) return PW_INVALID;
    if ((p->flags&PW_IX_ALTERNATIVE) && (p->flags&7U)!=7U) return PW_INVALID;
    memcpy(p->name,header+8,64); memcpy(p->id,header+72,32); crc=crc_step(crc,header,104); cursor=at+104;
    for (i=0;i<p->count;++i,cursor+=8) {
        if (!get(db,cursor,row,8)) return PW_INVALID;
        crc=crc_step(crc,row,8); p->codes[i].word=u32(row); p->codes[i].value=u32(row+4);
    }
    for (i=0;i<p->signature_count;++i,cursor+=12) {
        PwIxSignature *s=p->signatures+i;
        if (!get(db,cursor,row,12)) return PW_INVALID;
        crc=crc_step(crc,row,12); s->address=u32(row); s->length=u32(row+4); s->crc32=u32(row+8);
        if (!s->length || s->length>512 || s->address>0x200000U-s->length) return PW_INVALID;
        /* Signatures must remain immutable under this program. */
        for (n=0;n<p->count;++n) {
            unsigned int op=p->codes[n].word>>24, a=p->codes[n].word&0xFFFFFFU;
            unsigned int w=op==0xA8 || (op>=0x30 && op<=0x32) ? 1 :
                           ((op>=0x90 && op<=0x92) ? 4 : 2);
            if ((op==0xA6 || op==0xA7 || op==0xA8 || (op>=0x30 && op<=0x32) ||
                 (op>=0x80 && op<=0x82) || (op>=0x90 && op<=0x92)) &&
                a<s->address+s->length && s->address<a+w) return PW_INVALID;
        }
    }
    if ((crc ^ 0xFFFFFFFFU)!=u32(e+20) || pw_vm_validate(p->codes,p->count)) return PW_INVALID;
    if ((p->flags&PW_IX_GUARDED) && !pw_vm_guarded_only(p->codes,p->count)) return PW_INVALID;
    return PW_OK;
}
int pw_program_signatures(const PwBus *bus, const PwProgram *p) {
    unsigned int i,j; unsigned char bytes[512];
    for (i=0;i<p->signature_count;++i) {
        const PwIxSignature *s=p->signatures+i;
        if (s->address>bus->size || s->length>bus->size-s->address) return 0;
        for (j=0;j<s->length;++j) bytes[j]=(unsigned char)bus->read(bus->context,s->address+j,1);
        if (pw_crc32(bytes,s->length)!=s->crc32) return 0;
    }
    return 1;
}
