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

int fused_mknod(const char *path, mode_t mode, dev_t dev);
int fused_mkdir(const char *path, mode_t mode);
int fused_unlink(const char *path);
int fused_rmdir(const char *path);
int fused_symlink(const char *target, const char *path);
int fused_rename(const char *oldpath, const char *newpath, unsigned int flags);
int fused_link(const char *oldpath, const char *newpath);
int fused_chmod(const char *path, mode_t mode, struct fuse_file_info *fi);
int fused_chown(const char *path, uid_t uid, gid_t gid,
		struct fuse_file_info *fi);
int fused_truncate(const char *path, off_t size, struct fuse_file_info *fi);
int fused_write(const char *path, const char *buf, size_t size, off_t offset,
		struct fuse_file_info *fi);
int fused_create(const char *path, mode_t mode, struct fuse_file_info *fi);
int fused_utimens(const char *path, const struct timespec tv[2],
		  struct fuse_file_info *fi);
int fused_setxattr(const char *path, const char *name, const char *value,
		   size_t size, int flags);
int fused_removexattr(const char *path, const char *name);
int fused_write_buf(const char *path, struct fuse_bufvec *buf, off_t offset,
		    struct fuse_file_info *fi);
int fused_fallocate(const char *path, int mode, off_t offset, off_t length,
		    struct fuse_file_info *fi);
ssize_t fused_copy_file_range(const char *path_in,
			      struct fuse_file_info *fi_in, off_t offset_in,
			      const char *path_out,
			      struct fuse_file_info *fi_out, off_t offset_out,
			      size_t size, int flags);
