#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "host.h"
#include "board_reference.h"
#include <SDL3/SDL_scancode.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <string.h>

static twx_file_ops real_io;
static unsigned loads;
static twx_status counting_load(twx_machine *m,twx_cartridge_id b,const uint8_t *p,size_t n)
{ ++loads; return twx_machine_load_cartridge(m,b,p,n); }
static bool write_file(const char *path,const uint8_t *bytes,size_t n)
{ FILE *f=fopen(path,"wb"); if(!f) return false; bool ok=fwrite(bytes,1,n,f)==n; return fclose(f)==0 && ok; }
static size_t total_read;
static unsigned closes;
static ptrdiff_t fail_read(int fd,void *p,size_t n) { (void)fd;(void)p;(void)n; return -1; }
static ptrdiff_t short_read(int fd,void *p,size_t n)
{ ptrdiff_t r=real_io.read(fd,p,n>17?17:n); if(r>0) total_read+=(size_t)r; return r; }
static ptrdiff_t counted_read(int fd,void *p,size_t n)
{ ptrdiff_t r=real_io.read(fd,p,n); if(r>0) total_read+=(size_t)r; return r; }
static int fail_close(int fd) { ++closes; real_io.close(fd); return -1; }
static twx_status refuse_load(twx_machine *m,twx_cartridge_id b,const uint8_t *p,size_t n)
{ (void)m;(void)b;(void)p;(void)n; return TWX_INVALID_IMAGE_SIZE; }

