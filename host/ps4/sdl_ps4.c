/*
 * host/ps4/sdl_ps4.c -- SDL3's drivers for the PS4, in the places it keeps
 * for a private platform: the window (software frames, host/ps4/screen.c),
 * the DualShock 4 (a virtual gamepad; the touch pad is the DS's touch screen:
 * a finger moves a cursor over it and a click touches) and the sound.
 */
#include "SDL_internal.h"

#include "audio/SDL_sysaudio.h"
#include "events/SDL_events_c.h"
#include "events/SDL_keyboard_c.h"
#include "events/SDL_mouse_c.h"
#include "video/SDL_sysvideo.h"
#include "video/SDL_vulkan_internal.h"

#include <orbis/AudioOut.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include "screen.h"

/* The window the game is given: the DS's two screens side by side, pixel for
 * pixel; the television's size is the presenter's work. */
#define WIN_W 512
#define WIN_H 192

/* With Vulkan the window is the television. */
static bool with_gpu(void)
{
    const char *r = getenv("EIDOS_RENDERER");

    return r != NULL && SDL_strncmp(r, "gpu", 3) == 0;
}

/* ---- the pad ---- */

static OrbisPadData g_pad = { .leftStick = { 128, 128 }, .rightStick = { 128, 128 } };
static SDL_Window *g_window;
static SDL_JoystickID g_stick_id;
static SDL_Joystick *g_stick;
static int g_cursor, g_cx, g_cy, g_click;
static int g_guide;                     /* frames to the end of a press of the pad's middle button */

static Sint16 axis(Uint8 v)
{
    return (Sint16)((int)v * 257 - 32768);
}

static void SDLCALL pad_update(void *user)
{
    static const struct { Uint32 bit; int button; } k[] = {
        { ORBIS_PAD_BUTTON_CROSS, SDL_GAMEPAD_BUTTON_SOUTH }, { ORBIS_PAD_BUTTON_CIRCLE, SDL_GAMEPAD_BUTTON_EAST },
        { ORBIS_PAD_BUTTON_SQUARE, SDL_GAMEPAD_BUTTON_WEST }, { ORBIS_PAD_BUTTON_TRIANGLE, SDL_GAMEPAD_BUTTON_NORTH },
        { ORBIS_PAD_BUTTON_OPTIONS, SDL_GAMEPAD_BUTTON_START }, { ORBIS_PAD_BUTTON_L3, SDL_GAMEPAD_BUTTON_LEFT_STICK },
        { ORBIS_PAD_BUTTON_R3, SDL_GAMEPAD_BUTTON_RIGHT_STICK }, { ORBIS_PAD_BUTTON_L1, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER },
        { ORBIS_PAD_BUTTON_R1, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER }, { ORBIS_PAD_BUTTON_UP, SDL_GAMEPAD_BUTTON_DPAD_UP },
        { ORBIS_PAD_BUTTON_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN }, { ORBIS_PAD_BUTTON_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT },
        { ORBIS_PAD_BUTTON_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT },
    };
    size_t i;

    (void)user;
    if (g_stick == NULL) {
        return;
    }
    for (i = 0; i < SDL_arraysize(k); i++) {
        SDL_SetJoystickVirtualButton(g_stick, k[i].button, (g_pad.buttons & k[i].bit) != 0);
    }
    /* The middle button does nothing in the game, but says that a pad is in
     * use: the hints show a DualShock 4's buttons, not a keyboard's, from the
     * start and after the touch pad's clicks (a mouse's, to the game). */
    if (g_guide > 0) {
        g_guide--;
    }
    SDL_SetJoystickVirtualButton(g_stick, SDL_GAMEPAD_BUTTON_GUIDE, g_guide >= 1 && g_guide <= 4);
    /* the DS's SELECT, which the PS4 has no button for: L3 as well */
    SDL_SetJoystickVirtualButton(g_stick, SDL_GAMEPAD_BUTTON_BACK, (g_pad.buttons & ORBIS_PAD_BUTTON_L3) != 0);
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_LEFTX, axis(g_pad.leftStick.x));
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_LEFTY, axis(g_pad.leftStick.y));
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_RIGHTX, axis(g_pad.rightStick.x));
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_RIGHTY, axis(g_pad.rightStick.y));
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, axis(g_pad.analogButtons.l2));
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, axis(g_pad.analogButtons.r2));
}

