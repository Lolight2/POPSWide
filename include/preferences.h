#ifndef POPSWIDE_PREFERENCES_H
#define POPSWIDE_PREFERENCES_H
#include <stdint.h>
#define PW_PREF_RECORD 24U
#define PW_PREF_LIMIT (4096U * PW_PREF_RECORD)
#define PW_PREF_UNSET (-1)
#define PW_PREF_DAMAGED (-2)
#define PW_PREF_OFF 0
#define PW_PREF_LEGACY_ON 1
#define PW_PREF_COMMUNITY 2
#define PW_PREF_GENERIC 3
typedef struct {
    void *context;
    uint32_t size;
    int (*read)(void *,uint32_t,void *,unsigned int);
    int (*write)(void *,uint32_t,const void *,unsigned int);
} PwPreferences;
/* Immutable CRC records. A torn/invalid tail after the last matching record
 * means OFF until an explicit new choice is successfully appended. */
int pw_preferences_load(const PwPreferences *,const char *serial);
/* 1 = saved, 0 = unchanged, -1 = I/O/full/invalid. No launch-time writes. */
int pw_preferences_save(PwPreferences *,const char *serial,int enabled);
#endif
