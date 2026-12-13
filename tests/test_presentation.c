#include "presentation.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static unsigned char frame[1024*272*4];
int main(void) {
    int f;PwPictureBounds b;unsigned int x,y;
    for(f=0;f<4;++f) {
        memset(frame,0,sizeof(frame));
        assert(pw_picture_bounds(frame,512,f,&b) && b.lit==0 && b.samples==8160);
        for(y=48;y<256;++y)for(x=16;x<464;++x) {
            if(f==3)((uint32_t *)frame)[y*512+x]=0x112233;
            else ((uint16_t *)frame)[y*512+x]=0x123;
        }
        assert(pw_picture_bounds(frame,512,f,&b) && b.left==16 && b.top==48 && b.right==464 && b.bottom==256);
        if(f==1 || f==2 || f==3) {
            memset(frame,0,sizeof(frame));
            if(f==3)((uint32_t *)frame)[0]=0xFF000000;
            else ((uint16_t *)frame)[0]=f==1?0x8000:0xF000;
            assert(pw_picture_bounds(frame,512,f,&b) && !b.lit);
        }
    }
    assert(!pw_picture_bounds(frame,479,3,&b));assert(!pw_picture_bounds(frame,512,4,&b));
    assert(!pw_picture_bounds(frame+1,512,3,&b));
    puts("Sparse display evidence: four formats, alpha masking, stride, bounds and black content passed");return 0;
}
