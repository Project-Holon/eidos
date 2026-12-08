/* host/ps4/mesa/sys/sysctl.h -- what Mesa names of FreeBSD's <sys/sysctl.h>, which the toolchain lacks */
#pragma once
#include <stddef.h>
#define CTL_KERN 1
#define CTL_HW 6
#define HW_NCPU 3
#define HW_PHYSMEM 5
#define HW_PAGESIZE 7
#define HW_REALMEM 12
int sysctl(const int *, unsigned, void *, size_t *, const void *, size_t);
int sysctlbyname(const char *, void *, size_t *, const void *, size_t);
#define HW_USERMEM 6
#define KERN_PROC 14
#define KERN_PROC_PATHNAME 12
