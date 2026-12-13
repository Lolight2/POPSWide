#include "preferences.h"
#include "database.h"
#include <string.h>
static uint32_t u32(const unsigned char *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void put32(unsigned char *p,uint32_t n) {
    p[0]=(unsigned char)n;p[1]=(unsigned char)(n>>8);p[2]=(unsigned char)(n>>16);p[3]=(unsigned char)(n>>24);
}
static int serial_valid(const char *s) {
    unsigned int i;
    if(!s || strlen(s)!=10 || s[4]!='-') return 0;
    for(i=0;i<4;++i) if(s[i]<'A'||s[i]>'Z') return 0;
    for(i=5;i<10;++i) if(s[i]<'0'||s[i]>'9') return 0;
    return 1;
}
int pw_preferences_load(const PwPreferences *p,const char *serial) {
    unsigned char row[PW_PREF_RECORD];uint32_t at;int value=PW_PREF_UNSET;
    if(!p || !p->read || !serial_valid(serial) || p->size>PW_PREF_LIMIT) return PW_PREF_DAMAGED;
    for(at=0;at+PW_PREF_RECORD<=p->size;at+=PW_PREF_RECORD) {
        if(p->read(p->context,at,row,sizeof(row))!=(int)sizeof(row)) return PW_PREF_DAMAGED;
        if((memcmp(row,"PWP1",4) && memcmp(row,"PWP2",4)) || !memchr(row+4,0,11) || !serial_valid((const char *)row+4) ||
           row[15]>(!memcmp(row,"PWP1",4)?1:3) ||
           u32(row+16)!=at/PW_PREF_RECORD+1 || pw_crc32(row,20)!=u32(row+20)) value=PW_PREF_DAMAGED;
        else if(!memcmp(row+4,serial,11)) value=row[15];
    }
    return at!=p->size?PW_PREF_DAMAGED:value;
}
int pw_preferences_save(PwPreferences *p,const char *serial,int enabled) {
    unsigned char row[PW_PREF_RECORD]={0},verify[PW_PREF_RECORD],padding[PW_PREF_RECORD]={0};
    uint32_t at;
    if(!p || !p->write || !serial_valid(serial) || enabled<0 || enabled>3 ||
       p->size>PW_PREF_LIMIT) return -1;
    if(pw_preferences_load(p,serial)==enabled) return 0;
    at=(p->size+PW_PREF_RECORD-1)/PW_PREF_RECORD*PW_PREF_RECORD;
    if(at>PW_PREF_LIMIT-PW_PREF_RECORD) return -1;
    /* Never truncate a valid previous preference, even after a torn record. */
    if(at>p->size && p->write(p->context,p->size,padding,at-p->size)!=(int)(at-p->size)) return -1;
    memcpy(row,enabled>1?"PWP2":"PWP1",4);memcpy(row+4,serial,11);row[15]=(unsigned char)enabled;
    put32(row+16,at/PW_PREF_RECORD+1);put32(row+20,pw_crc32(row,20));
    if(p->write(p->context,at,row,sizeof(row))!=(int)sizeof(row) ||
       p->read(p->context,at,verify,sizeof(verify))!=(int)sizeof(verify) || memcmp(row,verify,sizeof(row))) return -1;
    p->size=at+sizeof(row);return 1;
}
