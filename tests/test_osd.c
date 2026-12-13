#include "osd.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char frame[1024*272*4];
static PwOsdLayer layer;
int main(void) {
    unsigned int i;int format;
    for(format=0;format<4;++format) {
        unsigned int count=0;
        memset(frame,0x5a,sizeof(frame));
        assert(pw_osd_draw(frame,512,format,"POPSWIDE: PATCH APPLIED"));
        for(i=0;i<sizeof(frame);++i)
            if(frame[i]!=0x5a) {
                unsigned int pixel=i/(unsigned int)(format==3?4:2);
                assert(pixel/512U>=5 && pixel/512U<19);
                ++count;
            }
        assert(count>100);
        memset(frame,0,sizeof(frame));memset(&layer,0,sizeof(layer));
        assert(pw_osd_present(&layer,frame,512,format,"STATIC BORDER"));
        assert(pw_osd_clear(&layer)>0);
        for(i=0;i<sizeof(frame);++i) assert(frame[i]==0); /* Timed-out text is actually erased. */
        assert(pw_osd_present(&layer,frame,512,format,"CHANGING FRAME"));
        /* A later game's cell is disowned and never restored from an old image. */
        if(format==3) ((uint32_t *)frame)[5*512+5]=0x123456;
        else ((uint16_t *)frame)[5*512+5]=0x1234;
        pw_osd_clear(&layer);
        assert(format==3?((uint32_t *)frame)[5*512+5]==0x123456:((uint16_t *)frame)[5*512+5]==0x1234);
        memset(&layer,0,sizeof(layer));memset(frame,0x5a,sizeof(frame));
        pw_osd_present(&layer,frame,512,format,"FIRST");
        pw_osd_present(&layer,frame,512,format,"SECOND");
        pw_osd_clear(&layer);
        for(i=0;i<sizeof(frame);++i) assert(frame[i]==0x5a);
        /* Changed PSP framebuffer origin and stride; no guest picture-area assumptions. */
        memset(&layer,0,sizeof(layer));memset(frame,0,sizeof(frame));
        assert(pw_osd_present(&layer,frame+1024*40*4,480,format,"OFFSET"));
        assert(pw_osd_clear(&layer)>0);
        for(i=0;i<sizeof(frame);++i) assert(frame[i]==0);
        pw_osd_present(&layer,frame,512,format,"OLD LAYOUT");
        memset(frame,0x5a,sizeof(frame));
        pw_osd_present(&layer,frame,1024,(format+1)%4,"NEW LAYOUT");
        pw_osd_clear(&layer);
        for(i=0;i<sizeof(frame);++i) assert(frame[i]==0x5a);
    }
    memset(frame,0x5a,sizeof(frame));
    assert(!pw_osd_draw(frame,479,3,"INVALID"));
    assert(!pw_osd_draw(frame,512,4,"INVALID"));
    assert(!pw_osd_draw(0,512,3,"INVALID"));
    for(i=0;i<sizeof(frame);++i) assert(frame[i]==0x5a);
    puts("OSD framebuffer bounds and four pixel formats passed");
    return 0;
}
