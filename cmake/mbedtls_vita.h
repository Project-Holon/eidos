/*
 * cmake/mbedtls_vita.h -- Mbed TLS's configuration for the PS Vita build
 * (MBEDTLS_USER_CONFIG_FILE, CMakeLists.txt).
 *
 * As for the wasm32 build (cmake/mbedtls_wasm.h): the relay's sockets are
 * sdk/mod_net.c's own, so Mbed TLS needs no sockets or timing of its own.
 * VitaSDK's C library has no entropy source Mbed TLS knows: the random
 * bytes come from the system's generator (sceKernelGetRandomNumber),
 * through mbedtls_hardware_poll (sdk/mod_net.c), and the millisecond clock
 * from the port's own (bw_clock_ns).
 */
#undef MBEDTLS_NET_C
#undef MBEDTLS_TIMING_C
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT
#define MBEDTLS_PLATFORM_MS_TIME_ALT
