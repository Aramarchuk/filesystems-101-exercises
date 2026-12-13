#include "ext2_blkiter.h"
#include "ext2_fuse.h"
#include <solution.h>

#include <fuse.h>

static const struct fuse_operations ext2_ops = {
    .open     = myopen,
    .getattr  = mygetattr,
    .readdir  = myreaddir,
    .read     = myread,

    // .write    = mywrite,
    // .mkdir    = mymkdir,
    // .unlink   = myunlink,
    // .rmdir    = myrmdir,
    // .rename   = myrename,
    // .create   = mycreate,
    // .truncate = mytruncate,
    // .symlink  = mysymlink,
    // .link     = mylink,
    // .chmod    = mychmod,
    // .chown    = mychown,
    // .utimens  = myutimens
};

int ext2fuse(int img, const char *mntp)
{
	struct ext2_fs *fs;
	ext2_fs_init(&fs, img);
	fuse_ctx ctx = {.fs = fs};

	char *argv[] = {"exercise", "-f", (char *)mntp, NULL};
	return fuse_main(3, argv, &ext2_ops, &ctx);
}
