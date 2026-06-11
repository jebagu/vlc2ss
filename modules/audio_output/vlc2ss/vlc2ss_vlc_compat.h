#ifndef VLC2SS_VLC_COMPAT_H
#define VLC2SS_VLC_COMPAT_H

#include <errno.h>
#include <vlc_common.h>
#include <vlc/libvlc_version.h>
#include <vlc_messages.h>
#if __has_include(<vlc_tick.h>)
# include <vlc_tick.h>
# define VLC2SS_HAVE_VLC_TICK_H 1
#elif __has_include(<vlc_mtime.h>)
# include <vlc_mtime.h>
# define VLC2SS_HAVE_VLC_TICK_H 0
#else
# error "No VLC tick/time compatibility header found"
#endif
#include <vlc_threads.h>

#ifndef VLC_ENOENT
# define VLC_ENOENT ENOENT
#endif

#if !VLC2SS_HAVE_VLC_TICK_H
# ifndef vlc_tick_now
# define vlc_tick_now() mdate()
# endif

# ifndef vlc_tick_sleep
# define vlc_tick_sleep(delay) msleep(delay)
# endif
#endif

/* VLC 4 compatibility is deprecated harness support only. Production install,
 * packaging, and distribution target the current stable VLC 3.0.23 ABI. */
#if LIBVLC_VERSION_MAJOR >= 4
# define VLC2SS_ADD_STRING(name, value, text, longtext, advanced) \
    add_string(name, value, text, longtext)
# define VLC2SS_ADD_BOOL(name, value, text, longtext, advanced) \
    add_bool(name, value, text, longtext)
# define VLC2SS_ADD_INTEGER(name, value, text, longtext, advanced) \
    add_integer(name, value, text, longtext)
#else
# define VLC2SS_ADD_STRING(name, value, text, longtext, advanced) \
    add_string(name, value, text, longtext, advanced)
# define VLC2SS_ADD_BOOL(name, value, text, longtext, advanced) \
    add_bool(name, value, text, longtext, advanced)
# define VLC2SS_ADD_INTEGER(name, value, text, longtext, advanced) \
    add_integer(name, value, text, longtext, advanced)
#endif

#if LIBVLC_VERSION_MAJOR >= 4
# define VLC2SS_LOG(obj, priority, ...) \
    do { \
        struct vlc_logger *logger__ = vlc_object_logger(obj); \
        vlc_Log(&logger__, priority, "generic", "vlc2ss", __FILE__, \
                __LINE__, __func__, __VA_ARGS__); \
    } while (0)
#else
# define VLC2SS_LOG(obj, priority, ...) \
    vlc_Log(VLC_OBJECT(obj), priority, "vlc2ss", __FILE__, __LINE__, \
            __func__, __VA_ARGS__)
#endif

#define VLC2SS_LOG_ERROR(obj, ...) VLC2SS_LOG(obj, VLC_MSG_ERR, __VA_ARGS__)
#define VLC2SS_LOG_INFO(obj, ...) VLC2SS_LOG(obj, VLC_MSG_INFO, __VA_ARGS__)

#if !VLC2SS_HAVE_VLC_TICK_H
static inline vlc_tick_t vlc_tick_from_samples(size_t samples, unsigned rate)
{
    return rate != 0 ? (vlc_tick_t)((samples * CLOCK_FREQ) / rate) : 0;
}
#endif

#ifndef VLC_THREAD_PRIORITY_LOW
# define VLC_THREAD_PRIORITY_LOW 0
# define vlc_clone(th, entry, data, ...) vlc_clone((th), (entry), (data))
#endif

#endif
