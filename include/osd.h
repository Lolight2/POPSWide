#ifndef POPSWIDE_OSD_H
#define POPSWIDE_OSD_H
#include <stdint.h>
#define PW_OSD_CHARS 48
#define PW_OSD_WIDTH (6+PW_OSD_CHARS*6)
typedef struct {
    void *framebuffer;int stride,format,active,width;
    char message[PW_OSD_CHARS+1];
    uint32_t original[14][PW_OSD_WIDTH];
    unsigned char owned[(PW_OSD_WIDTH+5)/6];
} PwOsdSurface;
typedef struct {PwOsdSurface surfaces[2];unsigned int next;} PwOsdLayer;
/* Draws one short status line into a caller-validated 480x272 PSP framebuffer.
 * This never changes display mode or framebuffer selection. */
int pw_osd_draw(void *framebuffer, int stride, int format, const char *message);
/* Retains only small OSD cells that remain byte-for-byte our painted pattern.
 * Cells touched by the game are disowned, never bulk-restored from an old frame.
 * Caller keeps tracked VRAM mapped through clear; geometry changes disown it. */
int pw_osd_present(PwOsdLayer *,void *,int,int,const char *);
unsigned int pw_osd_clear(PwOsdLayer *);
#endif
