#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "state_file.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../portable_stat.h"

static char state_dir[4096],slot_path[8192],target_path[8192];
static twx_state_file_ops real_ops,observed_ops;
static size_t read_bytes,write_calls,open_calls;
static int close_calls,fail_read,fail_close,write_mode;
static unsigned failures,tap_index;
static char stage_names[2][8192];
static unsigned stage_count;
static bool nested_complete,outer_complete,stage_overflow;
static const uint8_t old_state[]={0x10,0x21,0x32,0x43};
static const uint8_t new_state[]={0xa0,0xb1,0xc2,0xd3};

static void clear_stages(void)
{
    DIR *dir=opendir(state_dir); if(!dir) return;
    struct dirent *entry;
    while((entry=readdir(dir))) {
        static const char prefix[]="continue.tws.tmp.";
        if(!strncmp(entry->d_name,prefix,sizeof prefix-1)) {
            char path[8192];
            int n=snprintf(path,sizeof path,"%s/%s",state_dir,entry->d_name);
            if(n>0 && (size_t)n<sizeof path) (void)unlink(path);
        }
    }
    (void)closedir(dir);
}
static void clear_slot(void)
{
    struct stat st;
    if(twx_stat_nofollow(slot_path,&st)==0) {
        if(S_ISDIR(st.st_mode)) (void)rmdir(slot_path);
        else (void)unlink(slot_path);
    }
    (void)unlink(target_path);
    clear_stages();
}
static void cleanup_dir(void)
{
    if(!*state_dir) return;
    clear_slot();
    (void)rmdir(state_dir);
}
static bool setup_dir(void)
{
    const char *tmp=getenv("TMPDIR");
    if(!tmp || !*tmp) tmp="/tmp";
    int n=snprintf(state_dir,sizeof state_dir,"%s/twx-phase13-state-files-XXXXXX",tmp);
    if(n<0 || (size_t)n>=sizeof state_dir || !mkdtemp(state_dir)) {
        state_dir[0]=0; return false;
    }
    n=snprintf(slot_path,sizeof slot_path,"%s/continue.tws",state_dir);
    if(n<0 || (size_t)n>=sizeof slot_path) { cleanup_dir(); return false; }
    n=snprintf(target_path,sizeof target_path,"%s/target",state_dir);
    if(n<0 || (size_t)n>=sizeof target_path || atexit(cleanup_dir)!=0) {
        cleanup_dir(); return false;
    }
    return true;
}
static bool put_file(const char *path,const uint8_t *bytes,size_t size)
{
    FILE *f=fopen(path,"wb"); if(!f) return false;
    bool ok=fwrite(bytes,1,size,f)==size;
    return fclose(f)==0 && ok;
}
static bool slot_equals(const uint8_t *expected,size_t size)
{
    uint8_t bytes[64];
    if(size>sizeof bytes) return false;
    FILE *f=fopen(slot_path,"rb"); if(!f) return false;
    size_t got=fread(bytes,1,sizeof bytes,f);
    int extra=fgetc(f);
    bool ok=!ferror(f) && got==size && extra==EOF && !memcmp(bytes,expected,size);
    return fclose(f)==0 && ok;
}
static size_t remaining_stages(void)
{
    size_t count=0; DIR *dir=opendir(state_dir); if(!dir) return SIZE_MAX;
    struct dirent *entry; static const char prefix[]="continue.tws.tmp.";
    while((entry=readdir(dir)))
        if(!strncmp(entry->d_name,prefix,sizeof prefix-1)) ++count;
    if(closedir(dir)!=0) return SIZE_MAX;
    return count;
}
static void monitor_reset(void)
{ read_bytes=write_calls=open_calls=0; close_calls=fail_read=fail_close=write_mode=0; }
static int monitored_open(const char *path)
{ ++open_calls; return real_ops.open(path); }
static ptrdiff_t monitored_read(int fd,void *bytes,size_t size)
{
    if(fail_read) return -1;
    ptrdiff_t got=real_ops.read(fd,bytes,size);
    if(got>0) read_bytes+=(size_t)got;
    return got;
}
static int monitored_close(int fd)
{
    ++close_calls;
    int result=real_ops.close(fd);
    return fail_close?-1:result;
}
static ptrdiff_t monitored_write(int fd,const void *bytes,size_t size)
{
    ++write_calls;
    if(write_mode==2) return 0;
    if(write_mode==1 && write_calls>1) return -1;
    size_t amount=size>2?2:size;
    return real_ops.write(fd,bytes,amount);
}
static bool failed_replace(const char *from,const char *to)
{ (void)from; (void)to; return false; }
static void prepare_monitors(void)
{
    observed_ops=real_ops;
    observed_ops.open=monitored_open;
    observed_ops.read=monitored_read;
    observed_ops.close=monitored_close;
}
static bool read_exact(void)
{
    clear_slot(); if(!put_file(slot_path,old_state,sizeof old_state)) return false;
    char trailing[4096];
    int n=snprintf(trailing,sizeof trailing,"%s/",state_dir);
    if(n<0 || (size_t)n>=sizeof trailing) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(trailing,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_OK && !memcmp(bytes,old_state,sizeof old_state) &&
        read_bytes==sizeof old_state && open_calls==1 && close_calls==1;
}
static bool read_bounded_extent(void)
{
    clear_slot(); if(!put_file(slot_path,new_state,sizeof new_state)) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof new_state+1];
    size_t actual=SIZE_MAX;
    twx_state_file_result result=twx_state_file_read_bounded(
        state_dir,bytes,sizeof bytes,&actual,&observed_ops);
    return result==TWX_STATE_FILE_OK && actual==sizeof new_state &&
        !memcmp(bytes,new_state,sizeof new_state) && read_bytes==sizeof new_state &&
        open_calls==1 && close_calls==1;
}
static bool read_bounded_overlong(void)
{
    static const uint8_t oversized[]={0,1,2,3,4,5,6,7,8};
    clear_slot(); if(!put_file(slot_path,oversized,sizeof oversized)) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof new_state+1];
    size_t actual=SIZE_MAX;
    twx_state_file_result result=twx_state_file_read_bounded(
        state_dir,bytes,sizeof bytes,&actual,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && actual==0 &&
        read_bytes==sizeof bytes && open_calls==1 && close_calls==1;
}
static bool read_short(void)
{
    clear_slot(); if(!put_file(slot_path,old_state,sizeof old_state-1)) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && read_bytes==sizeof old_state-1 && close_calls==1;
}
static bool read_overlong_bounded(void)
{
    static const uint8_t oversized[]={0,1,2,3,4,5,6,7,8};
    clear_slot(); if(!put_file(slot_path,oversized,sizeof oversized)) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && read_bytes==sizeof old_state+1 && close_calls==1;
}
static bool read_missing(void)
{
    clear_slot(); monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_MISSING && open_calls==1 && close_calls==0;
}
static bool read_capacity_refused(void)
{
    clear_slot(); if(!put_file(slot_path,old_state,sizeof old_state)) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && open_calls==0;
}
static bool read_directory_refused(void)
{
    clear_slot(); if(mkdir(slot_path,0700)!=0) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && open_calls==1 && close_calls==1;
}
static bool read_fifo_refused(void)
{
    clear_slot(); if(mkfifo(slot_path,0600)!=0) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && open_calls==1 && close_calls==1;
}
static bool read_symlink_refused(void)
{
    clear_slot();
    if(!put_file(target_path,old_state,sizeof old_state) || symlink(target_path,slot_path)!=0) return false;
    monitor_reset(); prepare_monitors(); uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && open_calls==1 && close_calls==0;
}
static bool read_error_refused(void)
{
    clear_slot(); if(!put_file(slot_path,old_state,sizeof old_state)) return false;
    monitor_reset(); prepare_monitors(); fail_read=1; uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && open_calls==1 && close_calls==1;
}
static bool read_close_error_refused(void)
{
    clear_slot(); if(!put_file(slot_path,old_state,sizeof old_state)) return false;
    monitor_reset(); prepare_monitors(); fail_close=1; uint8_t bytes[sizeof old_state+1];
    twx_state_file_result result=twx_state_file_read(state_dir,bytes,sizeof bytes,sizeof old_state,&observed_ops);
    return result==TWX_STATE_FILE_REFUSED && open_calls==1 && close_calls==1;
}
static bool write_short_completes(void)
{
    char trailing[4096];
    int n=snprintf(trailing,sizeof trailing,"%s/",state_dir);
    if(n<0 || (size_t)n>=sizeof trailing) return false;
    clear_slot(); if(!twx_state_file_write(trailing,old_state,sizeof old_state,&real_ops)) return false;
    monitor_reset(); observed_ops=real_ops; observed_ops.write=monitored_write;
    bool result=twx_state_file_write(trailing,new_state,sizeof new_state,&observed_ops);
    return result && write_calls==2 && slot_equals(new_state,sizeof new_state) && remaining_stages()==0;
}
enum fail_kind { FAIL_PARTIAL,FAIL_ZERO,FAIL_CLOSE,FAIL_REPLACE };
static bool failed_write_preserves(enum fail_kind kind)
{
    clear_slot(); if(!twx_state_file_write(state_dir,old_state,sizeof old_state,&real_ops)) return false;
    monitor_reset(); observed_ops=real_ops; observed_ops.close=monitored_close;
    if(kind==FAIL_PARTIAL) { observed_ops.write=monitored_write; write_mode=1; }
    if(kind==FAIL_ZERO) { observed_ops.write=monitored_write; write_mode=2; }
    if(kind==FAIL_CLOSE) { observed_ops.close=monitored_close; fail_close=1; }
    if(kind==FAIL_REPLACE) observed_ops.replace=failed_replace;
    bool result=twx_state_file_write(state_dir,new_state,sizeof new_state,&observed_ops);
    return !result && slot_equals(old_state,sizeof old_state) && remaining_stages()==0 && close_calls==1;
}
static int capture_stage(char *path)
{
    int fd=real_ops.create_stage(path);
    if(fd>=0) {
        if(stage_count>=2) stage_overflow=true;
        else {
            int n=snprintf(stage_names[stage_count],sizeof stage_names[stage_count],"%s",path);
            if(n<0 || (size_t)n>=sizeof stage_names[stage_count]) stage_overflow=true;
            else ++stage_count;
        }
    }
    return fd;
}
static bool nested_replace(const char *from,const char *to)
{
    bool ok=real_ops.replace(from,to);
    nested_complete=ok && slot_equals(new_state,sizeof new_state);
    return ok;
}
static bool interleaved_replace(const char *from,const char *to)
{
    twx_state_file_ops nested=real_ops;
    nested.create_stage=capture_stage;
    nested.replace=nested_replace;
    bool nested_ok=twx_state_file_write(state_dir,new_state,sizeof new_state,&nested);
    if(!nested_ok || !nested_complete || !slot_equals(new_state,sizeof new_state)) return false;
    bool ok=real_ops.replace(from,to);
    outer_complete=ok && slot_equals(old_state,sizeof old_state);
    return ok;
}
static bool interleaved_writes_complete(void)
{
    static const uint8_t initial[]={0x01,0x23,0x45,0x67};
    clear_slot();
    if(!put_file(slot_path,initial,sizeof initial)) return false;
    stage_count=0; nested_complete=outer_complete=stage_overflow=false;
    stage_names[0][0]=stage_names[1][0]=0;
    twx_state_file_ops outer=real_ops;
    outer.create_stage=capture_stage;
    outer.replace=interleaved_replace;
    bool ok=twx_state_file_write(state_dir,old_state,sizeof old_state,&outer);
    return ok && nested_complete && outer_complete && !stage_overflow && stage_count==2 &&
        strcmp(stage_names[0],stage_names[1])!=0 && slot_equals(old_state,sizeof old_state) &&
        remaining_stages()==0;
}
static bool finish_cleanup(void)
{
    cleanup_dir();
    bool gone=access(state_dir,F_OK)!=0;
    state_dir[0]=slot_path[0]=target_path[0]=0;
    return gone;
}
#define TAP_TEST(name,expr) do { bool pass=(expr); ++tap_index; printf("%s %u - %s\n",pass?"ok":"not ok",tap_index,name); if(!pass) ++failures; } while(0)
int main(void)
{
    if(!setup_dir()) { fputs("TAP setup failed: no task TMPDIR\n",stderr); return 2; }
    real_ops=twx_state_file_defaults();
    puts("TAP version 13"); puts("1..19");
    TAP_TEST("reads exact extent from a regular file and closes once",read_exact());
    TAP_TEST("reads a bounded variable extent and reports its size",read_bounded_extent());
    TAP_TEST("refuses a variable extent beyond the sentinel bound",read_bounded_overlong());
    TAP_TEST("refuses short extent and closes once",read_short());
    TAP_TEST("bounds oversized reads to expected extent plus one",read_overlong_bounded());
    TAP_TEST("distinguishes an absent slot",read_missing());
    TAP_TEST("refuses capacity without the sentinel before opening",read_capacity_refused());
    TAP_TEST("refuses a directory and closes the opened descriptor",read_directory_refused());
    TAP_TEST("refuses a FIFO without blocking and closes it",read_fifo_refused());
    TAP_TEST("refuses a final symlink",read_symlink_refused());
    TAP_TEST("refuses read errors and closes once",read_error_refused());
    TAP_TEST("refuses a close error",read_close_error_refused());
    TAP_TEST("completes positive short writes",write_short_completes());
    TAP_TEST("preserves old bytes after partial write failure",failed_write_preserves(FAIL_PARTIAL));
    TAP_TEST("preserves old bytes after zero write progress",failed_write_preserves(FAIL_ZERO));
    TAP_TEST("preserves old bytes after reported close failure",failed_write_preserves(FAIL_CLOSE));
    TAP_TEST("preserves old bytes after replacement failure",failed_write_preserves(FAIL_REPLACE));
    TAP_TEST("interleaves saves on distinct stages with complete rename order",interleaved_writes_complete());
    TAP_TEST("removes the isolated test directory after success",finish_cleanup());
    if(failures) return 1;
    puts("SDL3_STATE_FILES_PASS: bounded admission and transactional write failures");
    puts("SDL3_STATE_FILE_REPLACEMENT_PASS: interleaved stages publish complete snapshots");
    return 0;
}