#define REQUIRE(x, m) do { if (!(x)) { fprintf(stderr,"FILE_MISMATCH: %s\n",m); return 1; } } while (0)
static int board_matrix(const char *dir,const char *game2,const char *game8)
{
    static const struct { const char *name; twx_cartridge_id id; size_t size; } rows[]={
        {"unbanked-4k",TWX_CART_UNBANKED_4K,4096}, {"unbanked-2k",TWX_CART_UNBANKED_2K,2048},
        {"f8-8k",TWX_CART_BANKED_F8_8K,8192}, {"f6-16k",TWX_CART_BANKED_F6_16K,16384},
        {"f4-32k",TWX_CART_BANKED_F4_32K,32768}, {"f8sc-8k",TWX_CART_BANKED_F8SC_8K,8192},
        {"f6sc-16k",TWX_CART_BANKED_F6SC_16K,16384}, {"f4sc-32k",TWX_CART_BANKED_F4SC_32K,32768},
        {"e0-8k",TWX_CART_BANKED_E0_8K,8192}
    };
    static uint8_t images[5][32768], snapshots[9][692];
    const size_t sizes[]={2048,4096,8192,16384,32768};
    char image_path[256],state_path[256],err_path[256];
    snprintf(image_path,sizeof image_path,"%s/matrix-image",dir);
    snprintf(state_path,sizeof state_path,"%s/continue.tws",dir);
    snprintf(err_path,sizeof err_path,"%s/stderr",dir);
    for(size_t k=0;k<5;++k) twx_test_board_probe(images[k],sizes[k]);
    const char *fixtures[]={game2,game8}; const size_t indexes[]={0,2};
    for(size_t k=0;k<2;++k) {
        FILE *f=fopen(fixtures[k],"rb"); REQUIRE(f,"matrix fixture open");
        size_t n=sizes[indexes[k]];
        REQUIRE(fread(images[indexes[k]],1,n,f)==n && fgetc(f)==EOF && !fclose(f),"matrix fixture extent");
    }
    size_t count=0; const twx_board_row *table=twx_board_table(&count);
    REQUIRE(count==9,"matrix board count");
    twx_cartridge_id sentinel=TWX_CART_BANKED_E0_8K;
    REQUIRE(!twx_board_parse("not-a-board",&sentinel) && sentinel==TWX_CART_BANKED_E0_8K,"unknown parse preserves ID");
    for(size_t i=0;i<9;++i) {
        size_t k=0; while(sizes[k]!=rows[i].size) ++k;
        twx_cartridge_id id=TWX_CART_UNBANKED_4K; size_t extent=0;
        REQUIRE(table[i].id==rows[i].id && !strcmp(table[i].spelling,rows[i].name),"matrix order and spelling");
        REQUIRE(twx_board_parse(rows[i].name,&id) && id==rows[i].id,"matrix parse round trip");
        REQUIRE(twx_board_extent(id,&extent) && extent==rows[i].size,"matrix extent");
        char diagnostic[100]; snprintf(diagnostic,sizeof diagnostic,"ROM must be exactly %zu bytes for --board %s",extent,rows[i].name);
        REQUIRE(!strcmp(twx_rom_message(TWX_ROM_EXTENT,id),diagnostic),"exact extent diagnostic");
        REQUIRE(write_file(image_path,images[k],extent),"matrix image write");
        twx_host h; REQUIRE(twx_host_open(&h,image_path,id),"matrix open"); h.state_directory=dir;
        REQUIRE(twx_host_key(&h,SDL_SCANCODE_F6,true,false,0) && h.state_action==TWX_HOST_STATE_SAVED,"matrix save");
        uint8_t readback[693];
        REQUIRE(twx_state_file_read(dir,readback,sizeof readback,692,NULL)==TWX_STATE_FILE_OK,"matrix state read");
        memcpy(snapshots[i],readback,692);
        const char *error=twx_test_board_reference(id,rows[i].name,images[k],extent,readback,692);
        REQUIRE(!error,error ? error : "matrix native reference");
        twx_host_close(&h);
    }
    {
        uint8_t changed[692]; memcpy(changed,snapshots[2],sizeof changed); changed[20]=5;
        const char *error=twx_test_board_reference(rows[2].id,rows[2].name,images[2],8192,changed,sizeof changed);
        REQUIRE(error && !strcmp(error,"snapshot board"),"swapped ID comparator control");
        memcpy(changed,snapshots[2],sizeof changed); changed[100]^=1;
        error=twx_test_board_reference(rows[2].id,rows[2].name,images[2],8192,changed,sizeof changed);
        REQUIRE(error && !strcmp(error,"snapshot bytes"),"changed state comparator control");
    }
    unsigned cross=0,wrong=0; bool refusal_control=false;
    for(size_t i=0;i<9;++i) {
        size_t k=0; while(sizes[k]!=rows[i].size) ++k;
        REQUIRE(write_file(image_path,images[k],rows[i].size),"target image write");
        twx_host h,peer;
        REQUIRE(twx_host_open(&h,image_path,rows[i].id) && twx_host_open(&peer,image_path,rows[i].id),"target and peer open");
        REQUIRE(twx_host_advance(&h,256) && twx_host_advance(&peer,256),"target and peer advance");
        h.state_directory=dir; h.input.joystick_fire=true; h.debt=123; h.remainder=7;
        h.load=counting_load; loads=0;
        for(size_t j=0;j<9;++j) if(i!=j) {
            uint8_t before[692],after[692]; size_t written=0;
            REQUIRE(twx_machine_save_snapshot(h.machine,before,sizeof before,&written)==TWX_OK && written==692,"before refusal snapshot");
            twx_presentation presentation=h.presentation;
            uint64_t clock=h.guest_cc,debt=h.debt,remainder=h.remainder;
            twx_input input=h.input;
            if(rows[i].size==rows[j].size) {
                uint8_t offered[692]; memcpy(offered,snapshots[j],692);
                REQUIRE(twx_machine_restore_snapshot(h.machine,offered,sizeof offered)==TWX_SNAPSHOT_MISMATCH && !memcmp(offered,snapshots[j],692),"native cross-board mismatch preserves offered bytes");
                REQUIRE(write_file(state_path,offered,sizeof offered),"foreign state write");
                fflush(stderr); int saved=dup(STDERR_FILENO); FILE *capture=fopen(err_path,"wb");
                REQUIRE(saved>=0 && capture && dup2(fileno(capture),STDERR_FILENO)>=0,"capture refusal stderr");
                bool accepted=twx_host_key(&h,SDL_SCANCODE_F7,true,false,0);
                fflush(stderr); REQUIRE(dup2(saved,STDERR_FILENO)>=0 && !close(saved) && !fclose(capture),"restore stderr");
                struct stat st; REQUIRE(!stat(err_path,&st) && st.st_size==0,"cross-board refusal is silent");
                REQUIRE(accepted && h.state_action==TWX_HOST_STATE_RESUME_FAILED,"cross-board resume refused");
                uint8_t disk[693]; REQUIRE(twx_state_file_read(dir,disk,sizeof disk,692,NULL)==TWX_STATE_FILE_OK && !memcmp(disk,offered,692),"foreign state file unchanged");
                ++cross;
            } else {
                size_t other=0; while(sizes[other]!=rows[j].size) ++other;
                REQUIRE(write_file(image_path,images[other],rows[j].size),"wrong extent image");
                REQUIRE(!twx_host_replace(&h,image_path) && h.rom_result==TWX_ROM_EXTENT && loads==0,"wrong extent refused before load");
                char diagnostic[100]; snprintf(diagnostic,sizeof diagnostic,"ROM must be exactly %zu bytes for --board %s",rows[i].size,rows[i].name);
                REQUIRE(!strcmp(twx_rom_message(h.rom_result,h.board),diagnostic),"wrong extent exact diagnostic");
                ++wrong;
            }
            REQUIRE(twx_machine_save_snapshot(h.machine,after,sizeof after,&written)==TWX_OK && written==692 && !twx_test_snapshot_compare(before,after),"refusal preserves native state");
            if(!refusal_control && rows[i].size==rows[j].size) {
                uint8_t changed[692]; memcpy(changed,after,sizeof changed); changed[100]^=1;
                const char *error=twx_test_snapshot_compare(before,changed);
                REQUIRE(error && !strcmp(error,"snapshot bytes"),"post-refusal mutation comparator control");
                refusal_control=true;
            }
            REQUIRE(h.guest_cc==clock && h.debt==debt && h.remainder==remainder && !memcmp(&h.input,&input,sizeof input) && !memcmp(&h.presentation,&presentation,sizeof presentation),"refusal preserves host state");
            if(rows[i].size==rows[j].size) {
                /* The admitted F8 game is not an E0 program. Its first 256
                 * clocks still provide bounded continuation on both peers. */
                h.input=(twx_input){0};
                REQUIRE(twx_host_advance(&h,256) && twx_host_advance(&peer,256),"cross-board refusal continues");
                uint8_t peer_state[692]; size_t peer_written=0;
                REQUIRE(twx_machine_save_snapshot(h.machine,after,sizeof after,&written)==TWX_OK &&
                    twx_machine_save_snapshot(peer.machine,peer_state,sizeof peer_state,&peer_written)==TWX_OK &&
                    written==692 && peer_written==692 && !memcmp(after,peer_state,692),"cross-board continuation matches peer");
                h.input=input;
            }
        }
        h.input=(twx_input){0};
        REQUIRE(twx_host_advance(&h,256) && twx_host_advance(&peer,256),"refused session and peer continue");
        uint8_t a[692],b[692]; size_t na=0,nb=0;
        REQUIRE(twx_machine_save_snapshot(h.machine,a,sizeof a,&na)==TWX_OK && twx_machine_save_snapshot(peer.machine,b,sizeof b,&nb)==TWX_OK && na==692 && nb==692 && !memcmp(a,b,692),"continued session matches peer");
        twx_host_close(&h); twx_host_close(&peer);
    }
    REQUIRE(cross==10 && wrong==62 && refusal_control,"directed matrix counts and control");
    REQUIRE(!unlink(image_path) && !unlink(state_path) && !unlink(err_path),"matrix cleanup");
    puts("SDL3_BOARD_PASS boards=9 cross_restore=10 wrong_size=62");
    puts("SDL3_BOARD_CONTROLS_PASS swapped_id changed_state");
    return 0;
}
int main(int argc, char **argv)
{
    REQUIRE(argc == 3,"fixture arguments");
    twx_cartridge_id selected=TWX_CART_UNBANKED_2K;
    REQUIRE(twx_board_parse("f8sc-8k",&selected) && selected==TWX_CART_BANKED_F8SC_8K,
        "F8SC spelling selects the explicit board");
    char dir[]="/tmp/twx-files-XXXXXX";
    REQUIRE(mkdtemp(dir),"temporary directory");
    char fifo[256]; snprintf(fifo,sizeof fifo,"%s/fifo",dir);
    REQUIRE(mkfifo(fifo,0600)==0,"create FIFO");
    pid_t child=fork(); REQUIRE(child>=0,"fork");
    if (!child) {
        twx_host h;
        bool accepted=twx_host_open(&h,fifo,TWX_CART_UNBANKED_2K);
        if(accepted) twx_host_close(&h);
        _exit(accepted?2:0);
    }
    int status=0; bool finished=false;
    for(unsigned i=0;i<100;++i) {
        if(waitpid(child,&status,WNOHANG)==child) { finished=true; break; }
        struct timespec delay={0,1000000}; nanosleep(&delay,NULL);
    }
    if(!finished) { kill(child,SIGKILL); waitpid(child,&status,0); }
    unlink(fifo); rmdir(dir);
    REQUIRE(finished,"nonregular FIFO admission must refuse promptly without a writer");
    REQUIRE(WIFEXITED(status)&&WEXITSTATUS(status)==0,"FIFO refusal");
    twx_host h;
    REQUIRE(twx_host_open(&h,argv[1],TWX_CART_UNBANKED_2K),"admitted source");
    REQUIRE(twx_host_advance(&h,4096),"source advances");
    real_io=twx_file_defaults();
    REQUIRE(mkdtemp(strcpy(dir,"/tmp/twx-files-XXXXXX")),"extent directory");
    REQUIRE(board_matrix(dir,argv[1],argv[2])==0,"board matrix");
    {
        twx_host f8sc;
        uint8_t image[8192],snapshot[TWX_HOST_STATE_SIZE_MAX+1];
        FILE *source=fopen(argv[2],"rb");
        REQUIRE(source,"open F8SC source");
        REQUIRE(fread(image,1,sizeof image,source)==sizeof image && fgetc(source)==EOF && !fclose(source),"read F8SC source");
        REQUIRE(twx_host_open(&f8sc,argv[2],selected),"open selected F8SC board");
        f8sc.state_directory=dir;
        REQUIRE(twx_host_key(&f8sc,SDL_SCANCODE_F6,true,false,0) && f8sc.state_action==TWX_HOST_STATE_SAVED,"save F8SC state");
        REQUIRE(twx_state_file_read(dir,snapshot,sizeof snapshot,TWX_HOST_STATE_SIZE_MAX,NULL)==TWX_STATE_FILE_OK,"read F8SC state");
        const char *error=twx_test_board_reference(selected,"f8sc-8k",image,sizeof image,snapshot,TWX_HOST_STATE_SIZE_MAX);
        REQUIRE(!error,error ? error : "native reference");
        twx_host_close(&f8sc);
        char state_path[256]; snprintf(state_path,sizeof state_path,"%s/continue.tws",dir);
        REQUIRE(unlink(state_path)==0,"remove F8SC state");
        puts("SDL3_BOARD_TRACER_PASS selected=f8sc-8k wire=5 bytes=692");
    }
    char path[256],link[256]; snprintf(path,sizeof path,"%s/image",dir);
    static uint8_t bytes[40000];
    FILE *source=fopen(argv[1],"rb"); REQUIRE(source,"open source");
    REQUIRE(fread(bytes,1,2048,source)==2048 && !fclose(source),"read fixture");
    size_t board_count=0; const twx_board_row *table=twx_board_table(&board_count);
    REQUIRE(board_count==9 && TWX_ROM_BUFFER==32769,"nine boards and the largest extent plus one");
    for(size_t b=0;b<board_count;++b) {
        twx_cartridge_info info; size_t expected=0;
        REQUIRE(twx_cartridge_get_info(table[b].id,&info)==TWX_OK && !strcmp(info.name,table[b].spelling),"host spelling equals core name");
        REQUIRE(twx_board_extent(table[b].id,&expected) && expected==info.image_size,"extent comes from core information");
        char want[8];
        snprintf(want,sizeof want,"%zu",expected);
        const char *text=twx_rom_message(TWX_ROM_EXTENT,table[b].id);
        REQUIRE(strstr(text,want) && strstr(text,table[b].spelling) && !strstr(text,"twx-files"),"extent text names size and board");
        for(int delta=-1;delta<=1;++delta) {
            size_t n=(size_t)((int)expected+delta);
            REQUIRE(write_file(path,bytes,n),"extent write");
            twx_host probe;
            bool accepted=twx_host_open(&probe,path,table[b].id);
            REQUIRE(accepted==(delta==0),"every board extent expected plus/minus one");
            if(accepted) twx_host_close(&probe);
            else REQUIRE(probe.rom_result==TWX_ROM_EXTENT,"extent category");
        }
        /* Read cap: a file far larger than any board is read at most extent
         * plus one bytes and never past the 32769-byte buffer. */
        REQUIRE(write_file(path,bytes,40000),"oversized write");
        static uint8_t guarded[TWX_ROM_BUFFER+16]; size_t got=0;
        memset(guarded,0xcd,sizeof guarded); total_read=0;
        twx_file_ops counting=real_io; counting.read=counted_read;
        REQUIRE(twx_rom_read(path,table[b].id,guarded,&got,&counting)==TWX_ROM_EXTENT,"oversized file is an extent error");
        REQUIRE(total_read==expected+1 && total_read<=TWX_ROM_BUFFER,"read total is extent plus one");
        for(size_t i=TWX_ROM_BUFFER;i<sizeof guarded;++i) REQUIRE(guarded[i]==0xcd,"no write past the buffer");
        REQUIRE(guarded[expected]==0 && (expected+1==TWX_ROM_BUFFER || guarded[expected+1]==0xcd),"read stops at extent plus one");
    }
    twx_host peer;
    FILE *wrong=fopen(path,"wb"); REQUIRE(wrong,"wrong board file");
    REQUIRE(fwrite(bytes,1,4096,wrong)==4096&&!fclose(wrong),"wrong board extent");
    REQUIRE(!twx_host_replace(&h,path)&&h.rom_result==TWX_ROM_EXTENT&&h.board==TWX_CART_UNBANKED_2K,"same host never infers another board");
    if(geteuid()!=0) {
        REQUIRE(chmod(path,0000)==0,"unreadable permission");
        REQUIRE(!twx_host_replace(&h,path)&&h.rom_result==TWX_ROM_ACCESS,"unreadable local file");
        REQUIRE(chmod(path,0600)==0,"restore temporary permission");
    }
    REQUIRE(twx_host_open(&peer,argv[1],TWX_CART_UNBANKED_2K)&&twx_host_advance(&peer,4096),"peer baseline");
    twx_presentation before=h.presentation;
    h.input.joystick_fire=true; h.debt=123; h.remainder=7;
    const char *bad[]={"/twx-nonexistent-file",dir,path};
    for(unsigned i=0;i<3;++i) {
        REQUIRE(!twx_host_replace(&h,bad[i]),"refuse invalid replacement");
        REQUIRE(h.guest_cc==4096 && h.debt==123 && h.remainder==7 && h.input.joystick_fire &&
            !memcmp(&before,&h.presentation,sizeof before),"refusal preserves host session");
    }
    h.files.read=fail_read;
    REQUIRE(!twx_host_replace(&h,argv[1]) && h.rom_result==TWX_ROM_ACCESS,"read error");
    h.files=real_io; h.files.close=fail_close;
    REQUIRE(!twx_host_replace(&h,argv[1]) && closes==1 && h.rom_result==TWX_ROM_ACCESS,"close error closed once");
    h.files=real_io; h.load=refuse_load;
    REQUIRE(!twx_host_replace(&h,argv[1]) && h.rom_result==TWX_ROM_NATIVE,"native refusal");
    REQUIRE(!memcmp(&before,&h.presentation,sizeof before)&&h.guest_cc==4096&&h.debt==123,"faults retain display time debt");
    h.load=twx_machine_load_cartridge; h.input=(twx_input){0};
    REQUIRE(twx_host_advance(&h,4096)&&twx_host_advance(&peer,4096),"old continuation");
    uint8_t ram[128],other[128];
    REQUIRE(twx_machine_read_riot_ram(h.machine,0,ram,128)==TWX_OK &&
        twx_machine_read_riot_ram(peer.machine,0,other,128)==TWX_OK && !memcmp(ram,other,128),"old RAM matches uninterrupted peer");
    snprintf(fifo,sizeof fifo,"%s/fifo",dir); snprintf(link,sizeof link,"%s/link",dir);
    REQUIRE(mkfifo(fifo,0600)==0 && symlink(fifo,link)==0,"nonregular symlink setup");
    REQUIRE(!twx_host_replace(&h,link)&&!twx_host_replace(&h,"/dev/null"),"nonregular link and device");
    unlink(link); REQUIRE(symlink(argv[1],link)==0,"regular link setup");
    /* Use an absolute fixture path because link resolution is relative to dir. */
    char absolute[4096]; REQUIRE(realpath(argv[1],absolute),"fixture path");
    unlink(link); REQUIRE(symlink(absolute,link)==0,"regular symlink");
    h.presentation.frames=1; h.presentation.pixels[0]=0xff123456; h.presentation.written=99;
    h.files.read=short_read; total_read=0;
    REQUIRE(twx_host_replace(&h,link)&&total_read==2048,"bounded short reads regular symlink");
    REQUIRE(h.board==TWX_CART_UNBANKED_2K && !h.guest_cc && !h.debt && !h.remainder &&
        !h.native_boundaries && !h.presentation.boundaries && !h.presentation.written &&
        h.presentation.frames==1 && h.presentation.pixels[0]==0xff123456 && !h.audio_pcm_count,"fresh boot retained complete front");
    twx_host fresh;
    REQUIRE(twx_host_open(&fresh,argv[1],TWX_CART_UNBANKED_2K),"fresh peer");
    for(unsigned i=0;i<20;++i) REQUIRE(twx_host_advance(&h,4096)&&twx_host_advance(&fresh,4096),"replacement new epoch advances");
    REQUIRE(twx_machine_read_riot_ram(h.machine,0,ram,128)==TWX_OK &&
        twx_machine_read_riot_ram(fresh.machine,0,other,128)==TWX_OK && !memcmp(ram,other,128),"replacement fresh RAM");
    /* Cross-board replacement: an F8 session refuses other boards' extents
     * with fixed text, before any native load, and keeps its board. */
    {
        twx_host f8; static uint8_t image[8192];
        FILE *g=fopen(argv[2],"rb"); REQUIRE(g,"open F8 image");
        REQUIRE(fread(image,1,8192,g)==8192 && fgetc(g)==EOF && !fclose(g),"read F8 image");
        REQUIRE(twx_host_open(&f8,argv[2],TWX_CART_BANKED_F8_8K),"F8 session");
        for(unsigned i=0;i<4;++i) REQUIRE(twx_host_advance(&f8,4096),"F8 advances");
        twx_presentation kept=f8.presentation;
        f8.input.joystick_fire=true; f8.debt=321; f8.remainder=9; f8.load=counting_load; loads=0;
        const size_t other[]={4096,16384,2048,32768,8191,8193};
        for(unsigned i=0;i<6;++i) {
            REQUIRE(write_file(path,bytes,other[i]),"cross-board file");
            REQUIRE(!twx_host_replace(&f8,path)&&f8.rom_result==TWX_ROM_EXTENT&&f8.board==TWX_CART_BANKED_F8_8K,"cross-board refused as extent");
            const char *text=twx_rom_message(f8.rom_result,f8.board);
            REQUIRE(!strcmp(text,"ROM must be exactly 8192 bytes for --board f8-8k")&&!strstr(text,dir)&&!strstr(text,"image"),"fixed text without a path");
            REQUIRE(loads==0&&f8.guest_cc==16384&&f8.debt==321&&f8.remainder==9&&f8.input.joystick_fire&&
                !memcmp(&kept,&f8.presentation,sizeof kept),"cross-board refusal leaves session untouched");
        }
        REQUIRE(write_file(path,image,8192),"same-board file");
        REQUIRE(twx_host_replace(&f8,path)&&loads==1&&f8.board==TWX_CART_BANKED_F8_8K&&!f8.guest_cc&&!f8.debt,"same-board replacement is a fresh boot");
        twx_host_close(&f8);
    }
    twx_host_close(&fresh); twx_host_close(&peer);
    unlink(link); unlink(fifo); unlink(path); rmdir(dir);
    twx_host_close(&h);
    puts("SDL3_FILES_PASS: opened regular files bounded refusal");
    return 0;
}
