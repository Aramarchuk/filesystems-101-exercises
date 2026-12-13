#include <errno.h>
#include <fcntl.h>
#include <linux/limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <solution.h>
#include <ext2_blkiter.h>
#include <fs_ext2.h>
#include <fs_malloc.h>
#include <utils.h>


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

int dump_data(struct ext2_fs *fs, int inode_nr, int out)
{
	struct ext2_blkiter *iter = NULL;
	void *buffer = NULL;
	int err;

	err = ext2_blkiter_init(&iter, fs, inode_nr);
	if (err < 0)
		goto cleanup;

	uint32_t block_size = ext2_fs_block_size(fs);
	uint64_t remaining = ext2_blkiter_file_size(iter);
	buffer = fs_xmalloc(block_size);

	while (1) {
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

		err = ext2_fs_read_block(fs, block, buffer);
		if (err < 0)
			goto cleanup;

		size_t to_write = remaining < block_size ? remaining : block_size;
		err = write_exact(out, buffer, to_write);
		if (err < 0)
			goto cleanup;
		remaining -= to_write;
	}

cleanup:
	fs_xfree(buffer);
	ext2_blkiter_free(iter);
	return err;
}



int dump_file(int img, const char *path, int out)
{
	if (path == NULL)
		return -EINVAL;

	struct ext2_fs *fs = NULL;
	int fs_fd = dup(img);
    if (fs_fd < 0)
		return -errno;
	const char *path_cursor = path;
	char comp[NAME_MAX + 1];
	int comp_len = get_next_component(&path_cursor, comp);
	int cur_inode = 2;
	int next_inode;
	uint8_t next_file_type;
	int err;
	if (comp_len < 0) {
		close(fs_fd);
		return comp_len;
	}
	if (comp_len == 0) {
		close(fs_fd);
		return -ENOENT;
	}

	err = ext2_fs_init(&fs, fs_fd);
    if (err < 0)
		return err;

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

	err = dump_data(fs, cur_inode, out);

cleanup:
	ext2_fs_free(fs);
	return err;
}
