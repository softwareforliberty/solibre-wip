/*
 * libudev's C interface: the functions libinput imports and the few more our
 * code needs, with libudev's signatures, over opaque handles. Each is
 * declared with default visibility, and libudev.map lists exactly the names
 * the library exports.
 */
#ifndef SOLIBRE_UDEV_LIBUDEV_H_
#define SOLIBRE_UDEV_LIBUDEV_H_

#include <sys/types.h>

#define SOLIBRE_UDEV_EXPORT __attribute__((visibility("default")))

#ifdef __cplusplus
// libudev's C names and its list macro are its ABI.
// NOLINTBEGIN(readability-identifier-naming)
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
// NOLINTBEGIN(bugprone-macro-parentheses)
extern "C" {
#endif

struct udev;
struct udev_device;
struct udev_enumerate;
struct udev_list_entry;
struct udev_monitor;

SOLIBRE_UDEV_EXPORT struct udev *udev_new(void);
SOLIBRE_UDEV_EXPORT struct udev *udev_ref(struct udev *udev);
SOLIBRE_UDEV_EXPORT struct udev *udev_unref(struct udev *udev);

SOLIBRE_UDEV_EXPORT struct udev_device *udev_device_new_from_syspath(
    struct udev *udev, const char *syspath);
SOLIBRE_UDEV_EXPORT struct udev_device *udev_device_new_from_devnum(
    struct udev *udev, char type, dev_t devnum);
SOLIBRE_UDEV_EXPORT struct udev_device *udev_device_ref(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT struct udev_device *udev_device_unref(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT struct udev *udev_device_get_udev(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT const char *udev_device_get_syspath(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT const char *udev_device_get_sysname(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT const char *udev_device_get_devnode(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT dev_t
udev_device_get_devnum(struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT const char *udev_device_get_action(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT struct udev_device *udev_device_get_parent(
    struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT struct udev_device *
udev_device_get_parent_with_subsystem_devtype(struct udev_device *udev_device,
                                              const char *subsystem,
                                              const char *devtype);
SOLIBRE_UDEV_EXPORT const char *udev_device_get_property_value(
    struct udev_device *udev_device, const char *key);
SOLIBRE_UDEV_EXPORT struct udev_list_entry *
udev_device_get_properties_list_entry(struct udev_device *udev_device);
SOLIBRE_UDEV_EXPORT const char *udev_device_get_sysattr_value(
    struct udev_device *udev_device, const char *sysattr);
SOLIBRE_UDEV_EXPORT int udev_device_get_is_initialized(
    struct udev_device *udev_device);

SOLIBRE_UDEV_EXPORT struct udev_enumerate *udev_enumerate_new(
    struct udev *udev);
SOLIBRE_UDEV_EXPORT struct udev_enumerate *udev_enumerate_unref(
    struct udev_enumerate *udev_enumerate);
SOLIBRE_UDEV_EXPORT int udev_enumerate_add_match_subsystem(
    struct udev_enumerate *udev_enumerate, const char *subsystem);
SOLIBRE_UDEV_EXPORT int udev_enumerate_add_match_sysname(
    struct udev_enumerate *udev_enumerate, const char *sysname);
SOLIBRE_UDEV_EXPORT int udev_enumerate_scan_devices(
    struct udev_enumerate *udev_enumerate);
SOLIBRE_UDEV_EXPORT struct udev_list_entry *udev_enumerate_get_list_entry(
    struct udev_enumerate *udev_enumerate);

SOLIBRE_UDEV_EXPORT struct udev_list_entry *udev_list_entry_get_next(
    struct udev_list_entry *list_entry);
SOLIBRE_UDEV_EXPORT const char *udev_list_entry_get_name(
    struct udev_list_entry *list_entry);
SOLIBRE_UDEV_EXPORT const char *udev_list_entry_get_value(
    struct udev_list_entry *list_entry);

SOLIBRE_UDEV_EXPORT struct udev_monitor *udev_monitor_new_from_netlink(
    struct udev *udev, const char *name);
SOLIBRE_UDEV_EXPORT struct udev_monitor *udev_monitor_unref(
    struct udev_monitor *udev_monitor);
SOLIBRE_UDEV_EXPORT int udev_monitor_filter_add_match_subsystem_devtype(
    struct udev_monitor *udev_monitor, const char *subsystem,
    const char *devtype);
SOLIBRE_UDEV_EXPORT int udev_monitor_enable_receiving(
    struct udev_monitor *udev_monitor);
SOLIBRE_UDEV_EXPORT int udev_monitor_get_fd(struct udev_monitor *udev_monitor);
SOLIBRE_UDEV_EXPORT struct udev_device *udev_monitor_receive_device(
    struct udev_monitor *udev_monitor);

/* Walks a list from `first_entry`, as libudev's own macro does. */
#define udev_list_entry_foreach(list_entry, first_entry) \
  for (list_entry = first_entry; list_entry;             \
       list_entry = udev_list_entry_get_next(list_entry))

#ifdef __cplusplus
}
// NOLINTEND(bugprone-macro-parentheses)
// NOLINTEND(cppcoreguidelines-macro-usage)
// NOLINTEND(readability-identifier-naming)
#endif

#endif /* SOLIBRE_UDEV_LIBUDEV_H_ */
