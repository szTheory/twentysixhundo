#ifndef TWX_HOST_STATE_FILE_H
#define TWX_HOST_STATE_FILE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum twx_state_file_result {
    TWX_STATE_FILE_OK,
    TWX_STATE_FILE_MISSING,
    TWX_STATE_FILE_REFUSED
} twx_state_file_result;

/* One-call, host-private seam. Open owns the returned descriptor until the
 * matching close; create_stage writes its unique path back into its argument. */
typedef struct twx_state_file_ops {
    int (*open)(const char *);
    bool (*regular)(int);
    ptrdiff_t (*read)(int,void *,size_t);
    int (*close)(int);
    int (*create_stage)(char *);
    ptrdiff_t (*write)(int,const void *,size_t);
    bool (*replace)(const char *,const char *);
    int (*remove)(const char *);
} twx_state_file_ops;

twx_state_file_ops twx_state_file_defaults(void);
twx_state_file_result twx_state_file_read(const char *directory,uint8_t *bytes,
                                          size_t capacity,size_t expected,
                                          const twx_state_file_ops *ops);
/* Reads one complete regular file up to capacity - 1 bytes and reports its
 * actual extent. The extra byte distinguishes an oversized file from EOF. */
twx_state_file_result twx_state_file_read_bounded(
    const char *directory,uint8_t *bytes,size_t capacity,size_t *out_size,
    const twx_state_file_ops *ops);
bool twx_state_file_write(const char *directory,const uint8_t *bytes,size_t size,
                          const twx_state_file_ops *ops);
#endif
