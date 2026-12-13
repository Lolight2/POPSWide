#include "compatibility.h"
#include <string.h>
static int hex(char c) {return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
int pw_candidate_choice(const char *choices,const char *serial,const unsigned char *id) {
    int found=0,result=0;
    if(!choices || !serial || !id) return -2;
    while(*choices) {
        const char *key=choices,*value;unsigned int n=0,i;int same=1;
        for(i=0;i<10;++i) {
            char c=*choices;if(!c || (i==4?c!='-':(i<4?c<'A'||c>'Z':c<'0'||c>'9'))) return -2;
            ++choices;
        }
        if(*choices++!=':') return -2;
        value=choices;
        while(*choices && *choices!=',') {if(hex(*choices)<0 || ++n>64) return -2;++choices;}
        if(n<8) return -2;
        for(i=0;i<n;++i) if(hex(value[i])!=(int)((id[i/2]>>(i&1?0:4))&15)) same=0;
        if(!strncmp(key,serial,10)) {if(found++) return -2;result=same?1:-1;}
        if(*choices==',') {++choices;if(!*choices)return -2;}
    }
    return result;
}
static unsigned int size(unsigned int op) {return op==0x30?1:(op==0x80?2:(op==0x90?4:0));}
int pw_direct_shape(const PwCode *c,unsigned int n) {
    unsigned int i,j,found=0;
    if(n>64 || pw_vm_validate(c,n)) return 0;
    for(i=0;i<n;++i) {
        unsigned int op=c[i].word>>24,w=size(op),at=c[i].word&0xFFFFFFU;
        if(w) {
            ++found;
            if(at<0x10000 || at>0x1FFFF0) return 0;
            /* Byte substitutions may touch immediate bits, never opcode/registers. */
            if(w==1 && (at&3U)>1) return 0;
            for(j=0;j<i;++j) {
                unsigned int ow=size(c[j].word>>24),oa=c[j].word&0xFFFFFFU;
                if(ow && at<oa+ow && oa<at+w) return 0;
            }
        } else if(op && op!=0xA4 && op!=0xC0 && !(op>=0xC3&&op<=0xC6) &&
                  !(op>=0xA0&&op<=0xA3) && !(op>=0xD0&&op<=0xD3) && !(op>=0xE0&&op<=0xE3)) return 0;
    }
    return found!=0;
}
int pw_direct_ready(const PwBus *b,const PwCode *c,unsigned int n) {
    unsigned int i,j,changed=0;
    if(!b || !b->read || b->size<0x200000 || !pw_direct_shape(c,n)) return 0;
    for(i=0;i<n;++i) {
        unsigned int w=size(c[i].word>>24),at=c[i].word&0xFFFFFFU,word_at=at&~3U,op,nonzero=0;
        uint32_t old,new_value;
        if(!w) continue;
        old=b->read(b->context,word_at,4);new_value=old;
        /* Evaluate paired halfwords together without changing their execution order. */
        for(j=0;j<n;++j) {
            unsigned int jw=size(c[j].word>>24),ja=c[j].word&0xFFFFFFU;
            if(jw && (ja&~3U)==word_at) {
                if(jw==4) new_value=c[j].value;
                else {unsigned int shift=(ja&3U)*8U;uint32_t bits=jw==1?0xFFU:0xFFFFU;
                    new_value=(new_value&~(bits<<shift))|(c[j].value<<shift);}
            }
        }
        op=old>>26;
        if((old>>16)!=(new_value>>16) || op<8 || op>15 || !((old>>16)&31U) ||
           (op==15 && ((old>>21)&31U))) return 0;
        for(j=0;j<8;++j) if(b->read(b->context,word_at-16+j*4,4)) ++nonzero;
        if(nonzero<4) return 0;
        if(old!=new_value) changed=1;
    }
    return changed?2:1;
}
