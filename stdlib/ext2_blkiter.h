#pragma once

#include <stdint.h>

#include <fs_ext2.h>

struct ext2_fs
{
    struct ext2_super_block sb;
    uint32_t block_size;
    uint32_t inode_size;
    uint64_t ext2_blocks_in_single_indirect;
    uint64_t ext2_blocks_in_double_indirect;
    uint64_t ext2_blocks_in_triple_indirect;
    int fd;
};

struct ext2_blkiter
{
    struct ext2_fs *fs;
    uint32_t i_block[EXT2_N_BLOCKS];
    uint64_t blocks_num;
    uint64_t file_size;
    uint64_t read;

    uint64_t direct_blocks;
    uint64_t single_indirect_blocks;
    uint64_t double_indirect_blocks;
    uint64_t triple_indirect_blocks;

    __le32 *indirect_block_buffer;
    __le32 *double_indirect_block_buffer;
    __le32 *triple_indirect_block_buffer;

    uint64_t pending;
};

/**
   Allocate and initialise the reader of an ext2 file system. An image
   to read is open at file descriptor @fd. @fs takes the ownership of @fd.

   Return values:
   * 0 if successful,
   * a (negative) errno code if an IO or memory allocation error occurred,
   * -EPROTO if the superblock or blockgroup descriptors are corrupted.
 */
int ext2_fs_init(struct ext2_fs **fs, int fd);

/**
   Free resources associated with an ext2 reader @fs.

   Note: ext2_fs_free(NULL) is a no-op.
 */
void ext2_fs_free(struct ext2_fs *fs);

uint32_t ext2_fs_block_size(const struct ext2_fs *fs);

int ext2_fs_read_block(struct ext2_fs *fs, int block, void *buf);

/**
   Allocate and initialise an iterator over blocks of an inode @ino.
   The inode data is not sparse. The iterator must return block numbers
   in the same order as they would be fetched by a sequential read.

   Hint: you may compare your iterator with results produced by `blocks`
   command of `debugfs`.

   Return values:
   * 0 if successful,
   * a (negative) errno code if an IO or memory allocation error occurred,
   * -EINVAL if the inode number is out range,
   * -ENOENT if the inode number is valid, but the inode is not in use,
   * -EPROTO if the inode has a corrupted block list (e.g. block numbers
             are out of range).
 */
int ext2_blkiter_init(struct ext2_blkiter **iter, struct ext2_fs *fs, int ino);

/**
   Advance the iterator, and return the next block number in @blkno.

   Return values:
   * +1 if successful and @blkno was updated with a new block number,
   * 0 if successful and the iteration is over,
   * a (negative) errno code if an error occurred.
 */
int ext2_blkiter_next(struct ext2_blkiter *iter, int *blkno);

uint64_t ext2_blkiter_file_size(const struct ext2_blkiter *iter);

/**
   Free resources associated with an iterator @i.

   Note: ext2_blkiter_free(NULL) is a no-op.
 */
void ext2_blkiter_free(struct ext2_blkiter *iter);

int ext2_blkiter_seek(struct ext2_blkiter *i, uint64_t block_index);
