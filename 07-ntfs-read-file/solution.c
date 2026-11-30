#include <sys/types.h>
#include <sys/stat.h>
#include <time.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <unistd.h>

#include <ntfs-3g/device.h>
#include <ntfs-3g/volume.h>
#include <ntfs-3g/dir.h>

#include <solution.h>
#include <utils.h>
#include <fs_malloc.h>

struct ntfs_device_fd {
	int fd;
	s64 offset;
};

static int ndf_open(struct ntfs_device *dev, int flags);
static int ndf_close(struct ntfs_device *dev);
static s64 ndf_seek(struct ntfs_device *dev, s64 offset, int whence);
static s64 ndf_read(struct ntfs_device *dev, void *buf, s64 count);
static s64 ndf_pread(struct ntfs_device *dev, void *buf, s64 count,
		s64 offset);
static int ndf_sync(struct ntfs_device *dev);
static int ndf_ioctl(struct ntfs_device *dev, unsigned long request,
		void *argp);
static ntfs_inode *walk_path(ntfs_volume *vol, const char *path, int *err);

static struct ntfs_device_operations ntfs_device_fd_ops = {
	.open = ndf_open,
	.close = ndf_close,
	.seek = ndf_seek,
	.read = ndf_read,
	.pread = ndf_pread,
	.sync = ndf_sync,
	.ioctl = ndf_ioctl,
};

static struct ntfs_device_fd *ndf_data(struct ntfs_device *dev)
{
	return dev->d_private;
}

static int ndf_open(struct ntfs_device *dev, int flags)
{
	(void)flags;
	NDevSetReadOnly(dev);
	NDevSetOpen(dev);
	return 0;
}

static int ndf_close(struct ntfs_device *dev)
{
	/* img is owned by the caller. */
	NDevClearOpen(dev);
	return 0;
}

static s64 ndf_seek(struct ntfs_device *dev, s64 offset, int whence)
{
	struct ntfs_device_fd *data = ndf_data(dev);
	(void)whence;
	data->offset = offset;
	return offset;
}

static s64 ndf_pread(struct ntfs_device *dev, void *buf, s64 count,
		s64 offset)
{
	struct ntfs_device_fd *data = ndf_data(dev);
	ssize_t n;

	if (count < 0 || count > SSIZE_MAX || offset < 0) {
		errno = EINVAL;
		return -1;
	}
	n = pread(data->fd, buf, (size_t)count, (off_t)offset);
	return (s64)n;
}

static s64 ndf_read(struct ntfs_device *dev, void *buf, s64 count)
{
	struct ntfs_device_fd *data = ndf_data(dev);
	s64 n = ndf_pread(dev, buf, count, data->offset);

	if (n > 0)
		data->offset += n;
	return n;
}

static int ndf_sync(struct ntfs_device *dev)
{
	(void)dev;
	return 0;
}

static int ndf_ioctl(struct ntfs_device *dev, unsigned long request,
		void *argp)
{
	(void)dev;
	(void)request;
	(void)argp;
	errno = ENOTTY;
	return -1;
}

static ntfs_inode *walk_path(ntfs_volume *vol, const char *path, int *err)
{
	ntfs_inode *dir = ntfs_inode_open(vol, MK_MREF(FILE_root, 0));
	const char *p = path;

	if (dir == NULL) {
		*err = errno ? -errno : -EIO;
		return NULL;
	}

	while (*p) {
		const char *start;
		const char *end;
		size_t len;
		char *name;
		ntfs_inode *child;

		while (*p == '/')
			p++;
		if (!*p)
			break;

		start = p;
		end = p;
		while (*end && *end != '/')
			end++;
		len = (size_t)(end - start);

		if (!(dir->mrec->flags & MFT_RECORD_IS_DIRECTORY)) {
			*err = -ENOTDIR;
			goto fail;
		}
		if (len == 1 && start[0] == '.') {
			p = end;
			continue;
		}
		if (len == 2 && start[0] == '.' && start[1] == '.') {
			child = ntfs_dir_parent_inode(dir);
			if (child == NULL) {
				*err = errno ? -errno : -EIO;
				goto fail;
			}
			ntfs_inode_close(dir);
			dir = child;
			p = end;
			continue;
		}

		name = fs_xmalloc(len + 1);
		memcpy(name, start, len);
		name[len] = '\0';
		child = ntfs_pathname_to_inode(vol, dir, name);
		fs_xfree(name);
		if (child == NULL) {
			*err = errno ? -errno : -EIO;
			goto fail;
		}
		ntfs_inode_close(dir);
		dir = child;
		p = end;
	}

	if (path[0] && path[strlen(path) - 1] == '/' &&
			!(dir->mrec->flags & MFT_RECORD_IS_DIRECTORY)) {
		*err = -ENOTDIR;
		goto fail;
	}
	*err = 0;
	return dir;

fail:
	ntfs_inode_close(dir);
	return NULL;
}

int dump_file(int img, const char *path, int out)
{
	struct ntfs_device_fd *data;
	struct ntfs_device *dev;
	ntfs_volume *vol;
	ntfs_inode *ni = NULL;
	ntfs_attr *attr = NULL;
	char buffer[4096];
	s64 offset = 0;
	s64 bytes_read;
	int err = 0;

	data = fs_xzalloc(sizeof(*data));
	data->fd = img;

	dev = ntfs_device_alloc("fd-backed NTFS image", 0,
			&ntfs_device_fd_ops, data);
	if (dev == NULL) {
		err = -errno;
		fs_xfree(data);
		return err;
	}

	vol = ntfs_device_mount(dev, NTFS_MNT_RDONLY);
	if (vol == NULL) {
		err = -errno;
		if (NDevOpen(dev))
			ndf_close(dev);
		ntfs_device_free(dev);
		fs_xfree(data);
		return err;
	}

	ni = walk_path(vol, path, &err);
	if (ni == NULL)
		goto cleanup;

	attr = ntfs_attr_open(ni, AT_DATA, AT_UNNAMED, 0);
	if (attr == NULL) {
		err = -errno;
		goto cleanup;
	}

	while ((bytes_read = ntfs_attr_pread(attr, offset, sizeof(buffer),
			buffer)) > 0) {
		err = write_exact(out, buffer, (size_t)bytes_read);
		if (err < 0)
			goto cleanup;
		offset += bytes_read;
	}
	if (bytes_read < 0)
		err = -errno;

cleanup:
	if (attr != NULL)
		ntfs_attr_close(attr);
	if (ni != NULL)
		ntfs_inode_close(ni);
	if (ntfs_umount(vol, FALSE) < 0 && err == 0)
		err = -errno;
	fs_xfree(data);
	return err;
}
