#ifndef SNAPSHOT_WIRE_EXPECTATIONS_H
#define SNAPSHOT_WIRE_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Independent wire model: historical format-6 reset bytes and the phase 65
 * wire contract. Digests are SHA-256 of zero-filled images of the stated size;
 * neither a cartridge descriptor nor the production codec supplies data. */
static inline int snapshot65_expected(uint8_t out[692], unsigned board,
                                      unsigned profile, int seeded)
{
    static const uint32_t sizes[9] = {4096,2048,8192,16384,32768,8192,16384,32768,8192};
    static const uint8_t startup[9] = {0,0,1,3,7,1,3,7,4};
    static const uint8_t digests[5][32] = {
        {0xad,0x7f,0xac,0xb2,0x58,0x6f,0xc6,0xe9,0x66,0xc0,0x04,0xd7,0xd1,0xd1,0x6b,0x02,0x4f,0x58,0x05,0xff,0x7c,0xb4,0x7c,0x7a,0x85,0xda,0xbd,0x8b,0x48,0x89,0x2c,0xa7},
        {0xe5,0xa0,0x0a,0xa9,0x99,0x1a,0xc8,0xa5,0xee,0x31,0x09,0x84,0x4d,0x84,0xa5,0x55,0x83,0xbd,0x20,0x57,0x2a,0xd3,0xff,0xcd,0x42,0x79,0x2f,0x3c,0x36,0xb1,0x83,0xad},
        {0x9f,0x1d,0xcb,0xc3,0x5c,0x35,0x0d,0x60,0x27,0xf9,0x8b,0xe0,0xf5,0xc8,0xb4,0x3b,0x42,0xca,0x52,0xb7,0x60,0x44,0x59,0xc0,0xc4,0x2b,0xe3,0xaa,0x88,0x91,0x3d,0x47},
        {0x4f,0xe7,0xb5,0x9a,0xf6,0xde,0x3b,0x66,0x5b,0x67,0x78,0x8c,0xc2,0xf9,0x98,0x92,0xab,0x82,0x7e,0xfa,0xe3,0xa4,0x67,0x34,0x2b,0x3b,0xb4,0xe3,0xbc,0x8e,0x5b,0xfe},
        {0xc3,0x50,0x20,0x47,0x3a,0xed,0x1b,0x46,0x42,0xcd,0x72,0x6c,0xad,0x72,0x7b,0x63,0xff,0xf2,0x82,0x4a,0xd6,0x8c,0xed,0xd7,0xff,0xb7,0x3c,0x7c,0xbd,0x89,0x04,0x79}
    };
    static const unsigned digest_index[9] = {0,1,2,3,4,2,3,4,2};
    size_t i;
    if (!out || board >= 9 || profile >= 3 || (seeded && board < 5)) return 0;
    memset(out, 0, 692);
    memcpy(out, "TWXSTATE", 8);
    out[8] = (uint8_t)(profile == 2 ? 9 : 8); out[10] = 64;
    out[16] = (uint8_t)profile; out[20] = (uint8_t)board;
    for (i = 0; i < 4; ++i) out[24+i] = (uint8_t)(sizes[board] >> (8*i));
    out[28] = 0x74; out[29] = 0x02;
    memcpy(out+32, digests[digest_index[board]], 32);
    out[196] = 0xff; out[197] = 0x40; out[199] = 1; out[201] = 1;
    out[275] = 0x0f; out[277] = 0xff; out[278] = 1;
    out[287] = 0x0f; out[289] = 0xff; out[290] = 1;
    out[306] = 0x24; out[371] = startup[board]; out[392] = 68;
    out[561] = 0xff;
    if (board == 8) { out[690] = 5; out[691] = 6; }
    if (seeded) {
        out[64] = 0x5a; out[561] = 0x5a;
        if (board == 8) { out[371] = 1; out[690] = 2; out[691] = 3; }
        else { out[371] = 0; for (i = 0; i < 128; ++i) out[562+i] = (uint8_t)(i ^ 0xa5u); }
    }
    return 1;
}

