#pragma once

#include <stdint.h>

#include "ext2_blkiter.h"
#include <unistd.h>


struct dir_entry_fields {
    uint32_t inode;
    uint16_t rec_len;
    uint8_t name_len;
    uint8_t file_type;
};

int get_inode(struct ext2_fs *fs, const char *path, int *inode);

int read_inode(const struct ext2_fs *fs, int inode_nr, struct ext2_inode *inode);