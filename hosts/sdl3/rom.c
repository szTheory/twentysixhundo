#define _POSIX_C_SOURCE 200809L
#include "rom.h"
#include <stdio.h>
#include <string.h>
#define TWX_BOARD_MESSAGE "Unsupported board; choose unbanked-4k, unbanked-2k, f8-8k, f6-16k, f4-32k, f8sc-8k, f6sc-16k, f4sc-32k or e0-8k"
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
static int open_local(const char *p) { return open(p,O_RDONLY|O_NONBLOCK|O_NOCTTY); }
static bool regular(int fd) { struct stat s; return fstat(fd,&s)==0 && S_ISREG(s.st_mode); }
static ptrdiff_t read_local(int fd,void *p,size_t n)
{
    /* No retry loop: an interrupted/failed read refuses without changing the
     * session. Short successful reads are accumulated up to extent+one. */
    return (ptrdiff_t)read(fd,p,n);
}
twx_file_ops twx_file_defaults(void)
{ return (twx_file_ops){open_local,regular,read_local,close}; }
#else
/* No unsafe stdio fallback on unqualified platforms. */
twx_file_ops twx_file_defaults(void) { return (twx_file_ops){0}; }
#endif
static const twx_board_row boards[]={
    {"unbanked-4k",TWX_CART_UNBANKED_4K},{"unbanked-2k",TWX_CART_UNBANKED_2K},
    {"f8-8k",TWX_CART_BANKED_F8_8K},{"f6-16k",TWX_CART_BANKED_F6_16K},{"f4-32k",TWX_CART_BANKED_F4_32K},
    {"f8sc-8k",TWX_CART_BANKED_F8SC_8K},{"f6sc-16k",TWX_CART_BANKED_F6SC_16K},
    {"f4sc-32k",TWX_CART_BANKED_F4SC_32K},{"e0-8k",TWX_CART_BANKED_E0_8K}};
#define BOARDS (sizeof boards/sizeof *boards)
const twx_board_row *twx_board_table(size_t *count) { if(count) *count=BOARDS; return boards; }
bool twx_board_parse(const char *spelling,twx_cartridge_id *id)
{
    if(!spelling) return false;
    for(size_t i=0;i<BOARDS;++i) if(!strcmp(spelling,boards[i].spelling)) { *id=boards[i].id; return true; }
    return false;
}
static const twx_board_row *row_of(twx_cartridge_id id)
{
    for(size_t i=0;i<BOARDS;++i) if(boards[i].id==id) return boards+i;
    return NULL;
}
bool twx_board_extent(twx_cartridge_id id,size_t *extent)
{
    twx_cartridge_info info;
    if(!row_of(id) || twx_cartridge_get_info(id,&info)!=TWX_OK || info.image_size>=TWX_ROM_BUFFER) return false;
    *extent=info.image_size; return true;
}
twx_rom_result twx_rom_read(const char *path,twx_cartridge_id board,uint8_t bytes[TWX_ROM_BUFFER],size_t *size,const twx_file_ops *ops)
{
    size_t expected;
    if(!twx_board_extent(board,&expected)) return TWX_ROM_BOARD;
    if(!path || !*path || !ops || !ops->open || !ops->regular || !ops->read || !ops->close) return TWX_ROM_ACCESS;
    int fd=ops->open(path);
    if(fd<0) return TWX_ROM_ACCESS;
    twx_rom_result result=TWX_ROM_ACCESS;
    size_t n=0;
    if(ops->regular(fd)) {
        result=TWX_ROM_OK;
        while(n<expected+1) {
            ptrdiff_t got=ops->read(fd,bytes+n,expected+1-n);
            if(got<0 || (size_t)got>expected+1-n) { result=TWX_ROM_ACCESS; break; }
            if(!got) break;
            n+=(size_t)got;
        }
        if(result==TWX_ROM_OK && n!=expected) result=TWX_ROM_EXTENT;
    }
    if(ops->close(fd)!=0) result=TWX_ROM_ACCESS;
    if(result==TWX_ROM_OK) *size=n;
    return result;
}
const char *twx_rom_message(twx_rom_result r,twx_cartridge_id board)
{
    switch(r) {
    case TWX_ROM_BOARD: return TWX_BOARD_MESSAGE;
    case TWX_ROM_EXTENT: {
        /* Lazy message cache: filled on first use; single-threaded by design (host main thread only). */
        static char text[BOARDS][80];
        const twx_board_row *row=row_of(board); size_t extent;
        if(!row || !twx_board_extent(board,&extent)) return TWX_BOARD_MESSAGE;
        char *t=text[row-boards];
        if(!*t) snprintf(t,sizeof text[0],"ROM must be exactly %zu bytes for --board %s",extent,row->spelling);
        return t;
    }
    case TWX_ROM_NATIVE: return "Native cartridge load refused";
    default: return "ROM could not be read as a regular file. Choose a readable local ROM file.";
    }
}
