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

static int seek_for_entry(const char *buffer, size_t block_size, const char *target, int *next_inode)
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
			*next_inode = de.inode;
			return 0;
		}

        offset += rec_len;
    }

    return -ENOENT;
}

static int get_next_component(const char *path, char *dst)
{
	while (*path == '/')
		path++;
	const char *start = path;

	if (*path == '\0')
		return 0;

	while (*path != '\0' && *path != '/')
		(*dst) = (*path++);

	size_t len = path - start;
	dst[len] = '\0';
	return len;
}

static int find_dir(int fs_fd, int inode_nr, char *target, int *next_inode)
{
    struct ext2_fs *fs = NULL;
    struct ext2_blkiter *iter = NULL;
    char *buf = NULL;
    int blkno;
    int err;

    err = ext2_fs_init(&fs, fs_fd);
    if (err < 0)
        return err;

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
            err = 0;
            break;
        }

        err = ext2_fs_read_block(fs, blkno, buf);
        if (err < 0)
            goto cleanup;

        err = seek_for_entry(buf, block_size, target, next_inode);
        if (err < 0)
            goto cleanup;
    }

cleanup:
    fs_xfree(buf);
    ext2_blkiter_free(iter);
    ext2_fs_free(fs);
    return err;
}

int dump_data(int img, int inode_nr, int out)
{
	struct ext2_fs *fs = NULL;
	struct ext2_blkiter *iter = NULL;
	void *buffer = NULL;
	int fs_fd = dup(img);
	if (fs_fd < 0)
		return -errno;

	int err = ext2_fs_init(&fs, fs_fd);
	if (err < 0)
		return err;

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
	ext2_fs_free(fs);
	return err;
}



int dump_file(int img, const char *path, int out)
{
	int fs_fd = dup(img);
    if (fs_fd < 0)
		return -errno;
	char comp[NAME_MAX + 1];
	int comp_len = get_next_component(path, comp);
	path += comp_len;
	int cur_inode = 2;
	int next_inode;
	int err;

	while (comp_len > 0)
	{
		if ((err = find_dir(fs_fd, cur_inode, comp, &next_inode)) < 0)
			return -ENOENT;
		
		comp_len = get_next_component(path, comp);
		cur_inode = next_inode;
		path += comp_len;
	}

	err = dump_data(img, next_inode, out);
	return err;
}
