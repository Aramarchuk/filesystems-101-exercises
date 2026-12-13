#include <endian.h>
#include <errno.h>
#include <stdint.h>
#include <unistd.h>

#include "fs_ext2.h"
#include "fs_malloc.h"
#include "utils.h"

#include <ext2_blkiter.h>

int ext2_fs_init(struct ext2_fs **fs, int fd)
{
    if (fs == NULL)
        return -EINVAL;
    *fs = NULL;

    struct ext2_fs *ext2 = fs_xzalloc(sizeof(*ext2));
    ext2->fd = fd;

    int err = read_exact(fd, &ext2->sb, sizeof(ext2->sb), EXT2_SUPERBLOCK_OFFSET);
    if (err < 0)
        goto fail;

    ext2->block_size = 1024U << le32toh(ext2->sb.s_log_block_size);
    ext2->inode_size = le32toh(ext2->sb.s_rev_level) == 0
                           ? sizeof(struct ext2_inode)
                           : le16toh(ext2->sb.s_inode_size);
    ext2->ext2_blocks_in_single_indirect = ext2->block_size / sizeof(__le32);
    ext2->ext2_blocks_in_double_indirect =
        ext2->ext2_blocks_in_single_indirect * ext2->ext2_blocks_in_single_indirect;
    ext2->ext2_blocks_in_triple_indirect =
        ext2->ext2_blocks_in_double_indirect * ext2->ext2_blocks_in_single_indirect;

    *fs = ext2;
    return 0;

fail:
    close(fd);
    fs_xfree(ext2);
    return err;
}

void ext2_fs_free(struct ext2_fs *fs)
{
    if (fs == NULL)
        return;
    close(fs->fd);
    fs_xfree(fs);
}

uint32_t ext2_fs_block_size(const struct ext2_fs *fs)
{
    return fs->block_size;
}

int ext2_fs_read_block(struct ext2_fs *fs, int block, void *buf)
{
    off_t offset = (off_t)block * fs->block_size;
    return read_exact(fs->fd, buf, fs->block_size, offset);
}

int ext2_blkiter_init(struct ext2_blkiter **i, struct ext2_fs *fs, int ino)
{
    if (i == NULL)
        return -EINVAL;
    *i = NULL;
    if (fs == NULL || ino <= 0 || (uint32_t)ino > le32toh(fs->sb.s_inodes_count))
        return -EINVAL;

    struct ext2_blkiter *iter = fs_xzalloc(sizeof(*iter));
    struct ext2_inode inode;
    iter->pending = 0;
    iter->fs = fs;
    iter->indirect_block_buffer = fs_xmalloc(fs->block_size);
    iter->double_indirect_block_buffer = fs_xmalloc(fs->block_size);
    iter->triple_indirect_block_buffer = fs_xmalloc(fs->block_size);

    uint32_t inodes_per_group = le32toh(fs->sb.s_inodes_per_group);
    uint32_t group_nr = ((uint32_t)ino - 1) / inodes_per_group;
    uint32_t inode_in_group = ((uint32_t)ino - 1) % inodes_per_group;

    uint32_t gdt_block = fs->block_size == 1024 ? 2 : 1;
    off_t gdt_offset = (off_t)gdt_block * fs->block_size;
    off_t descriptor_offset =
        gdt_offset + (off_t)group_nr * sizeof(struct ext2_block_group_header);

    struct ext2_block_group_header bgh;
    int err = read_exact(fs->fd, &bgh, sizeof(bgh), descriptor_offset);
    if (err < 0)
        goto fail;

    off_t inode_offset = (off_t)le32toh(bgh.bg_inode_table) * fs->block_size +
                         (off_t)inode_in_group * fs->inode_size;
    err = read_exact(fs->fd, &inode, sizeof(inode), inode_offset);
    if (err < 0)
        goto fail;
    if (le16toh(inode.i_mode) == 0 || le16toh(inode.i_links_count) == 0)
    {
        err = -ENOENT;
        goto fail;
    }

    for (uint32_t n = 0; n < EXT2_N_BLOCKS; n++)
        iter->i_block[n] = le32toh(inode.i_block[n]);

    iter->blocks_num =
        ((uint64_t)le32toh(inode.i_size) + fs->block_size - 1) / fs->block_size;
    iter->file_size = le32toh(inode.i_size);
    iter->direct_blocks =
        iter->blocks_num < EXT2_DIRECT_BLOCKS ? iter->blocks_num : EXT2_DIRECT_BLOCKS;

    uint64_t remaining = iter->blocks_num - iter->direct_blocks;
    iter->single_indirect_blocks = remaining < fs->ext2_blocks_in_single_indirect
                                       ? remaining
                                       : fs->ext2_blocks_in_single_indirect;
    remaining -= iter->single_indirect_blocks;
    iter->double_indirect_blocks = remaining < fs->ext2_blocks_in_double_indirect
                                       ? remaining
                                       : fs->ext2_blocks_in_double_indirect;
    remaining -= iter->double_indirect_blocks;
    iter->triple_indirect_blocks = remaining < fs->ext2_blocks_in_triple_indirect
                                       ? remaining
                                       : fs->ext2_blocks_in_triple_indirect;

    *i = iter;
    return 0;

fail:
    ext2_blkiter_free(iter);
    return err;
}

