#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "host.h"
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
int main(int argc, char **argv)
{
    REQUIRE(argc == 3,"fixture arguments");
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
    char path[256],link[256]; snprintf(path,sizeof path,"%s/image",dir);
    static uint8_t bytes[40000];
    FILE *source=fopen(argv[1],"rb"); REQUIRE(source,"open source");
    REQUIRE(fread(bytes,1,2048,source)==2048 && !fclose(source),"read fixture");
    size_t board_count=0; const twx_board_row *table=twx_board_table(&board_count);
    REQUIRE(board_count==5 && TWX_ROM_BUFFER==32769,"five boards and the largest extent plus one");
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
        h.presentation.frames==1 && h.presentation.pixels[0]==0xff123456 && !h.presentation.pcm_count,"fresh boot retained complete front");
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
