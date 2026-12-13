#include "../include/present_core.h"
unsigned int pw_present_trampoline(uint32_t *o,uint32_t stub,uint32_t function,uint32_t data,uint32_t hook,uint32_t original) {
    /* Preserve all caller-saved GPRs and HI/LO. The C callee preserves s0-s7,
       gp, fp and sp. s5 receives the selected coefficient table and k0 the
       selected resolution row; both are unchanged on a declined adjustment. */
    static const unsigned int regs[]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,24,25,31};
    unsigned int i,n=0;
    (void)stub;
    o[n++]=original; /* addu s5,s4,t6; original delay slot executes before entry */
    o[n++]=0x27BDFF80; /* 128-byte aligned frame and preserved caller registers. */
    for(i=0;i<18;++i) o[n++]=0xAFA00000U|(regs[i]<<16)|(24+4*i);
    o[n++]=0x00004010; /* mfhi t0 */
    o[n++]=0xAFA80064;
    o[n++]=0x00004012; /* mflo t0 */
    o[n++]=0xAFA80068;
    o[n++]=0x03404021; /* PSP EABI fifth integer argument: t0=Sony k0 row. */
    o[n++]=0x3C040000U|((data+0x8000U)>>16);o[n++]=0x24840000U|(data&65535);
    o[n++]=0x02A02821; /* a1=original s5 */
    o[n++]=0x03803021; /* a2=original gp */
    o[n++]=0x00403821; /* a3=PAL bit from Sony's unchanged EXT delay slot */
    o[n++]=0x0C000000U|((function>>2)&0x03FFFFFFU);o[n++]=0;
    o[n++]=0x0040A821; /* s5=returned table */
    o[n++]=0x0060D021; /* k0=returned resolution row (v1 high half) */
    o[n++]=0x8FA80064;o[n++]=0x01000011; /* mthi t0 */
    o[n++]=0x8FA80068;o[n++]=0x01000013; /* mtlo t0 */
    for(i=0;i<18;++i) o[n++]=0x8FA00000U|(regs[i]<<16)|(24+4*i);
    o[n++]=0x08000000U|(((hook+8)>>2)&0x03FFFFFFU);o[n++]=0x27BD0080;
    return n;
}
unsigned int pw_present_clip_trampoline(uint32_t *o,uint32_t data,uint32_t hook) {
    unsigned int n=0,branch[5],reject,restore,i;
    /* Preserve Sony's border clear, and adjust only small clip truncations.
       A substantial source mask or cinematic constraint
       keeps Sony's clip. Neither vertices nor texture coordinates change. */
    o[n++]=0x9383365F; /* original lbu v1,0x365f(gp); delay t0=t3-1 already ran */
    o[n++]=0x27BDFFF0;o[n++]=0xAFA10000;o[n++]=0xAFB90004;o[n++]=0xAFB80008;
    o[n++]=0x3C010000U|((data+0x8000U)>>16);o[n++]=0x24210000U|(data&65535);
    o[n++]=0x8C390098; /* t9=clip_active */
    branch[0]=n;o[n++]=0x13200000;o[n++]=0;
    o[n++]=0x8C390088;o[n++]=0x0219C023;o[n++]=0x2F180003;
    branch[1]=n;o[n++]=0x13000000;o[n++]=0; /* Sony left inward rounding <=2 */
    o[n++]=0x8C39008C;o[n++]=0x0239C023;o[n++]=0x2F180003;
    branch[2]=n;o[n++]=0x13000000;o[n++]=0; /* Sony top inward rounding <=2 */
    o[n++]=(18U<<21)|(7U<<16)|(25U<<11)|0x2D; /* min t9,s2,a3 */
    o[n++]=0x8C380094;o[n++]=0x0319C023; /* bottom delta */
    o[n++]=0x2F180003;branch[3]=n;o[n++]=0x13000000;o[n++]=0; /* unsigned delta <=2 */
    o[n++]=(8U<<21)|(21U<<16)|(25U<<11)|0x2D; /* min t9,t0,s5 */
    o[n++]=0x8C380090;o[n++]=0x0319C023;
    o[n++]=0x8C39004C; /* original X correction, not a fixed four-pixel allowance */
    o[n++]=0x07210002;o[n++]=0; /* bgez t9,+2 */
    o[n++]=0x0019C823; /* negate */
    o[n++]=0x27390003;o[n++]=0x0319C02B; /* right delta < abs(dx)+3 */
    branch[4]=n;o[n++]=0x13000000;o[n++]=0;
    o[n++]=0x8C300088;o[n++]=0x8C31008C;
    o[n++]=0x8C280090;o[n++]=0x8C350090;o[n++]=0x8C270094;
    o[n++]=0x8C39009C;o[n++]=0x27390001;o[n++]=0xAC39009C; /* accepted counter */
    i=n;o[n++]=0x10000000;o[n++]=0;
    reject=n;
    o[n++]=0x8C3900A0;o[n++]=0x27390001;o[n++]=0xAC3900A0;
    restore=n;
    o[n++]=0x8FA10000;o[n++]=0x8FB90004;o[n++]=0x8FB80008;
    o[n++]=0x08000000U|(((hook+8)>>2)&0x03FFFFFFU);o[n++]=0x27BD0010;
    o[branch[0]]|=(restore-branch[0]-1)&65535U;
    for(unsigned int j=1;j<5;++j)o[branch[j]]|=(reject-branch[j]-1)&65535U;
    o[i]|=(restore-i-1)&65535U;
    return n;
}