/* Project only a correctly framed original-board current record. */
static inline int snapshot65_project(uint8_t out[562], const uint8_t current[692], unsigned profile)
{
    size_t i;
    if (!out || !current || profile >= 3 || memcmp(current,"TWXSTATE",8) ||
        current[8] != (profile == 2 ? 9 : 8) || current[9] || current[10] != 64 || current[11] ||
        current[16] != profile || current[17] || current[18] || current[19] ||
        current[20] > 4 || current[21] || current[22] || current[23] ||
        current[28] != 0x74 || current[29] != 2 || current[30] || current[31]) return 0;
    for (i = 562; i < 692; ++i) if (current[i]) return 0;
    memcpy(out,current,562); out[8] = (uint8_t)(profile == 2 ? 7 : 6);
    out[9] = 0; out[28] = 0xf2; out[29] = 1; out[30] = out[31] = 0;
    return 1;
}

/* Returns size when equal, otherwise the first differing byte. */
static inline size_t snapshot65_difference(const uint8_t *a, const uint8_t *b, size_t size)
{
    size_t i; for (i = 0; i < size; ++i) if (a[i] != b[i]) return i; return size;
}

typedef struct snapshot65_guest {
    unsigned board, cut_clocks, tail_clocks;
    uint8_t selectors[3], ram0, riot[17];
} snapshot65_guest;

/* SC cut is after cycle 40; E0 cut follows the cycle-64 switching read.
 * RIOT signatures are terminal observations at the admitted endpoints. */
static const snapshot65_guest snapshot65_guests[4] = {
    {5,120,392,{1,0,0},0xf0,{0x35,0x35,0xf0,0xf0,0xa0,0xa1,0,0,0,0,0,0,0,0,0,0,0x5a}},
    {6,120,392,{3,0,0},0xf0,{0x35,0x35,0xf0,0xf0,0xa0,0xa1,0xa2,0xa3,0,0,0,0,0,0,0,0,0x5a}},
    {7,120,392,{7,0,0},0xf0,{0x35,0x35,0xf0,0xf0,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0,0,0,0,0x5a}},
    {8,192,108,{7,1,2},0,{0xa4,0xa5,0xa6,0xa7,0xd7,0xa7,0xa1,0xd2,0xa2,0xe8,0xa2,0xa7,0,0,0,0,0x5a}}
};

