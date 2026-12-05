#include "hdmi_pio_mode2_planar.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static pm_hdmi_mode1_encoder e;
static pm_hdmi_mode1_line line, initial;
static uint32_t rng = 0x381659abu;
static uint32_t next(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static unsigned ones(unsigned x) { unsigned n=0; for(;x;x&=x-1) ++n; return n; }
static unsigned ref(unsigned v, int *rd)
{
    unsigned n=ones(v), q=v&1u;
    unsigned inv=n>4 || (n==4 && !(v&1u));
    for(unsigned k=1;k<8;++k) q |= (((q>>(k-1))^(v>>k)^inv)&1u)<<k;
    int d=2*(int)ones(q)-8;
    unsigned m=!inv, s;
    if(!*rd || !d) s=m ? q|256u : (q^255u)|512u;
    else if((*rd>0)==(d>0)) s=(q^255u)|(m<<8)|512u;
    else s=q|(m<<8);
    *rd+=2*(int)ones(s)-10;
    return s;
}
static unsigned level(unsigned c,unsigned l)
{
    return (l==0 ? (c&1u)*3u : l==1 ? (c>>1)&3u : (c>>3)*3u)*85u;
}
static void verify(const uint8_t row[160])
{
    line=initial;
    pm_hdmi_mode2_encode_planar(&e,row,&line);
    for(unsigned lane=0;lane<3;++lane) {
        int rd=0;
        for(unsigned i=0;i<320;++i) {
            unsigned c=(row[i/2]>>((i&1)*4))&15u;
            unsigned a=ref(level(c,lane),&rd), b=ref(level(c,lane),&rd);
            assert((line.lane[lane][PM_HDMI_PIO_ACTIVE_PAIR+i]&0xfffffu)==(a|(b<<10)));
        }
        for(unsigned i=0;i<PM_HDMI_MODE1_WORDS;++i)
            if(i<PM_HDMI_PIO_ACTIVE_PAIR || i>=PM_HDMI_PIO_ACTIVE_PAIR+320)
                assert(line.lane[lane][i]==initial.lane[lane][i]);
    }
}
int main(void)
{
    assert(pm_hdmi_mode1_init(&e)==PM_HDMI_MODE1_PATTERNS);
    pm_hdmi_mode1_blank(&initial,false);
    uint8_t row[160];
    for(unsigned p=0;p<256;++p) { memset(row,p,sizeof row); verify(row); }
    for(unsigned i=0;i<4096;++i) {
        for(unsigned j=0;j<160;++j) row[j]=(uint8_t)next();
        verify(row);
    }
    puts("MODE2 planar: 4352 lines, exact active symbols and untouched control periods");
    return 0;
}