static void pad_attach(void)
{
    static int tried;
    SDL_VirtualJoystickDesc d;

    if (tried || !SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return;
    }
    tried = 1;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.vendor_id = 0x054c;               /* Sony's DualShock 4, for the buttons' names */
    d.product_id = 0x09cc;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
    d.button_mask = (1u << (SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1)) - 1u;
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
    d.name = "DualShock 4";
    d.Update = pad_update;
    g_stick_id = SDL_AttachVirtualJoystick(&d);
    g_stick = g_stick_id != 0 ? SDL_OpenJoystick(g_stick_id) : NULL;
    g_guide = 60;                       /* (the game opens the pad a little later) */
    SDL_Log("eidos: pad %s%s", g_stick != NULL ? "ready" : "not made: ", g_stick != NULL ? "" : SDL_GetError());
}

/* The touch pad over the DS's lower screen, the window's right half; with
 * Vulkan (one screen) over the whole window. */
static void touch_update(void)
{
    int click;

    if (g_window == NULL) {
        return;
    }
    if (g_pad.touch.fingers > 0) {
        int x0 = with_gpu() ? 0 : g_window->w / 2, w = g_window->w - x0;

        g_cx = x0 + SDL_clamp((int)g_pad.touch.touch[0].x * w / 1920, 0, w - 1);
        g_cy = SDL_clamp((int)g_pad.touch.touch[0].y * g_window->h / 942, 0, g_window->h - 1);
        g_cursor = 120;                 /* it stays two seconds */
        SDL_SendMouseMotion(0, g_window, SDL_DEFAULT_MOUSE_ID, false, (float)g_cx, (float)g_cy);
    } else if (g_cursor > 0) {
        g_cursor--;
    }
    click = (g_pad.buttons & ORBIS_PAD_BUTTON_TOUCH_PAD) != 0;
    if (click != g_click) {
        g_click = click;
        g_guide = click ? 0 : 8;
        SDL_SendMouseButton(0, g_window, SDL_DEFAULT_MOUSE_ID, SDL_BUTTON_LEFT, click != 0);
    }
}

/* ---- the window ---- */

static void PS4_PumpEvents(SDL_VideoDevice *_this)
{
    OrbisPadData d;

    (void)_this;
    SDL_zero(d);
    if (ps4_pad >= 0 && scePadReadState(ps4_pad, &d) == 0) {
        if (d.buttons & 0x80000000u) {      /* (the system has the pad: its own menu) */
            SDL_zero(d);
        }
        if (d.buttons == 0 && d.leftStick.x == 0 && d.leftStick.y == 0 && d.rightStick.x == 0 && d.rightStick.y == 0) {
            d.leftStick.x = d.leftStick.y = d.rightStick.x = d.rightStick.y = 128;
        }
        g_pad = d;
    }
    pad_attach();
    touch_update();
}

static bool PS4_CreateWindow(SDL_VideoDevice *_this, SDL_Window *window, SDL_PropertiesID props)
{
    (void)_this;
    (void)props;
    g_window = window;
    return true;
}

static void PS4_ShowWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    (void)_this;
    SDL_SetMouseFocus(window);
    SDL_SetKeyboardFocus(window);
}

static void PS4_DestroyWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    (void)_this;
    if (g_window == window) {
        g_window = NULL;
    }
}

static bool PS4_SetWindowPosition(SDL_VideoDevice *_this, SDL_Window *window)
{
    (void)_this;
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_MOVED, window->pending.x, window->pending.y);
    return true;
}

static void PS4_SetWindowSize(SDL_VideoDevice *_this, SDL_Window *window)
{
    (void)_this;
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_RESIZED, window->pending.w, window->pending.h);
}

static SDL_Surface *g_surface;

static void PS4_DestroyWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window)
{
    (void)_this;
    (void)window;
    SDL_DestroySurface(g_surface);
    g_surface = NULL;
}

static bool PS4_CreateWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window, SDL_PixelFormat *format,
                                        void **pixels, int *pitch)
{
    int w, h;

    PS4_DestroyWindowFramebuffer(_this, window);
    SDL_GetWindowSizeInPixels(window, &w, &h);
    g_surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_XRGB8888);
    if (g_surface == NULL) {
        return false;
    }
    *format = SDL_PIXELFORMAT_XRGB8888;
    *pixels = g_surface->pixels;
    *pitch = g_surface->pitch;
    return true;
}

