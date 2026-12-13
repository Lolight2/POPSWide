#include "osd.h"
#include <stdint.h>
#include <string.h>

/* Original compact 5x7 capitals, digits and status punctuation. */
static const unsigned char letters[26][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},
 {14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
 {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {14,17,16,23,17,17,14},{17,17,17,31,17,17,17},
 {31,4,4,4,4,4,31},{7,2,2,2,18,18,12},
 {17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},
 {14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},
 {17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
};
static const unsigned char digits[10][7]={
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},
 {14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
 {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},
 {6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
 {14,17,17,14,17,17,14},{14,17,17,15,1,2,12}
};
static const unsigned char colon[7]={0,4,4,0,4,4,0};
static const unsigned char dash[7]={0,0,0,31,0,0,0};
static const unsigned char slash[7]={1,2,2,4,8,8,16};
static const unsigned char *glyph(char c) {
    if(c>='a' && c<='z') c=(char)(c-'a'+'A');
    if(c>='A' && c<='Z') return letters[c-'A'];
    if(c>='0' && c<='9') return digits[c-'0'];
    if(c==':') return colon;
    if(c=='-') return dash;
    if(c=='/') return slash;
    return 0;
}
static void pixel(void *fb,int stride,int format,int x,int y,uint32_t colour) {
    unsigned int offset=(unsigned int)y*(unsigned int)stride+(unsigned int)x;
    if(format==3) ((volatile uint32_t *)fb)[offset]=colour;
    else ((volatile uint16_t *)fb)[offset]=(uint16_t)colour;
}
int pw_osd_draw(void *framebuffer,int stride,int format,const char *message) {
    int n=0,x,y,j,k;uint32_t white;
    if(!framebuffer || !message || stride<480 || stride>1024 || format<0 || format>3) return 0;
    while(message[n] && n<74) ++n;
    if(!n) return 0;
    white=format==3?0xFFFFFFFFU:0xFFFFU;
    for(y=5;y<19;++y) for(x=5;x<11+n*6 && x<480;++x) pixel(framebuffer,stride,format,x,y,0);
    for(j=0;j<n;++j) {
        const unsigned char *g=glyph(message[j]);
        if(!g) continue;
        for(y=0;y<7;++y) for(k=0;k<5;++k)
            if(g[y]&(1U<<(4-k))) pixel(framebuffer,stride,format,9+j*6+k,8+y,white);
    }
    return 1;
}
static uint32_t read_pixel(const PwOsdSurface *s,int x,int y) {
    unsigned int at=(unsigned int)y*(unsigned int)s->stride+(unsigned int)x;
    return s->format==3?((volatile uint32_t *)s->framebuffer)[at]:((volatile uint16_t *)s->framebuffer)[at];
}
static uint32_t painted(const PwOsdSurface *s,int x,int y) {
    unsigned int n=(unsigned int)strlen(s->message);
    if(x>=9 && y>=8 && y<15 && (unsigned int)(x-9)<n*6) {
        const unsigned char *g=glyph(s->message[(x-9)/6]);
        if(g && (x-9)%6<5 && (g[y-8]&(1U<<(4-(x-9)%6)))) return s->format==3?0xFFFFFFFFU:0xFFFFU;
    }
    return 0;
}
static int cell_matches(const PwOsdSurface *s,int cell) {
    int x,y,end=(cell+1)*6;if(end>s->width) end=s->width;
    for(y=0;y<14;++y) for(x=cell*6;x<end;++x)
        if(read_pixel(s,x+5,y+5)!=painted(s,x+5,y+5)) return 0;
    return 1;
}
static unsigned int clear_surface(PwOsdSurface *s) {
    unsigned int restored=0;int cell,x,y,end;
    if(!s->active) return 0;
    for(cell=0;cell*6<s->width;++cell) {
        if(!s->owned[cell] || !cell_matches(s,cell)) continue;
        end=(cell+1)*6;if(end>s->width) end=s->width;
        for(y=0;y<14;++y) for(x=cell*6;x<end;++x) pixel(s->framebuffer,s->stride,s->format,x+5,y+5,s->original[y][x]);
        ++restored;
    }
    s->active=0;return restored;
}
unsigned int pw_osd_clear(PwOsdLayer *layer) {
    return layer?clear_surface(layer->surfaces)+clear_surface(layer->surfaces+1):0;
}
int pw_osd_present(PwOsdLayer *layer,void *fb,int stride,int format,const char *message) {
    PwOsdSurface *s=0;char text[PW_OSD_CHARS+1];int i,x,y;
    if(!layer || !fb || !message || stride<480 || stride>1024 || format<0 || format>3) return 0;
    for(i=0;i<PW_OSD_CHARS && message[i];++i) text[i]=message[i];
    text[i]=0;if(!i) return 0;
    for(i=0;i<2;++i) if(layer->surfaces[i].framebuffer==fb) {s=layer->surfaces+i;break;}
    if(!s) {s=layer->surfaces+(layer->next++%2);clear_surface(s);s->framebuffer=fb;s->active=0;}
    if(s->stride!=stride || s->format!=format) s->active=0; /* New layout is not the old image. */
    if(s->active && strcmp(s->message,text)) clear_surface(s);
    s->stride=stride;s->format=format;
    if(!s->active) {
        strcpy(s->message,text);s->width=6+(int)strlen(text)*6;
        for(y=0;y<14;++y) for(x=0;x<s->width;++x) s->original[y][x]=read_pixel(s,x+5,y+5);
        memset(s->owned,1,sizeof(s->owned));s->active=1;
    } else {
        for(i=0;i*6<s->width;++i) if(s->owned[i] && !cell_matches(s,i)) s->owned[i]=0;
    }
    return pw_osd_draw(fb,stride,format,text);
}
