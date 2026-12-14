#include "fuse.h"
#include <ext2_fuse.h>

#include <errno.h>
#include <endian.h>
#include <linux/limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include <ext2_blkiter.h>
#include <fs_malloc.h>
#include <get_inode.h>

static int fused_process_dir_block(const char *block,
                                   void *buf,
                                   size_t block_size,
                                   fuse_fill_dir_t filler)
{
    size_t offset = 0;
    struct dir_entry_fields de;
    uint32_t inode, rec_len;
    char name[NAME_MAX + 1];

    while (offset < block_size)
    {
        memcpy(&de, block + offset, sizeof(de));

        inode = le32toh(de.inode);
        rec_len = le16toh(de.rec_len);
        if (rec_len < sizeof(de) || rec_len % 4 != 0 || rec_len > block_size - offset ||
            de.name_len > rec_len - sizeof(de))
            return -EPROTO;

        if (inode != 0)
        {
            memcpy(name, block + offset + sizeof(de), de.name_len);
            name[de.name_len] = '\0';

            // char type = de.file_type == 2 ? 'd' : 'f';
            filler(buf, name, NULL, 0, 0);
        }

        offset += rec_len;
    }

    return 0;
}

static int
fused_dump_dir(struct ext2_fs *fs, int inode_nr, void *buf, fuse_fill_dir_t filler)
{
    struct ext2_blkiter *iter = NULL;
    char *block = NULL;
    int blkno;
    int err;

    err = ext2_blkiter_init(&iter, fs, inode_nr);
    if (err < 0)
        goto cleanup;

    uint32_t block_size = ext2_fs_block_size(fs);
    block = fs_xmalloc(block_size);

    for (;;)
    {
        int next = ext2_blkiter_next(iter, &blkno);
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

        err = ext2_fs_read_block(fs, blkno, block);
        if (err < 0)
            goto cleanup;

        err = fused_process_dir_block(block, buf, block_size, filler);
        if (err < 0)
            goto cleanup;
    }

cleanup:
    fs_xfree(buf);
    ext2_blkiter_free(iter);
    return err;
}

int fused_readdir(const char *path,
                  void *buf,
                  fuse_fill_dir_t filler,
                  off_t offset,
                  struct fuse_file_info *fi,
                  enum fuse_readdir_flags flags)
{
    (void)offset;
    (void)flags;
    (void)fi;

    fuse_ctx *ctx = fuse_get_context()->private_data;
    struct ext2_fs *fs = ctx->fs;

    int err;
    int inode;
    err = get_inode(fs, path, &inode);
    if (err < 0)
        return err;

    fused_dump_dir(fs, inode, buf, filler);

    filler(buf, ".", NULL, 0, 0);
    filler(buf, "..", NULL, 0, 0);

    return 0;
}