static bool PS4_UpdateWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window, const SDL_Rect *rects, int n)
{
    (void)_this;
    (void)window;
    (void)rects;
    (void)n;
    if (g_surface == NULL) {
        return SDL_SetError("no picture");
    }
    ps4_game_frame(g_surface->pixels, g_surface->w, g_surface->h, g_surface->pitch, g_cursor > 0 ? g_cx : -1, g_cy);
    return true;
}

/* ---- Vulkan: Mesa's RADV, linked in ---- */

PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance instance, const char *name);

static bool PS4_Vulkan_LoadLibrary(SDL_VideoDevice *_this, const char *path)
{
    (void)path;
    _this->vulkan_config.vkGetInstanceProcAddr = (SDL_FunctionPointer)vk_icdGetInstanceProcAddr;
    _this->vulkan_config.vkEnumerateInstanceExtensionProperties =
        (SDL_FunctionPointer)vk_icdGetInstanceProcAddr(NULL, "vkEnumerateInstanceExtensionProperties");
    _this->vulkan_config.loader_handle = (SDL_SharedObject *)&g_window;     /* (anything but none) */
    SDL_strlcpy(_this->vulkan_config.loader_path, "radv", sizeof _this->vulkan_config.loader_path);
    return true;
}

static void PS4_Vulkan_UnloadLibrary(SDL_VideoDevice *_this)
{
    _this->vulkan_config.loader_handle = NULL;
}

static char const *const *PS4_Vulkan_GetInstanceExtensions(SDL_VideoDevice *_this, Uint32 *count)
{
    static const char *const k[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_DISPLAY_EXTENSION_NAME };

    (void)_this;
    *count = SDL_arraysize(k);
    return k;
}

static bool PS4_Vulkan_CreateSurface(SDL_VideoDevice *_this, SDL_Window *window, VkInstance instance,
                                     const struct VkAllocationCallbacks *allocator, VkSurfaceKHR *surface)
{
    (void)window;
    if (!SDL_Vulkan_Display_CreateSurface(_this->vulkan_config.vkGetInstanceProcAddr, instance, allocator, surface)) {
        return false;
    }
    ps4_screen_give();
    return true;
}

static void PS4_Vulkan_DestroySurface(SDL_VideoDevice *_this, VkInstance instance, VkSurfaceKHR surface,
                                      const struct VkAllocationCallbacks *allocator)
{
    SDL_Vulkan_DestroySurface_Internal(_this->vulkan_config.vkGetInstanceProcAddr, instance, surface, allocator);
}

static bool PS4_VideoInit(SDL_VideoDevice *_this)
{
    SDL_DisplayMode mode;

    (void)_this;
    SDL_zero(mode);
    mode.format = SDL_PIXELFORMAT_XRGB8888;
    mode.w = with_gpu() ? PS4_W : WIN_W;
    mode.h = with_gpu() ? PS4_H : WIN_H;
    mode.refresh_rate = 59.94f;
    return SDL_AddBasicVideoDisplay(&mode) != 0;
}

static void PS4_VideoQuit(SDL_VideoDevice *_this)
{
    (void)_this;
}

static void PS4_Free(SDL_VideoDevice *device)
{
    SDL_free(device);
}

static SDL_VideoDevice *PS4_CreateDevice(void)
{
    SDL_VideoDevice *d = (SDL_VideoDevice *)SDL_calloc(1, sizeof(*d));

    if (d == NULL) {
        return NULL;
    }
    d->VideoInit = PS4_VideoInit;
    d->VideoQuit = PS4_VideoQuit;
    d->PumpEvents = PS4_PumpEvents;
    d->CreateSDLWindow = PS4_CreateWindow;
    d->ShowWindow = PS4_ShowWindow;
    d->DestroyWindow = PS4_DestroyWindow;
    d->SetWindowPosition = PS4_SetWindowPosition;
    d->SetWindowSize = PS4_SetWindowSize;
    d->CreateWindowFramebuffer = PS4_CreateWindowFramebuffer;
    d->UpdateWindowFramebuffer = PS4_UpdateWindowFramebuffer;
    d->DestroyWindowFramebuffer = PS4_DestroyWindowFramebuffer;
    d->Vulkan_LoadLibrary = PS4_Vulkan_LoadLibrary;
    d->Vulkan_UnloadLibrary = PS4_Vulkan_UnloadLibrary;
    d->Vulkan_GetInstanceExtensions = PS4_Vulkan_GetInstanceExtensions;
    d->Vulkan_CreateSurface = PS4_Vulkan_CreateSurface;
    d->Vulkan_DestroySurface = PS4_Vulkan_DestroySurface;
    d->free = PS4_Free;
    return d;
}

