#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "state_file.h"
#include <SDL3/SDL_filesystem.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
#include <unistd.h>

static int state_open(const char *path)
{
#if defined(O_NOFOLLOW)
    return open(path,O_RDONLY|O_NONBLOCK|O_NOCTTY|O_NOFOLLOW);
#else
    (void)path;
    errno=EINVAL;
    return -1;
#endif
}
static bool state_regular(int fd)
{ struct stat st; return fstat(fd,&st)==0 && S_ISREG(st.st_mode); }
static ptrdiff_t state_read(int fd,void *bytes,size_t size)
{ return (ptrdiff_t)read(fd,bytes,size); }
static int state_close(int fd) { return close(fd); }
static int state_create_stage(char *path) { return mkstemp(path); }
static ptrdiff_t state_write(int fd,const void *bytes,size_t size)
{ return (ptrdiff_t)write(fd,bytes,size); }
static bool state_replace(const char *from,const char *to)
{ return SDL_RenamePath(from,to); }
static int state_remove(const char *path) { return unlink(path); }
static const twx_state_file_ops production={
    state_open,state_regular,state_read,state_close,state_create_stage,
    state_write,state_replace,state_remove
};
#else
static const twx_state_file_ops production={0};
#endif

twx_state_file_ops twx_state_file_defaults(void) { return production; }

static char *state_path(const char *directory,const char *leaf);
twx_state_file_result twx_state_file_read(const char *directory,uint8_t *bytes,
                                          size_t capacity,size_t expected,
                                          const twx_state_file_ops *provided)
{
    if(!bytes || expected==SIZE_MAX || capacity<expected+1)
        return TWX_STATE_FILE_REFUSED;
    size_t actual=0;
    twx_state_file_result result=twx_state_file_read_bounded(
        directory,bytes,expected+1,&actual,provided);
    if(result!=TWX_STATE_FILE_OK) return result;
    return actual==expected?TWX_STATE_FILE_OK:TWX_STATE_FILE_REFUSED;
}

twx_state_file_result twx_state_file_read_bounded(
    const char *directory,uint8_t *bytes,size_t capacity,size_t *out_size,
    const twx_state_file_ops *provided)
{
    const twx_state_file_ops *ops=provided?provided:&production;
    if(out_size) *out_size=0;
    if(!ops->open || !ops->regular || !ops->read || !ops->close || !bytes ||
       !out_size || capacity<2) return TWX_STATE_FILE_REFUSED;
    char *path=state_path(directory,"continue.tws");
    if(!path) return TWX_STATE_FILE_REFUSED;
    errno=0;
    int fd=ops->open(path);
    int open_error=errno;
    free(path);
    if(fd<0) return open_error==ENOENT?TWX_STATE_FILE_MISSING:TWX_STATE_FILE_REFUSED;

    twx_state_file_result result=TWX_STATE_FILE_REFUSED;
    if(ops->regular(fd)) {
        size_t used=0;
        bool eof=false,valid=true;
        while(used<capacity) {
            size_t remaining=capacity-used;
            ptrdiff_t got=ops->read(fd,bytes+used,remaining);
            if(got<0 || (size_t)got>remaining) { valid=false; break; }
            if(!got) { eof=true; break; }
            used+=(size_t)got;
        }
        if(valid && eof && used>0) {
            *out_size=used;
            result=TWX_STATE_FILE_OK;
        }
    }
    if(ops->close(fd)!=0) {
        *out_size=0;
        result=TWX_STATE_FILE_REFUSED;
    }
    return result;
}

static bool ops_complete(const twx_state_file_ops *ops)
{
    return ops && ops->open && ops->regular && ops->read && ops->close &&
        ops->create_stage && ops->write && ops->replace && ops->remove;
}

static char *state_path(const char *directory,const char *leaf)
{
    if(!directory || !*directory || !leaf || !*leaf) return NULL;
    size_t d=strlen(directory),l=strlen(leaf);
    size_t separator=directory[d-1]=='/'?0:1;
    if(l>SIZE_MAX-separator-1) return NULL;
    size_t tail=l+separator+1;
    if(d>SIZE_MAX-tail) return NULL;
    size_t capacity=d+tail;
    char *path=malloc(capacity);
    if(!path) return NULL;
    int n=snprintf(path,capacity,"%s%s%s",directory,separator?"/":"",leaf);
    if(n<0 || (size_t)n>=capacity) { free(path); return NULL; }
    return path;
}

bool twx_state_file_write(const char *directory,const uint8_t *bytes,size_t size,
                          const twx_state_file_ops *provided)
{
    const twx_state_file_ops *ops=provided?provided:&production;
    if(!ops_complete(ops) || !bytes || !size) return false;
    char *destination=state_path(directory,"continue.tws");
    char *stage=state_path(directory,"continue.tws.tmp.XXXXXX");
    if(!destination || !stage) { free(destination); free(stage); return false; }

    bool ok=false,stage_exists=false;
    int fd=ops->create_stage(stage);
    if(fd<0) goto done;
    stage_exists=true;
    size_t offset=0;
    while(offset<size) {
        ptrdiff_t count=ops->write(fd,bytes+offset,size-offset);
        if(count<=0 || (size_t)count>size-offset) goto done;
        offset+=(size_t)count;
    }
    {
        int close_result=ops->close(fd);
        fd=-1;
        if(close_result!=0) goto done;
    }
    if(!ops->replace(stage,destination)) goto done;
    stage_exists=false;
    ok=true;
done:
    if(fd>=0) (void)ops->close(fd);
    if(stage_exists) (void)ops->remove(stage);
    free(stage);
    free(destination);
    return ok;
}
