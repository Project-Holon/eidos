/* ioctl numbers for libdrm's headers; no ioctl is ever made on the PS4 */
#pragma once
#define _IOC(d, g, n, l) ((unsigned long)((d) | (((l) & 0x1fffu) << 16) | ((g) << 8) | (n)))
#define _IO(g, n) _IOC(0x20000000u, (g), (n), 0u)
#define _IOR(g, n, t) _IOC(0x40000000u, (g), (n), sizeof(t))
#define _IOW(g, n, t) _IOC(0x80000000u, (g), (n), sizeof(t))
#define _IOWR(g, n, t) _IOC(0xC0000000u, (g), (n), sizeof(t))
