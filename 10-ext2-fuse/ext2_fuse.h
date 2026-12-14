#pragma once

#include "fuse.h"

typedef struct {
    struct ext2_fs *fs;
} fuse_ctx;

int fused_read(const char *path, char *buf, size_t size, off_t offset, struct fuse_file_info *fi);

int fused_readdir(const char *path, void *buf, fuse_fill_dir_t filler,
			 off_t offset, struct fuse_file_info *fi,
			 enum fuse_readdir_flags flags);

int fused_getattr(const char *path, struct stat *stbuf, struct fuse_file_info *fi);

int fused_open(const char *filename, struct fuse_file_info *fi);
int fused_release(const char *path, struct fuse_file_info *fi);