VideoBootStrap PRIVATE_bootstrap = { "ps4", "PS4 video", PS4_CreateDevice, NULL, false };

/* ---- the sound ---- */

#define GRAIN 256

struct SDL_PrivateAudioData {
    int port;
    int which;
    const Uint8 *next;                  /* made, not yet given to the system */
    Sint16 buf[2][GRAIN * 2];           /* the one that plays, and the one being made */
};

static bool PS4AUDIO_OpenDevice(SDL_AudioDevice *device)
{
    struct SDL_PrivateAudioData *h = (struct SDL_PrivateAudioData *)SDL_calloc(1, sizeof(*h));

    if (h == NULL) {
        return false;
    }
    device->hidden = h;
    device->spec.format = SDL_AUDIO_S16LE;
    device->spec.channels = 2;
    device->spec.freq = 48000;
    device->sample_frames = GRAIN;
    SDL_UpdatedAudioDeviceFormat(device);
    sceAudioOutInit();
    h->port = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, GRAIN, 48000,
                              ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    if (h->port <= 0) {
        return SDL_SetError("sceAudioOutOpen: 0x%08x", (unsigned)h->port);
    }
    return true;
}

static void PS4AUDIO_CloseDevice(SDL_AudioDevice *device)
{
    if (device->hidden != NULL) {
        if (device->hidden->port > 0) {
            sceAudioOutOutput(device->hidden->port, NULL);      /* what plays, to its end */
            sceAudioOutClose(device->hidden->port);
        }
        SDL_free(device->hidden);
        device->hidden = NULL;
    }
}

static Uint8 *PS4AUDIO_GetDeviceBuf(SDL_AudioDevice *device, int *size)
{
    (void)size;
    return (Uint8 *)device->hidden->buf[device->hidden->which];
}

static bool PS4AUDIO_PlayDevice(SDL_AudioDevice *device, const Uint8 *buffer, int len)
{
    (void)len;
    device->hidden->which ^= 1;
    device->hidden->next = buffer;
    return true;
}

/* The system's call waits for the buffer before it.  Here, not in PlayDevice: SDL holds the device's lock there, and
 * the game, which needs it to start the sound, waited up to 28 seconds for its turn. */
static bool PS4AUDIO_WaitDevice(SDL_AudioDevice *device)
{
    const Uint8 *next = device->hidden->next;

    device->hidden->next = NULL;
    return next == NULL || sceAudioOutOutput(device->hidden->port, next) >= 0;
}

static void PS4AUDIO_ThreadInit(SDL_AudioDevice *device)
{
    (void)device;
    scePthreadSetprio(scePthreadSelf(), 400);       /* before the game's threads, which have 700 */
}

static bool PS4AUDIO_Init(SDL_AudioDriverImpl *impl)
{
    impl->OpenDevice = PS4AUDIO_OpenDevice;
    impl->CloseDevice = PS4AUDIO_CloseDevice;
    impl->GetDeviceBuf = PS4AUDIO_GetDeviceBuf;
    impl->PlayDevice = PS4AUDIO_PlayDevice;
    impl->WaitDevice = PS4AUDIO_WaitDevice;
    impl->ThreadInit = PS4AUDIO_ThreadInit;
    impl->OnlyHasDefaultPlaybackDevice = true;
    return true;
}

AudioBootStrap PRIVATEAUDIO_bootstrap = { "ps4", "PS4 sound", PS4AUDIO_Init, false, false };

/* SDL reckons a thread's priority from the scheduler's least and greatest
 * number, and the PS4's count the other way: the sound's would come last and
 * a background one's first, which would stop the rest. */
int ps4_setschedparam(void *t, int policy, const void *p);
int ps4_setschedparam(void *t, int policy, const void *p)
{
    (void)t;
    (void)policy;
    (void)p;
    return 0;
}