#ifdef SNAPSHOT65_SELF_CHECK
#include <stdio.h>
int main(void)
{
    static const uint8_t prefix[562] = {
        [0]='T',[1]='W',[2]='X',[3]='S',[4]='T',[5]='A',[6]='T',[7]='E',
        [8]=8,[10]=64,[24]=0,[25]=16,[28]=0x74,[29]=2,
        [32]=0xad,[33]=0x7f,[34]=0xac,[35]=0xb2,[36]=0x58,[37]=0x6f,[38]=0xc6,[39]=0xe9,
        [40]=0x66,[41]=0xc0,[42]=0x04,[43]=0xd7,[44]=0xd1,[45]=0xd1,[46]=0x6b,[47]=0x02,
        [48]=0x4f,[49]=0x58,[50]=0x05,[51]=0xff,[52]=0x7c,[53]=0xb4,[54]=0x7c,[55]=0x7a,
        [56]=0x85,[57]=0xda,[58]=0xbd,[59]=0x8b,[60]=0x48,[61]=0x89,[62]=0x2c,[63]=0xa7,
        [196]=0xff,[197]=0x40,[199]=1,[201]=1,[275]=0x0f,[277]=0xff,[278]=1,
        [287]=0x0f,[289]=0xff,[290]=1,[306]=0x24,[392]=68,[561]=0xff
    };
    static const uint8_t selectors[9] = {0,0,1,3,7,1,3,7,4};
    static const uint16_t sizes[9] = {4096,2048,8192,16384,32768,8192,16384,32768,8192};
    static const char *const hashes[9] = {
        "ad7facb2586fc6e966c004d7d1d16b024f5805ff7cb47c7a85dabd8b48892ca7",
        "e5a00aa9991ac8a5ee3109844d84a55583bd20572ad3ffcd42792f3c36b183ad",
        "9f1dcbc35c350d6027f98be0f5c8b43b42ca52b7604459c0c42be3aa88913d47",
        "4fe7b59af6de3b665b67788cc2f99892ab827efae3a467342b3bb4e3bc8e5bfe",
        "c35020473aed1b4642cd726cad727b63fff2824ad68cedd7ffb73c7cbd890479",
        "9f1dcbc35c350d6027f98be0f5c8b43b42ca52b7604459c0c42be3aa88913d47",
        "4fe7b59af6de3b665b67788cc2f99892ab827efae3a467342b3bb4e3bc8e5bfe",
        "c35020473aed1b4642cd726cad727b63fff2824ad68cedd7ffb73c7cbd890479",
        "9f1dcbc35c350d6027f98be0f5c8b43b42ca52b7604459c0c42be3aa88913d47"};
    static const size_t offsets[8] = {8,28,371,562,689,690,691,561};
    static const char *const names[8] = {"version","payload","selector0","first RAM","last RAM","selector1","selector2","latch"};
    static const uint8_t guest_riot[4][17] = {
        {0x35,0x35,0xf0,0xf0,0xa0,0xa1,0,0,0,0,0,0,0,0,0,0,0x5a},
        {0x35,0x35,0xf0,0xf0,0xa0,0xa1,0xa2,0xa3,0,0,0,0,0,0,0,0,0x5a},
        {0x35,0x35,0xf0,0xf0,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0,0,0,0,0x5a},
        {0xa4,0xa5,0xa6,0xa7,0xd7,0xa7,0xa1,0xd2,0xa2,0xe8,0xa2,0xa7,0,0,0,0,0x5a}};
    uint8_t a[692], b[692], historic[562]; char hex[65]; unsigned board, profile; size_t i;
    for (board=0; board<9; ++board) for (profile=0; profile<3; ++profile) {
        if (!snapshot65_expected(a,board,profile,0)) return 1;
        memset(b,0,sizeof b); memcpy(b,prefix,sizeof prefix);
        b[8]=(uint8_t)(profile==2?9:8); b[16]=(uint8_t)profile; b[20]=(uint8_t)board;
        b[24]=(uint8_t)sizes[board]; b[25]=(uint8_t)(sizes[board]>>8); b[371]=selectors[board];
        for (i=0;i<32;++i) { unsigned x; if (sscanf(hashes[board]+2*i,"%2x",&x)!=1) return 1; b[32+i]=(uint8_t)x; }
        if (board==8) { b[690]=5; b[691]=6; }
        if (snapshot65_difference(a,b,692)!=692) return 1;
        for (i=0;i<32;++i) (void)snprintf(hex+2*i,3,"%02x",a[32+i]);
        if (strcmp(hex,hashes[board])) return 1;
        if (board<5) {
            if (!snapshot65_project(historic,a,profile)) return 1;
            b[8]=(uint8_t)(profile==2?7:6); b[28]=0xf2; b[29]=1;
            if (snapshot65_difference(historic,b,562)!=562) return 1;
            a[689]=1; if (snapshot65_project(historic,a,profile)) return 1;
        } else {
            if (!snapshot65_expected(a,board,profile,1)) return 1;
            b[64]=0x5a; b[561]=0x5a;
            if (board==8) { b[371]=1; b[690]=2; b[691]=3; }
            else { b[371]=0; for(i=0;i<128;++i) b[562+i]=(uint8_t)(i^0xa5u); }
            if (snapshot65_difference(a,b,692)!=692) return 1;
        }
    }
    if (!snapshot65_expected(a,8,2,1)) return 1;
    for(i=0;i<8;++i) { memcpy(b,a,692); b[offsets[i]]^=1;
        if(snapshot65_difference(a,b,692)!=offsets[i]) { fprintf(stderr,"control %s failed\n",names[i]); return 1; } }
    for(i=0;i<4;++i) {
        const snapshot65_guest *g=&snapshot65_guests[i];
        if(g->board!=i+5 || g->cut_clocks!=(i==3?192u:120u) || g->tail_clocks!=(i==3?108u:392u) ||
           g->selectors[0]!=(i==3?7:selectors[i+5]) || g->selectors[1]!=(i==3?1:0) ||
           g->selectors[2]!=(i==3?2:0) || g->ram0!=(i==3?0:0xf0) || memcmp(g->riot,guest_riot[i],17)) return 1;
    }
    puts("SNAPSHOT65_MODEL_PASS boards=9 profiles=3 controls=8 cuts=4"); return 0;
}
#endif
#endif
