#include "host.h"
#include "../../fixtures/game2048_host_expectations.h"
#include <stdio.h>
#include <string.h>

static int mismatch(const char *kind,unsigned x,unsigned y,uint32_t got,uint32_t want,bool report)
{
    if(report) fprintf(stderr,"SEMANTIC_MISMATCH: %s x%u y%u actual=%08x expected=%08x\n",kind,x,y,got,want);
    return 1;
}
static int image(const twx_presentation *p,unsigned frame,bool terminal,const char *control,bool report)
{
    if(!p->frames) { if(report) fputs("MISSING_OUTPUT: complete front required\n",stderr); return 2; }
    const uint8_t *board=frame==0?TWX_GAME2048_REPLAY_G0_BOARD:
        frame==2?TWX_GAME2048_REPLAY_G1_BOARD:TWX_GAME2048_REPLAY_G25_BOARD;
    for(unsigned player=0;player<2;++player) for(unsigned d=0;d<6;++d)
        for(unsigned row=0;row<5;++row) for(unsigned bit=0;bit<8;++bit) {
            unsigned value=terminal?(d<3?0:d-2):(!player && frame>=25 && d==5?4:0);
            unsigned x=TWX_HOST_SCORE_X+8*d+bit,y=(player?TWX_HOST_P1_Y:TWX_HOST_P0_Y)+row;
            if(control && !strcmp(control,"p1-row") && player) ++y;
            uint8_t bits=SC_DIGITS[value][4-row];
            if(control && !strcmp(control,player?"p1-bit":"p0-bit") && d==0 && row==0 && bit==0) bits^=128;
            uint32_t color=player?(terminal?TWX_HOST_INACTIVE:TWX_HOST_BLACK):TWX_HOST_TILE4;
            uint32_t want=(bits&(128>>bit))?color:TWX_HOST_BLACK;
            uint32_t got=p->pixels[y*160+x];
            if(got!=want) return mismatch(player?"P1":"P0",x,y,got,want,report);
        }
    for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c)
        for(unsigned row=0;row<11;++row) for(unsigned bit=0;bit<(c?8:6);++bit) {
            unsigned x=TWX_HOST_TILE_X[c]+bit,y=62+21*r+row;
            unsigned tile=terminal?1+(r+c)%2:board[r*4+c];
            uint8_t bits=TWX_GAME2048_TILE_ROWS[tile][10-row];
            if(control && !strcmp(control,"tile-bit") && !r && !c && !row && !bit) bits^=128;
            unsigned h=x+68;
            bool pf=(h>=112&&h<120)||(h>=128&&h<136)||(h>=144&&h<152)||(h>=160&&h<168)||(h>=176&&h<184);
            uint32_t want=(bits&(128>>bit))?(tile==0?TWX_HOST_BLACK:tile==1?TWX_HOST_TILE2:TWX_HOST_TILE4):
                (pf?TWX_HOST_BACKDROP:TWX_HOST_BLACK);
            if(control && !strcmp(control,"palette") && tile) want^=0x00010000;
            uint32_t got=p->pixels[(y+(control&&!strcmp(control,"crop")?1:0))*160+x];
            if(got!=want) return mismatch("tile",x,y,got,want,report);
        }
    /* Outside player glyphs: source PF1/2 leaves the grid backdrop color. */
    if(p->pixels[62*160+44]!=TWX_HOST_BACKDROP)
        return mismatch("backdrop",44,62,p->pixels[62*160+44],TWX_HOST_BACKDROP,report);
    return 0;
}
static bool until(twx_host *h,uint64_t end)
{
    const uint64_t edges[]={6200,6400,89925,149661,866493,926229};
    while(h->guest_cc<end) {
        uint64_t next=end;
        for(unsigned i=0;i<6;++i) if(edges[i]>h->guest_cc && edges[i]<next) next=edges[i];
        if(next-h->guest_cc>4096) next=h->guest_cc+4096;
        memset(&h->input,0,sizeof h->input);
        h->input.joystick_fire=h->guest_cc>=edges[0]&&h->guest_cc<edges[1];
        h->input.joystick_right=h->guest_cc>=edges[2]&&h->guest_cc<edges[3];
        h->input.joystick_up=h->guest_cc>=edges[4]&&h->guest_cc<edges[5];
        if(!twx_host_advance(h,next-h->guest_cc)) { fputs("GUEST_STOP: native output/time/presentation contract\n",stderr); return false; }
    }
    return true;
}
int main(int argc,char **argv)
{
    twx_host h;
    if(argc!=3 || !twx_host_open(&h,argv[1],TWX_CART_UNBANKED_2K)) return 1;
    const unsigned frames[]={0,2,25};
    int bad=0;
    for(unsigned i=0;i<3 && !bad;++i) {
        unsigned g=frames[i];
        uint8_t ram[128];
        bad=!until(&h,TWX_GAME2048_NESTED_G0_POLL_START_CC+g*UINT64_C(59736)+TWX_GAME2048_CHECKPOINT_DELAY_CC) ||
            twx_machine_read_riot_ram(h.machine,0,ram,sizeof ram)!=TWX_OK;
        const uint8_t *board=g==0?TWX_GAME2048_REPLAY_G0_BOARD:g==2?TWX_GAME2048_REPLAY_G1_BOARD:TWX_GAME2048_REPLAY_G25_BOARD;
        for(unsigned r=0;r<4&&!bad;++r) for(unsigned c=0;c<4;++c)
            if(ram[5+5*r+c]!=board[4*r+c]) bad=1;
        const uint8_t *score=g>=25?TWX_GAME2048_REPLAY_P0_SCORE_FOUR:TWX_GAME2048_REPLAY_P0_SCORE_ZERO;
        if(!bad && (memcmp(ram+0x40,score,3) || memcmp(ram+0x43,TWX_GAME2048_REPLAY_P1_SCORE_ZERO,3))) bad=1;
        if(bad) { fputs("SEMANTIC_MISMATCH: fixed source board/BCD checkpoint\n",stderr); break; }
        bad=!until(&h,16416+(g+1)*UINT64_C(59736)) || image(&h.presentation,g,false,NULL,true);
        const char *controls[]={"crop","palette","p0-bit","tile-bit"};
        for(unsigned k=0;k<4&&!bad;++k)
            if(image(&h.presentation,g,false,controls[k],false)!=1) { fprintf(stderr,"CONTROL_FAILURE: natural %s G%u\n",controls[k],g); bad=1; }
    }
    twx_host_close(&h);
    if(bad || !twx_host_open(&h,argv[2],TWX_CART_UNBANKED_2K)) return 1;
    /* Explicit source-seeded terminal case; G128 has finished the FX and
     * renders the source's visible high score. No injected RAM or ROM patch. */
    bad=!until(&h,SC_NO_MOVES_VISIBLE+129*SC_PERIOD) || image(&h.presentation,128,true,NULL,true);
    const char *controls[]={"p1-row","p1-bit","p0-bit","tile-bit","crop","palette"};
    for(unsigned k=0;k<6&&!bad;++k)
        if(image(&h.presentation,128,true,controls[k],false)!=1) { fprintf(stderr,"CONTROL_FAILURE: terminal %s\n",controls[k]); bad=1; }
    twx_presentation absent={0};
    if(image(&absent,0,false,"p0-bit",false)!=2) bad=1;
    twx_host_close(&h);
    if(!bad) puts("SDL3_SOURCE_PIXELS_PASS: natural initial moved scored all board rows P0 hidden P1; source-seeded terminal visible P1; semantic controls distinguish missing output");
    return bad?1:0;
}
