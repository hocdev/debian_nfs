/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DEVCTL_LIBRARY "libsm_devctl.so.1"

enum {
    DEVICE_CLASS_IMAGE = 8,
    DEVICE_POLICY_ENABLE = 1,
    DEVICE_POLICY_DISABLE = 2
};

typedef struct {
    int32_t reserved_before_class;
    int32_t device_class;
    int32_t reserved_before_action;
    int32_t action;
} DevicePolicy;

int
main (int argc, char **argv)
{
    void *library = dlopen (DEVCTL_LIBRARY, RTLD_NOW | RTLD_LOCAL);
    if (library == NULL) {
        fprintf (stderr, "%s: %s\n", argv[0], dlerror ());
        return 127;
    }

    int (*add_policy) (DevicePolicy *) = (int (*) (DevicePolicy *)) dlsym (
        library, "devctl_add_device_policy");
    const char *error = dlerror ();
    if (error != NULL) {
        fprintf (stderr, "%s: %s\n", argv[0], error);
        dlclose (library);
        return 127;
    }

    int result = -1;
    if (argc != 2) {
        printf ("Usage: %s <0|1>.\n", argv[0]);
    } else {
        DevicePolicy policy = { .device_class = DEVICE_CLASS_IMAGE };
        if (strcmp (argv[1], "1") == 0) {
            puts ("Trying to enable image dev.");
            policy.action = DEVICE_POLICY_ENABLE;
        } else if (strcmp (argv[1], "0") == 0) {
            puts ("Trying to disable image dev.");
            policy.action = DEVICE_POLICY_DISABLE;
        } else {
            puts ("Invalid: Please enter 0 or 1.");
        }

        if (policy.action != 0)
            result = add_policy (&policy);
        printf ("Camera control ret: %d\n", result);
    }

    dlclose (library);
    return result;
}
