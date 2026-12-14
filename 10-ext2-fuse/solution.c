#include <solution.h>

#include <fuse.h>
#include <errno.h>
#include <string.h>

#include "ext2_blkiter.h"
#include "ext2_fuse.h"
#include "get_inode.h"

int fused_getattr(const char *path, struct stat *stbuf, struct fuse_file_info *fi)
{
    (void)fi;
    if (path == NULL || stbuf == NULL)
        return -EINVAL;

    struct ext2_fs *fs;
    struct ext2_inode inode;
    int inode_nr;
    int err;

    fuse_ctx *ctx;
    ctx = fuse_get_context()->private_data;
    fs = ctx->fs;

    err = get_inode(fs, path, &inode_nr);
    if (err < 0)
        return err;

    err = read_inode(fs, inode_nr, &inode);
    if (err < 0)
        return err;

    memset(stbuf, 0, sizeof(struct stat));
    stbuf->st_ino = (ino_t)inode_nr;
    stbuf->st_mode = (mode_t)le16toh(inode.i_mode);
    stbuf->st_nlink = (nlink_t)le16toh(inode.i_links_count);
    stbuf->st_uid = (uid_t)le16toh(inode.i_uid);
    stbuf->st_gid = (gid_t)le16toh(inode.i_gid);
    stbuf->st_size = (off_t)le32toh(inode.i_size);
    stbuf->st_blksize = (blksize_t)ext2_fs_block_size(fs);
    stbuf->st_blocks = (blkcnt_t)le32toh(inode.i_blocks);
    stbuf->st_atim.tv_sec = (time_t)le32toh(inode.i_atime);
    stbuf->st_mtim.tv_sec = (time_t)le32toh(inode.i_mtime);
    stbuf->st_ctim.tv_sec = (time_t)le32toh(inode.i_ctime);

    return 0;
}

static const struct fuse_operations ext2_ops = {.open = fused_open,
                                                .release = fused_release,
                                                .getattr = fused_getattr,
                                                .readdir = fused_readdir,
                                                .read = fused_read,
                                                .write = fused_write,
                                                .mknod = fused_mknod,
                                                .mkdir = fused_mkdir,
                                                .unlink = fused_unlink,
                                                .rmdir = fused_rmdir,
                                                .symlink = fused_symlink,
                                                .rename = fused_rename,
                                                .link = fused_link,
                                                .chmod = fused_chmod,
                                                .chown = fused_chown,
                                                .truncate = fused_truncate,
                                                .create = fused_create,
                                                .utimens = fused_utimens,
                                                .setxattr = fused_setxattr,
                                                .removexattr = fused_removexattr,
                                                .write_buf = fused_write_buf,
                                                .fallocate = fused_fallocate,
                                                .copy_file_range = fused_copy_file_range};

int ext2fuse(int img, const char *mntp)
{
    struct ext2_fs *fs;
    ext2_fs_init(&fs, img);
    fuse_ctx ctx = {.fs = fs};

    char *argv[] = {"exercise", "-f", "-o", "ro,default_permissions", (char *)mntp, NULL};
    return fuse_main(5, argv, &ext2_ops, &ctx);
}
