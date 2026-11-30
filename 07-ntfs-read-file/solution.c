#include <time.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdarg.h>

#include <linux/limits.h>
#include <ntfs-3g/volume.h>
#include <ntfs-3g/dir.h>
#include <stdio.h>

#include <solution.h>
#include <utils.h>

int dump_file(int img, const char *path, int out)
{
	char image_path[PATH_MAX];
	int err = 0;
	ntfs_attr *attr = NULL;
	snprintf(image_path, sizeof(image_path), "/proc/self/fd/%d", img);

	ntfs_volume *vol = ntfs_mount(image_path, NTFS_MNT_RDONLY);
	ntfs_inode *ni = ntfs_pathname_to_inode(vol, NULL, path);
	if (ni == NULL)
	{
		err = -errno;
		goto cleanup;
	}

	attr = ntfs_attr_open(
		ni,
		AT_DATA,
		AT_UNNAMED,
		0
	);
	if (attr == NULL)
	{
		err = -errno;
		goto cleanup;
	}

	char buffer[4096];

	s64 offset = 0;
	s64 bytes_read;

	while ((bytes_read = ntfs_attr_pread(
		attr, offset, sizeof(buffer), buffer
	)) > 0)
	{
		if ((err = write_exact(out, buffer, bytes_read)) < 0)
			goto cleanup;
		offset += bytes_read;
	}

cleanup:
	if (attr)
		ntfs_attr_close(attr);
	ntfs_inode_close(ni);
	ntfs_umount(vol, FALSE);
	return err;
}
