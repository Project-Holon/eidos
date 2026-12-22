/* The kernel's struct stat (FreeBSD 9's, 120 bytes).  OpenOrbis's own
 * bits/stat.h has a 4-byte mode_t where the kernel has 2 bytes, which moves
 * every member after it: the size read from it is the block count. */
struct stat {
	unsigned int st_dev;
	unsigned int st_ino;
	unsigned short st_mode;
	unsigned short st_nlink;
	unsigned int st_uid;
	unsigned int st_gid;
	unsigned int st_rdev;
	struct timespec st_atim;
	struct timespec st_mtim;
	struct timespec st_ctim;
	long st_size;
	long st_blocks;
	unsigned int st_blksize;
	unsigned int st_flags;
	unsigned int st_gen;
	int st_lspare;
	struct timespec st_birthtim;
};
_Static_assert(sizeof(struct stat) == 120, "struct stat");
