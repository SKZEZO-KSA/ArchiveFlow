/* Host-only ABI declarations for libarchive 3.x in this build environment.
 * PS3 / normal developer builds include upstream archive.h instead.
 * No third-party implementation is vendored here. */
#ifndef AF_ARCHIVE_API_H
#define AF_ARCHIVE_API_H
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
struct archive; struct archive_entry;
#define ARCHIVE_OK 0
#define ARCHIVE_EOF 1
#define ARCHIVE_FATAL (-30)
#define AE_IFREG 0100000
#define AE_IFDIR 0040000
struct archive *archive_read_new(void),*archive_write_new(void);
int archive_read_support_filter_none(struct archive*),archive_read_support_filter_gzip(struct archive*),archive_read_support_filter_bzip2(struct archive*),archive_read_support_filter_xz(struct archive*),archive_read_support_filter_lzma(struct archive*),archive_read_support_filter_compress(struct archive*),archive_read_support_filter_all(struct archive*),archive_read_support_format_all(struct archive*);
int archive_read_set_seek_callback(struct archive*,int64_t(*)(struct archive*,void*,int64_t,int));
int archive_entry_size_is_set(struct archive_entry*);
int archive_read_support_format_zip_streamable(struct archive*);
int archive_read_open2(struct archive*,void*,int(*)(struct archive*,void*),ssize_t(*)(struct archive*,void*,const void**),int64_t(*)(struct archive*,void*,int64_t),int(*)(struct archive*,void*));
int archive_read_open(struct archive*,void*,int(*)(struct archive*,void*),ssize_t(*)(struct archive*,void*,const void**),int(*)(struct archive*,void*));
int archive_read_next_header(struct archive*,struct archive_entry**),archive_read_data_skip(struct archive*),archive_read_free(struct archive*);
ssize_t archive_read_data(struct archive*,void*,size_t);
const char *archive_error_string(struct archive*);
const char *archive_entry_pathname(struct archive_entry*),*archive_entry_symlink(struct archive_entry*),*archive_entry_hardlink(struct archive_entry*);
int64_t archive_entry_size(struct archive_entry*);
unsigned int archive_entry_filetype(struct archive_entry*);
struct archive_entry *archive_entry_new(void);
void archive_entry_free(struct archive_entry*),archive_entry_set_pathname(struct archive_entry*,const char*),archive_entry_set_size(struct archive_entry*,int64_t),archive_entry_set_filetype(struct archive_entry*,unsigned int),archive_entry_set_perm(struct archive_entry*,int);
int archive_write_set_format_zip(struct archive*),archive_write_set_format_7zip(struct archive*),archive_write_set_format_pax_restricted(struct archive*),archive_write_add_filter_gzip(struct archive*),archive_write_add_filter_bzip2(struct archive*),archive_write_add_filter_xz(struct archive*);
int archive_write_set_options(struct archive*,const char*);
int archive_write_open(struct archive*,void*,int(*)(struct archive*,void*),ssize_t(*)(struct archive*,void*,const void*,size_t),int(*)(struct archive*,void*));
int archive_write_header(struct archive*,struct archive_entry*),archive_write_close(struct archive*),archive_write_free(struct archive*);
ssize_t archive_write_data(struct archive*,const void*,size_t);
#endif
