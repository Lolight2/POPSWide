#include "presentation.h"
#include <stdint.h>
int pw_picture_bounds(const void *frame,int stride,int format,PwPictureBounds *out) {
    unsigned int x,y,mask;
    if(!frame || !out || stride<480 || stride>1024 || format<0 || format>3) return 0;
    if((uintptr_t)frame&(format==3?3U:1U)) return 0;
    *out=(PwPictureBounds){480,272,0,0,0,0};
    mask=format==3?0xFFFFFFU:(format==1?0x7FFFU:(format==2?0xFFFU:0xFFFFU));
    for(y=0;y<272;y+=4) for(x=0;x<480;x+=4) {
        unsigned int at=y*(unsigned int)stride+x;
        uint32_t value=format==3?((const volatile uint32_t *)frame)[at]:((const volatile uint16_t *)frame)[at];
        ++out->samples;if(!(value&mask))continue;++out->lit;
        if(x<out->left)out->left=x;
        if(y<out->top)out->top=y;
        if(x+4>out->right)out->right=x+4;
        if(y+4>out->bottom)out->bottom=y+4;
    }
    return 1;
}
