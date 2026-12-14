#include <ext2_fuse.h>

#include <errno.h>
#include <fcntl.h>
#include <linux/limits.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fuse.h>

#include <ext2_blkiter.h>
#include <fs_ext2.h>
#include <fs_malloc.h>
#include <utils.h>
#include <get_inode.h>

int fused_dump_data(
    struct ext2_fs *fs, struct ext2_blkiter *iter, char *buf, size_t size, off_t offset)
{
    void *block_buffer = NULL;
    int err;

    if (fs == NULL || iter == NULL || (buf == NULL && size != 0) || offset < 0)
        return -EINVAL;

    uint32_t block_size = ext2_fs_block_size(fs);
    uint64_t remaining = size;

    uint64_t file_size = ext2_blkiter_file_size(iter);
    if ((uint64_t)offset >= file_size)
        return 0;

    if (remaining > file_size - (uint64_t)offset)
        remaining = file_size - (uint64_t)offset;
    block_buffer = fs_xmalloc(block_size);
    uint64_t target_block = offset / block_size;
    int bytes_read = 0;

    err = ext2_blkiter_seek(iter, target_block);
    if (err < 0)
        goto cleanup;

    off_t skip_bytes = offset % block_size;
    while (remaining > 0)
    {
        int block;
        int next = ext2_blkiter_next(iter, &block);
        if (next < 0)
        {
            err = next;
            goto cleanup;
        }
        if (next == 0)
        {
            err = 0;
            break;
        }

        uint32_t to_write = remaining < block_size - (uint32_t)skip_bytes
                                ? (uint32_t)remaining
                                : block_size - skip_bytes;

        if (block == 0)
        {
            memset(buf, 0, to_write);
        }
        else
        {
            err = ext2_fs_read_block(fs, block, block_buffer);
            if (err < 0)
                goto cleanup;
            memcpy(buf, block_buffer + skip_bytes, to_write);
        }
        buf += to_write;
        skip_bytes = 0;
        remaining -= to_write;
        bytes_read += to_write;
    }

    fs_xfree(block_buffer);
    return bytes_read;

cleanup:
    fs_xfree(block_buffer);
    return err;
}

int fused_read(
    const char *path, char *buf, size_t size, off_t offset, struct fuse_file_info *fi)
{
    if (path == NULL)
        return -EINVAL;
    if (offset < 0)
        return -EINVAL;

    fuse_ctx *ctx = fuse_get_context()->private_data;
    if (ctx == NULL || ctx->fs == NULL)
        return -EIO;

    struct ext2_fs *fs = ctx->fs;
    struct ext2_blkiter *iter;
    int temporary_iter = 0;
    int err;

    if (fi != NULL && fi->fh != 0)
    {
        iter = (struct ext2_blkiter *)(uintptr_t)fi->fh;
    }
    else
    {
        int inode_nr;
        err = get_inode(fs, path, &inode_nr);
        if (err < 0)
            return err;

        err = ext2_blkiter_init(&iter, fs, inode_nr);
        if (err < 0)
            return err;
        temporary_iter = 1;
    }

    err = fused_dump_data(fs, iter, buf, size, offset);
    if (temporary_iter)
        ext2_blkiter_free(iter);
    return err;
}
