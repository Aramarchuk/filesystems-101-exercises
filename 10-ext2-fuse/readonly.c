#include "ext2_fuse.h"

#include <errno.h>

int fused_mknod(const char *path, mode_t mode, dev_t dev)
{
    (void)path;
    (void)mode;
    (void)dev;
    return -EROFS;
}

int fused_mkdir(const char *path, mode_t mode)
{
    (void)path;
    (void)mode;
    return -EROFS;
}

int fused_unlink(const char *path)
{
    (void)path;
    return -EROFS;
}

int fused_rmdir(const char *path)
{
    (void)path;
    return -EROFS;
}

int fused_symlink(const char *target, const char *path)
{
    (void)target;
    (void)path;
    return -EROFS;
}

int fused_rename(const char *oldpath, const char *newpath, unsigned int flags)
{
    (void)oldpath;
    (void)newpath;
    (void)flags;
    return -EROFS;
}

int fused_link(const char *oldpath, const char *newpath)
{
    (void)oldpath;
    (void)newpath;
    return -EROFS;
}

int fused_chmod(const char *path, mode_t mode, struct fuse_file_info *fi)
{
    (void)path;
    (void)mode;
    (void)fi;
    return -EROFS;
}

int fused_chown(const char *path, uid_t uid, gid_t gid, struct fuse_file_info *fi)
{
    (void)path;
    (void)uid;
    (void)gid;
    (void)fi;
    return -EROFS;
}

int fused_truncate(const char *path, off_t size, struct fuse_file_info *fi)
{
    (void)path;
    (void)size;
    (void)fi;
    return -EROFS;
}

int fused_write(const char *path,
                const char *buf,
                size_t size,
                off_t offset,
                struct fuse_file_info *fi)
{
    (void)path;
    (void)buf;
    (void)size;
    (void)offset;
    (void)fi;
    return -EROFS;
}

int fused_create(const char *path, mode_t mode, struct fuse_file_info *fi)
{
    (void)path;
    (void)mode;
    (void)fi;
    return -EROFS;
}

int fused_utimens(const char *path,
                  const struct timespec tv[2],
                  struct fuse_file_info *fi)
{
    (void)path;
    (void)tv;
    (void)fi;
    return -EROFS;
}

int fused_setxattr(
    const char *path, const char *name, const char *value, size_t size, int flags)
{
    (void)path;
    (void)name;
    (void)value;
    (void)size;
    (void)flags;
    return -EROFS;
}

int fused_removexattr(const char *path, const char *name)
{
    (void)path;
    (void)name;
    return -EROFS;
}

int fused_write_buf(const char *path,
                    struct fuse_bufvec *buf,
                    off_t offset,
                    struct fuse_file_info *fi)
{
    (void)path;
    (void)buf;
    (void)offset;
    (void)fi;
    return -EROFS;
}

int fused_fallocate(
    const char *path, int mode, off_t offset, off_t length, struct fuse_file_info *fi)
{
    (void)path;
    (void)mode;
    (void)offset;
    (void)length;
    (void)fi;
    return -EROFS;
}

ssize_t fused_copy_file_range(const char *path_in,
                              struct fuse_file_info *fi_in,
                              off_t offset_in,
                              const char *path_out,
                              struct fuse_file_info *fi_out,
                              off_t offset_out,
                              size_t size,
                              int flags)
{
    (void)path_in;
    (void)fi_in;
    (void)offset_in;
    (void)path_out;
    (void)fi_out;
    (void)offset_out;
    (void)size;
    (void)flags;
    return -EROFS;
}
