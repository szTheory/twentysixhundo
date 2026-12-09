#include "internal/twx_internal.h"
#include "game2048_play_expectations.h"
#include <stdio.h>
#include <string.h>

/* A TAP-producing C test: missing private instrumentation is an assertion
 * failure, not an unresolved-symbol/build failure. No fake counter values. */
#ifdef TWX_TEST_ALLOCATION_COUNTERS
#define REQUIRE(x,m) do { if(!(x)) { detail=(m);goto cleanup; } } while(0)
static int probe(const char *path)
{
    const char *detail=NULL;
    twx_machine *a=NULL,*b=NULL,*failed=(twx_machine *)(uintptr_t)1;
    uint8_t bytes[2048],ram[128];
    FILE *f=fopen(path,"rb");
    if(!f)return 2;
    size_t n=fread(bytes,1,sizeof bytes,f);int tail=fgetc(f);int error=ferror(f),closed=fclose(f);
    if(n!=sizeof bytes || tail!=EOF || error || closed)return 2;
    REQUIRE(twx_test_allocation_reset(),"reset with no live machine");
    REQUIRE(twx_machine_create(TWX_PROFILE_NTSC_COLOR,&a)==TWX_OK,"first create");
    twx_test_allocation_stats s=twx_test_allocation_query();
    REQUIRE(s.attempts==1&&s.successes==1&&s.requested_bytes==sizeof(*a)&&s.live_bytes==sizeof(*a)&&s.peak_bytes==sizeof(*a),"actual allocation extent after create");
    REQUIRE(!twx_test_allocation_reset(),"live accounting cannot be reset");
    REQUIRE(twx_machine_create(TWX_PROFILE_NTSC_COLOR,&b)==TWX_OK,"interleaved create");
    s=twx_test_allocation_query();
    REQUIRE(s.attempts==2&&s.successes==2&&s.requested_bytes==2*sizeof(*a)&&s.live_bytes==2*sizeof(*a)&&s.peak_bytes==2*sizeof(*a),"aggregate two live extents");
    REQUIRE(twx_machine_load_cartridge(a,TWX_CART_UNBANKED_2K,bytes,sizeof bytes)==TWX_OK&&twx_machine_load_cartridge(b,TWX_CART_UNBANKED_2K,bytes,sizeof bytes)==TWX_OK,"interleaved copied content");
    uint64_t now=0,end=60057+26*UINT64_C(59736)+4236;
    const uint64_t edges[]={6200,6400,89925,149661,866493,926229};
    while(now<end) {
        uint64_t next=end;
        for(unsigned i=0;i<6;++i)if(edges[i]>now&&edges[i]<next)next=edges[i];
        if(next-now>4096)next=now+4096;
        twx_input in={0};in.joystick_fire=now>=edges[0]&&now<edges[1];
        in.joystick_right=now>=edges[2]&&now<edges[3];in.joystick_up=now>=edges[4]&&now<edges[5];
        twx_output_buffers out={0};twx_advance_result r;
        REQUIRE(twx_machine_advance(a,&in,next-now,&out,&r)==TWX_OK&&r.stop_reason==TWX_STOP_BUDGET_EXHAUSTED&&r.guest_color_clock_after==next,"normal replay advance");
        REQUIRE(twx_machine_advance(b,&in,next-now,&out,&r)==TWX_OK&&r.guest_color_clock_after==next,"interleaved normal replay");
        now=next;
    }
    REQUIRE(twx_machine_read_riot_ram(a,0,ram,sizeof ram)==TWX_OK&&ram[0x42]==4,"source scored checkpoint");
    for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col)
        REQUIRE(ram[5+5*row+col]==TWX_GAME2048_REPLAY_G26_BOARD[4*row+col],"source board");
    REQUIRE(twx_machine_reset(a)==TWX_OK&&twx_machine_load_cartridge(a,TWX_CART_UNBANKED_2K,bytes,sizeof bytes)==TWX_OK,"reset and same-board replacement");
    REQUIRE(twx_machine_load_cartridge(a,TWX_CART_UNBANKED_2K,bytes,sizeof bytes-1)==TWX_INVALID_IMAGE_SIZE,"refused content");
    twx_input neutral={0};twx_output_buffers out={0};twx_advance_result r;
    REQUIRE(twx_machine_advance(a,&neutral,0,&out,&r)==TWX_INVALID_ARGUMENT,"refused advance");
    s=twx_test_allocation_query();
    REQUIRE(s.attempts==2&&s.successes==2&&s.requested_bytes==2*sizeof(*a)&&s.live_bytes==2*sizeof(*a),"no project allocation after creates");
    twx_machine_destroy(NULL);
    REQUIRE(twx_test_allocation_query().live_bytes==2*sizeof(*a),"null destroy leaves accounting");
    twx_test_fail_next_machine_allocation();
    REQUIRE(twx_machine_create(TWX_PROFILE_NTSC_COLOR,&failed)==TWX_OUT_OF_MEMORY&&failed==(twx_machine *)(uintptr_t)1&&!twx_test_machine_allocation_failure_pending(),"failed create preserves output and consumes injection");
    s=twx_test_allocation_query();
    REQUIRE(s.attempts==3&&s.successes==2&&s.requested_bytes==3*sizeof(*a)&&s.live_bytes==2*sizeof(*a)&&s.peak_bytes==2*sizeof(*a),"failure counts requested extent without live bytes");
    twx_machine_destroy(a);a=NULL;
    REQUIRE(twx_test_allocation_query().live_bytes==sizeof(*b),"interleaved peer remains live");
    REQUIRE(twx_machine_reset(b)==TWX_OK,"peer still usable");
    twx_machine_destroy(b);b=NULL;s=twx_test_allocation_query();
    REQUIRE(!s.live_bytes,"live zero after teardown");
    printf("# ALLOCATION_REPORT: artifact=private-TWX_TEST_TRACE machine_bytes=%zu attempts=%llu successes=%llu requested_bytes=%llu live_bytes=%llu peak_bytes=%llu post_create_allocations=0\n",sizeof(twx_machine),(unsigned long long)s.attempts,(unsigned long long)s.successes,(unsigned long long)s.requested_bytes,(unsigned long long)s.live_bytes,(unsigned long long)s.peak_bytes);
    REQUIRE(twx_test_allocation_reset(),"reset after complete teardown");
cleanup:
    twx_machine_destroy(a);twx_machine_destroy(b);
    if(detail) { printf("not ok 1 - allocation_site_counters\n# %s\n",detail);return 1; }
    puts("ok 1 - allocation_site_counters");return 0;
}
#endif
int main(int argc,char **argv)
{
    puts("TAP version 13\n1..1");
    if(argc!=2)return 2;
#ifdef TWX_TEST_ALLOCATION_COUNTERS
    return probe(argv[1]);
#else
    (void)argv;
    puts("not ok 1 - allocation_site_counters\n# missing actual create/destroy allocation counters");
    return 1;
#endif
}
