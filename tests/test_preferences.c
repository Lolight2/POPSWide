#include "preferences.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char bytes[PW_PREF_LIMIT+24];
static unsigned int length,writes,partial;
static int read_at(void *c,uint32_t at,void *out,unsigned int n) {
    (void)c;if(at>length || n>length-at) return -1;memcpy(out,bytes+at,n);return (int)n;
}
static int write_at(void *c,uint32_t at,const void *in,unsigned int n) {
    (void)c;assert(at+n<=sizeof(bytes));++writes;
    if(partial && n>partial) n=partial;
    memcpy(bytes+at,in,n);if(at+n>length) length=at+n;return (int)n;
}
int main(void) {
    PwPreferences p={0,0,read_at,write_at},restart;unsigned int before;
    assert(pw_preferences_load(&p,"SLPS-01556")==PW_PREF_UNSET && !writes);
    assert(pw_preferences_save(&p,"SLPS-01556",0)==1 && writes==1);
    restart=(PwPreferences){0,length,read_at,write_at};
    assert(pw_preferences_load(&restart,"SLPS-01556")==0);
    assert(pw_preferences_load(&restart,"SLUS-00797")==PW_PREF_UNSET);
    before=writes;assert(pw_preferences_save(&restart,"SLPS-01556",0)==0 && before==writes);
    assert(pw_preferences_save(&restart,"SLUS-00797",1)==1);
    assert(pw_preferences_save(&restart,"SLPS-01556",1)==1);
    p.size=length;assert(pw_preferences_load(&p,"SLPS-01556")==1 && pw_preferences_load(&p,"SLUS-00797")==1);
    partial=9;assert(pw_preferences_save(&p,"SLPS-01556",0)==-1);partial=0;
    p.size=length;assert(pw_preferences_load(&p,"SLPS-01556")==PW_PREF_DAMAGED);
    assert(pw_preferences_save(&p,"SLPS-01556",1)==1);
    assert(pw_preferences_load(&p,"SLPS-01556")==1); /* explicit recovery */
    assert(pw_preferences_load(&p,"SLUS-00797")==PW_PREF_DAMAGED); /* conservative unrelated tail */
    bytes[length-1]^=1;assert(pw_preferences_load(&p,"SLPS-01556")==PW_PREF_DAMAGED);
    assert(pw_preferences_save(&p,"SLPS-01556",0)==1 && pw_preferences_load(&p,"SLPS-01556")==0);
    /* Malformed rows lacking a terminator must never read beyond the row. */
    memset(bytes,0x50,length);p.size=length;
    assert(pw_preferences_load(&p,"SLPS-01556")==PW_PREF_DAMAGED);
    assert(pw_preferences_save(&p,"SLPS-01556",0)==1 && pw_preferences_load(&p,"SLPS-01556")==0);
    p.size=PW_PREF_LIMIT;length=PW_PREF_LIMIT;before=writes;
    assert(pw_preferences_save(&p,"SLUS-00797",1)==-1 && writes==before);
    p.size=PW_PREF_LIMIT+1;assert(pw_preferences_load(&p,"SLPS-01556")==PW_PREF_DAMAGED);
    memset(bytes,0,sizeof(bytes));p.size=length=0;writes=0;
    assert(pw_preferences_save(&p,"SLPS-01556",PW_PREF_OFF)==1);
    assert(!memcmp(bytes,"PWP1",4)); /* old OFF stays readable by rollback */
    assert(pw_preferences_save(&p,"SLUS-00797",PW_PREF_LEGACY_ON)==1);
    assert(pw_preferences_save(&p,"SLUS-00717",PW_PREF_GENERIC)==1);
    assert(!memcmp(bytes+48,"PWP2",4));
    restart=(PwPreferences){0,length,read_at,write_at};before=writes;
    assert(pw_preferences_load(&restart,"SLPS-01556")==PW_PREF_OFF);
    assert(pw_preferences_load(&restart,"SLUS-00797")==PW_PREF_LEGACY_ON);
    assert(pw_preferences_load(&restart,"SLUS-00717")==PW_PREF_GENERIC);
    assert(pw_preferences_save(&restart,"SLUS-00717",PW_PREF_GENERIC)==0 && writes==before);
    assert(pw_preferences_save(&restart,"SLUS-00717",PW_PREF_COMMUNITY)==1);
    assert(pw_preferences_load(&restart,"SLUS-00717")==PW_PREF_COMMUNITY);
    assert(pw_preferences_save(&restart,"SLUS-00717",PW_PREF_OFF)==1);
    assert(pw_preferences_load(&restart,"SLUS-00717")==PW_PREF_OFF);
    puts("Preference restart, isolation, no-op, torn-write, corruption, recovery and bounds tests passed");
    return 0;
}
