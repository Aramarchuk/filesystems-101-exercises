#include <asm-generic/errno-base.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fuse.h>

#include <ext2_blkiter.h>
#include <fs_ext2.h>
#include <fs_malloc.h>
#include <utils.h>
#include <ext2_fuse.h>



struct dir_entry_fields {
    uint32_t inode;
    uint16_t rec_len;
    uint8_t name_len;
    uint8_t file_type;
};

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

int fused_dump_data(struct ext2_fs *fs, int inode_nr, char *buf, size_t size, off_t offset)
{
	struct ext2_blkiter *iter = NULL;
	void *block_buffer = NULL;
	int err;

	if (offset < 0)
    	return -EINVAL;

	uint32_t block_size = ext2_fs_block_size(fs);
	uint64_t remaining = size;

	err = ext2_blkiter_init(&iter, fs, inode_nr);
	if (err < 0)
		goto cleanup;

	uint64_t file_size = ext2_blkiter_file_size(iter);
	if ((uint64_t)offset >= file_size)
	{
		ext2_blkiter_free(iter);
		return 0;
	}
		

	if (remaining > file_size - (uint64_t)offset)
		remaining = file_size - (uint64_t)offset;
	block_buffer = fs_xmalloc(block_size);
    uint64_t target_block = offset / block_size;
	int bytes_read = 0;


    
    err = ext2_blkiter_seek(iter, target_block);
	if (err < 0)
		goto cleanup;

	off_t skip_bytes = offset % block_size;
	while (remaining > 0) {
		int block;
		int next = ext2_blkiter_next(iter, &block);
		if (next < 0) {
			err = next;
			goto cleanup;
		}
		if (next == 0) {
			err = 0;
			break;
		}

		size_t to_write = remaining < block_size - (uint32_t)skip_bytes ? remaining : block_size - skip_bytes;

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
	ext2_blkiter_free(iter);
	return bytes_read;

cleanup:
	fs_xfree(block_buffer);
	ext2_blkiter_free(iter);
	return err;
}



int fused_read(const char *path, char *buf, size_t size, off_t offset,
		      struct fuse_file_info *fi)
{
	(void)fi;
	if (path == NULL)
		return -EINVAL;
	if (offset < 0)
		return -EINVAL;

    fuse_ctx *ctx = fuse_get_context()->private_data;
	struct ext2_fs *fs = ctx->fs;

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
			goto cleanup;
		comp_len = get_next_component(&path_cursor, comp);
		if (comp_len < 0) {
			err = comp_len;
			goto cleanup;
		}
		if (comp_len > 0 && next_file_type != EXT2_FT_UNKNOWN &&
		    next_file_type != EXT2_FT_DIR) {
			err = -ENOTDIR;
			goto cleanup;
		}
		cur_inode = next_inode;
	}

	err = fused_dump_data(fs, cur_inode, buf, size, offset);

cleanup:
	return err;
}
