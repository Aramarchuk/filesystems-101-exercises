#include "get_inode.h"
#include "utils.h"

#include <endian.h>
#include <errno.h>
#include <linux/limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <fs_ext2.h>
#include <fs_malloc.h>
#include <ext2_blkiter.h>


enum {
	EXT2_FT_UNKNOWN = 0,
	EXT2_FT_REG_FILE = 1,
	EXT2_FT_DIR = 2,
};

static int seek_for_entry(const char *buffer, size_t block_size,
			  const char *target, int *next_inode,
			  uint8_t *next_file_type)
{
    size_t offset = 0;
    struct dir_entry_fields de;
    uint32_t inode, rec_len;
    char name[NAME_MAX + 1];

    while (offset < block_size) {
        memcpy(&de, buffer + offset, sizeof(de));

        inode = le32toh(de.inode);
        rec_len = le16toh(de.rec_len);
        if (rec_len < sizeof(de) ||
            rec_len % 4 != 0 ||
            rec_len > block_size - offset ||
            de.name_len > rec_len - sizeof(de))
            return -EPROTO;
		if (inode == 0)
			break;
		memcpy(name, buffer + offset + sizeof(de), de.name_len);
		name[de.name_len] = '\0';

		if (strcmp(name, target) == 0)
		{
			*next_inode = (int)inode;
			*next_file_type = de.file_type;
			return 0;
		}

        offset += rec_len;
    }

    return -ENOENT;
}

static int get_next_component(const char **path, char *dst)
{
	if (path == NULL || *path == NULL)
		return -EINVAL;

	while (**path == '/')
		(*path)++;

	if (**path == '\0')
		return 0;

	const char *start = *path;
	while (**path != '\0' && **path != '/')
		(*path)++;

	size_t len = *path - start;
	if (len > NAME_MAX)
		return -ENAMETOOLONG;
	memcpy(dst, start, len);
	dst[len] = '\0';
	return (int)len;
}

static int find_dir(struct ext2_fs *fs, int inode_nr, char *target,
		    int *next_inode, uint8_t *next_file_type)
{
    struct ext2_blkiter *iter = NULL;
    char *buf = NULL;
    int blkno;
    int err;

    err = ext2_blkiter_init(&iter, fs, inode_nr);
    if (err < 0)
        goto cleanup;

    uint32_t block_size = ext2_fs_block_size(fs);
    buf = fs_xmalloc(block_size);

    for (;;) {
        int next = ext2_blkiter_next(iter, &blkno);
        if (next < 0) {
            err = next;
            goto cleanup;
        }
        if (next == 0) {
            err = -ENOENT;
            break;
        }

        err = ext2_fs_read_block(fs, blkno, buf);
        if (err < 0)
            goto cleanup;

        err = seek_for_entry(buf, block_size, target, next_inode,
			     next_file_type);
        if (err == 0)
            goto cleanup;
        if (err != -ENOENT)
            goto cleanup;
    }

cleanup:
    fs_xfree(buf);
    ext2_blkiter_free(iter);
    return err;
}

int get_inode(struct ext2_fs *fs, const char *path, int *inode)
{

	if (strcmp(path, "/") == 0)
	{
		*inode = 2;
		return 0;
	}

	const char *path_cursor = path;
	char comp[NAME_MAX + 1];
	int comp_len = get_next_component(&path_cursor, comp);
	int cur_inode = 2;
	int next_inode;
	uint8_t next_file_type;
	int err;
	if (comp_len < 0) {
		return comp_len;
	}
	if (comp_len == 0) {
		return -ENOENT;
	}

	while (comp_len > 0)
	{
		if ((err = find_dir(fs, cur_inode, comp, &next_inode,
				    &next_file_type)) < 0)
			return err;
		comp_len = get_next_component(&path_cursor, comp);
		if (comp_len < 0) {
			err = comp_len;
			return err;
		}
		if (comp_len > 0 && next_file_type != EXT2_FT_UNKNOWN &&
		    next_file_type != EXT2_FT_DIR) {
			err = -ENOTDIR;
			return err;
		}
		cur_inode = next_inode;
	}
    *inode = cur_inode;
    return 0;
}


int read_inode(const struct ext2_fs *fs, int inode_nr, struct ext2_inode *inode)
{
	if (fs == NULL || inode == NULL || inode_nr <= 0 ||
	    (uint32_t)inode_nr > le32toh(fs->sb.s_inodes_count))
		return -EINVAL;

	uint32_t inodes_per_group = le32toh(fs->sb.s_inodes_per_group);
	if (inodes_per_group == 0)
		return -EPROTO;

	uint32_t group_nr = ((uint32_t)inode_nr - 1) / inodes_per_group;
	uint32_t inode_in_group = ((uint32_t)inode_nr - 1) % inodes_per_group;
	uint32_t gdt_block = fs->block_size == 1024 ? 2 : 1;
	off_t gdt_offset = (off_t)gdt_block * fs->block_size;
	off_t descriptor_offset =
		gdt_offset + (off_t)group_nr * sizeof(struct ext2_block_group_header);

	struct ext2_block_group_header bgh;
	int err = read_exact(fs->fd, &bgh, sizeof(bgh), descriptor_offset);
	if (err < 0)
		return err;

	off_t inode_offset = (off_t)le32toh(bgh.bg_inode_table) * fs->block_size +
			     (off_t)inode_in_group * fs->inode_size;
	err = read_exact(fs->fd, inode, sizeof(*inode), inode_offset);
	if (err < 0)
		return err;

	if (le16toh(inode->i_mode) == 0 || le16toh(inode->i_links_count) == 0)
		return -ENOENT;

	return 0;
}
