#include <errno.h>
#include <fcntl.h>
#include <stdint.h>

#include <ext2_blkiter.h>
#include <get_inode.h>

#include "ext2_fuse.h"

int fused_open(const char *path, struct fuse_file_info *fi)
{
	if (path == NULL || fi == NULL)
		return -EINVAL;

	if ((fi->flags & O_ACCMODE) != O_RDONLY)
		return -EROFS;

	fuse_ctx *ctx = fuse_get_context()->private_data;
	if (ctx == NULL || ctx->fs == NULL)
		return -EIO;

	int inode_nr;
	int err = get_inode(ctx->fs, path, &inode_nr);
	if (err < 0)
		return err;

	struct ext2_blkiter *iter = NULL;
	err = ext2_blkiter_init(&iter, ctx->fs, inode_nr);
	if (err < 0)
		return err;

	fi->fh = (uint64_t)(uintptr_t)iter;
	return 0;
}

int myrelease(const char *path, struct fuse_file_info *fi)
{
	(void)path;
	if (fi == NULL)
		return -EINVAL;

	struct ext2_blkiter *iter = (struct ext2_blkiter *)(uintptr_t)fi->fh;
	ext2_blkiter_free(iter);
	fi->fh = 0;
	return 0;
}
