#ifndef __CDOS_POWER_PRIVATE_H__
#define __CDOS_POWER_PRIVATE_H__

typedef enum {
    STATE_UNKNOWN = 0,
    CHARGING = 1,
    DISCHARGING = 2,
    EMPTY = 3,
    FULLY_CHARGED = 4,
    PENDING_CHARGE = 5,
    PENDING_DISCHARGE = 6
} UPDeviceState;

typedef enum {
    UNKNOWN = 0,
    AC_POWER = 1,
    BATTERY = 2,
    UPS = 3,
    MONITOR = 4,
    MOUSE = 5,
    KEYBOARD = 6,
    PDA = 7,
    PHONE = 8,
    MEDIA_PLAYER = 9,
    TABLET = 10,
    COMPUTER = 11,
    NUM_TYPE
} UPDeviceType;

typedef struct
{
    gchar *device_id;
    UPDeviceType device_type;
    gchar *icon_name;
    gdouble percent;
    UPDeviceState state;
    guint64 time;
    gboolean is_online;
    gint64 time_to_full;
    gboolean is_primary;

} AppletPowerDevice;

#endif