static int lookup_indirect(struct ext2_blkiter *i,
                           const int root,
                           const int depth,
                           const uint64_t relative_index,
                           int *blkno,
                           int force_load)
{
    int err = 0;
    __le32 *buffer;

    if (root == 0)
    {
        *blkno = 0; // this whole branch is a hole
        return 0;
    }

    switch (depth)
    {
    case 1:
        buffer = i->indirect_block_buffer;
        break;

    case 2:
        buffer = i->double_indirect_block_buffer;
        break;

    case 3:
        buffer = i->triple_indirect_block_buffer;
        break;

    default:
        return -EINVAL;
    }

    uint64_t span = 1;
	uint64_t pointers_in_block = i->fs->block_size / sizeof(__le32);
    for (int n = 1; n < depth; n++)
        span *= pointers_in_block;

    int root_index = relative_index / span;

    if (relative_index == 0 || force_load)
    {
        off_t offset = (off_t)root * i->fs->block_size;
        err = read_exact(i->fs->fd, buffer, i->fs->block_size, offset);
        if (err < 0)
            return err;
    }

    if (depth == 1)
    {
        *blkno = le32toh(buffer[relative_index]);
        return 0;
    }

    return lookup_indirect(
        i, le32toh(buffer[root_index]), depth - 1, relative_index % span, blkno, force_load);
}

int ext2_blkiter_next(struct ext2_blkiter *i, int *blkno)
{
    if (i == NULL || blkno == NULL)
        return -EINVAL;
    if (i->read >= i->blocks_num)
        return 0;
    if (i->pending != 0)
    {
        *blkno = i->pending;
        i->pending = 0;
        i->read++;
        return 1;
    }

    uint64_t index = i->read;
    int err;

    uint64_t single_index = index - i->direct_blocks;
    uint64_t double_index = single_index - i->single_indirect_blocks;
    uint64_t triple_index = double_index - i->double_indirect_blocks;

    if (index < i->direct_blocks)
    {
        *blkno = i->i_block[index];
    }
    else if (single_index < i->single_indirect_blocks)
    {
        err = lookup_indirect(
            i, i->i_block[EXT2_SINGLE_INDRECT_IBLOCK], 1, single_index, blkno, 0);
        if (err < 0)
            return err;
    }
    else if (double_index < i->double_indirect_blocks)
    {
        err = lookup_indirect(
            i, i->i_block[EXT2_DOUBLE_INDRECT_IBLOCK], 2, double_index, blkno, 0);
        if (err < 0)
            return err;
    }
    else
    {
        err = lookup_indirect(
            i, i->i_block[EXT2_TRIPLE_INDRECT_IBLOCK], 3, triple_index, blkno, 0);
        if (err < 0)
            return err;
    }

    i->read++;
    return 1;
}

int ext2_blkiter_seek(struct ext2_blkiter *i, uint64_t block_index)
{
    if (i == NULL)
        return -EINVAL;
    if (block_index >= i->blocks_num)
    {
        i->read = i->blocks_num;
        return 0;
    }

    uint64_t index = block_index;
    int err;

    uint64_t single_index = index - i->direct_blocks;
    uint64_t double_index = single_index - i->single_indirect_blocks;
    uint64_t triple_index = double_index - i->double_indirect_blocks;

    int blkno = 0;

    if (index < i->direct_blocks)
    {
        i->read = index;
        return 0;
    }
    else if (single_index < i->single_indirect_blocks)
    {
        err = lookup_indirect(
            i, i->i_block[EXT2_SINGLE_INDRECT_IBLOCK], 1, single_index, &blkno, 1);
        if (err < 0)
            return err;
    }
    else if (double_index < i->double_indirect_blocks)
    {
        err = lookup_indirect(
            i, i->i_block[EXT2_DOUBLE_INDRECT_IBLOCK], 2, double_index, &blkno, 1);
        if (err < 0)
            return err;
    }
    else
    {
        err = lookup_indirect(
            i, i->i_block[EXT2_TRIPLE_INDRECT_IBLOCK], 3, triple_index, &blkno, 1);
        if (err < 0)
            return err;
    }
    i->read = block_index;
    i->pending = blkno;
    return err;
}

uint64_t ext2_blkiter_file_size(const struct ext2_blkiter *i)
{
    return i->file_size;
}

void ext2_blkiter_free(struct ext2_blkiter *i)
{
    if (i == NULL)
        return;
    fs_xfree(i->double_indirect_block_buffer);
    fs_xfree(i->triple_indirect_block_buffer);
    fs_xfree(i->indirect_block_buffer);
    fs_xfree(i);
}
