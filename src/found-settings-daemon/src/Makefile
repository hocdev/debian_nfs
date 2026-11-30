CC ?= cc
CFLAGS ?= -Os -Wall -Wextra -fstack-protector-strong
CPPFLAGS ?= -D_FORTIFY_SOURCE=2
CUPS_CONFIG ?= cups-config
CUPS_CFLAGS ?= $(shell $(CUPS_CONFIG) --cflags)
CUPS_LIBS ?= $(shell $(CUPS_CONFIG) --libs)

DESTDIR ?= ../../../build/found-settings-daemon
LIBEXEC = $(DESTDIR)/usr/lib/found-settings-daemon
PLUGINDIR = $(DESTDIR)/usr/lib/cdos-settings-daemon-3.0
COMPAT_SRC = ../../vos-compat-libs/src
COMPAT_BUILD_DIR := $(abspath $(DESTDIR).compat-libs)
GNOME_DESKTOP_LIBRARY ?= $(COMPAT_BUILD_DIR)/libgnome-desktop-3.so.19.0.10
WACOM_LIBRARY ?= $(COMPAT_BUILD_DIR)/libwacom.so.2.6.1
FOUND_DESKTOP_LIBRARY ?= ../../libfound-desktop-4/usr/lib/x86_64-linux-gnu/libfound-desktop-4.so.0.0.0
GEOCODE_LIBRARY ?= $(COMPAT_BUILD_DIR)/libgeocode-glib.so.0.0.0
CSD_LIBRARY = $(PLUGINDIR)/libcsd.so
DAEMON = $(LIBEXEC)/cdos-settings-daemon
GTK = gtk+-3.0 x11
INPUT = $(GTK) xi
CORE_SOURCES = core/csd-desktop.c core/cdos-settings-plugin.c core/cdos-settings-profile.c core/cdos-settings-session.c common/tz-backend.c common/csd-power-backend.c
DAEMON_SOURCES = daemon/main.c daemon/cdos-settings-manager.c daemon/cdos-settings-module.c daemon/cdos-settings-plugin-info.c
PLUGINS = $(PLUGINDIR)/liba11y-keyboard.so $(PLUGINDIR)/liba11y-settings.so $(PLUGINDIR)/libautomount.so $(PLUGINDIR)/libclipboard.so $(PLUGINDIR)/libcolor.so $(PLUGINDIR)/libcursor.so \
          $(PLUGINDIR)/libdevice-control.so $(PLUGINDIR)/libhousekeeping.so $(PLUGINDIR)/libkeyboard.so $(PLUGINDIR)/libmouse.so $(PLUGINDIR)/liborientation.so \
          $(PLUGINDIR)/libmedia-keys.so $(PLUGINDIR)/libpower.so $(PLUGINDIR)/libprint-notifications.so \
          $(PLUGINDIR)/librfkill.so $(PLUGINDIR)/libscreensaver-proxy.so $(PLUGINDIR)/libsound.so $(PLUGINDIR)/libxrandr.so $(PLUGINDIR)/libxsettings.so
LINKED_TEST_NAMES = a11y-keyboard media-keys mouse power xsettings
LINKED_TEST_TARGETS = $(addprefix $(LIBEXEC)/csd-test-,$(LINKED_TEST_NAMES))
PLUGIN_TESTS = $(LINKED_TEST_TARGETS) $(LIBEXEC)/csd-test-a11y-settings $(LIBEXEC)/csd-test-automount $(LIBEXEC)/csd-test-device-control \
               $(LIBEXEC)/csd-test-orientation $(LIBEXEC)/csd-test-print-notifications $(LIBEXEC)/csd-test-screensaver-proxy $(LIBEXEC)/csd-test-sound $(LIBEXEC)/csd-test-timezone
A11Y_MANAGER = a11y-settings/csd-a11y-settings-manager.c a11y-settings/csd-a11y-settings-manager.h
AUTOMOUNT_MANAGER = automount/csd-automount-manager.c automount/csd-automount-manager.h automount/csd-autorun.c automount/csd-autorun.h
DEVICE_MANAGER = device-control/csd-device-control-manager.c device-control/csd-device-control-manager.h
PRINT_MANAGER = print-notifications/csd-print-notifications-manager.c print-notifications/csd-print-notifications-manager.h
SCREENSAVER_MANAGER = screensaver-proxy/csd-screensaver-proxy-manager.c screensaver-proxy/csd-screensaver-proxy-manager.h
INPUT_PLUGIN_COMMON = input-helper/csd-input-helper.c input-helper/csd-input-helper.h \
                      common/csd-keygrab.c common/csd-keygrab.h common/csd-power-helper.c common/csd-power-backend.h common/tz.c common/tz.h
SOUND_MANAGER = sound/csd-sound-manager.c sound/csd-sound-manager.h

TOOLS = $(LIBEXEC)/csd-backlight-helper $(LIBEXEC)/csd-camera-helper $(LIBEXEC)/csd-cpu-handler-helper \
        $(LIBEXEC)/csd-datetime-mechanism $(LIBEXEC)/csd-hd-helper $(LIBEXEC)/csd-kbd-backlight-helper \
        $(LIBEXEC)/csd-locate-pointer $(LIBEXEC)/csd-printer $(LIBEXEC)/csd-test-input-helper \
        $(LIBEXEC)/csd-tlp-helper $(LIBEXEC)/found-screen-color $(LIBEXEC)/gcm-self-test $(LIBEXEC)/system-privacy

.PHONY: all
all: $(CSD_LIBRARY) $(DAEMON) $(TOOLS) $(PLUGINS) $(PLUGINDIR)/libtimezone.so $(PLUGIN_TESTS)

$(COMPAT_BUILD_DIR)/libgnome-desktop-3.so.19.0.10: $(wildcard $(COMPAT_SRC)/gnome-desktop/* $(COMPAT_SRC)/gnome-desktop/libgnome-desktop/*)
	bash "$(COMPAT_SRC)/gnome-desktop/build.sh" "$@"

$(COMPAT_BUILD_DIR)/libwacom.so.2.6.1: $(wildcard $(COMPAT_SRC)/libwacom/* $(COMPAT_SRC)/libwacom/include/*)
	bash "$(COMPAT_SRC)/libwacom/build.sh" "$@"

$(COMPAT_BUILD_DIR)/libgeocode-glib.so.0.0.0: $(wildcard $(COMPAT_SRC)/geocode/* $(COMPAT_SRC)/geocode/geocode-glib/*)
	bash "$(COMPAT_SRC)/geocode/build.sh" "$@"

$(LIBEXEC) $(PLUGINDIR):
	mkdir -p "$@"

$(CSD_LIBRARY): $(CORE_SOURCES) $(wildcard core/*.h) common/tz.h common/csd-power-backend.h common/config.h common/cdos-settings-plugin.h | $(PLUGINDIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -Icommon $(shell pkg-config --cflags gio-2.0 libsystemd) \
	  $(CORE_SOURCES) $(LDFLAGS) -shared -fPIC -Wl,-z,defs -Wl,-soname,libcsd.so $(shell pkg-config --libs gio-2.0 libsystemd) -lm -o "$@"

$(DAEMON): $(DAEMON_SOURCES) $(wildcard daemon/*.h) common/config.h common/cdos-settings-plugin.h $(CSD_LIBRARY) $(GNOME_DESKTOP_LIBRARY) | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -Icommon $(shell pkg-config --cflags gtk+-3.0 libnotify gmodule-2.0) \
	  $(DAEMON_SOURCES) $(LDFLAGS) -Wl,-rpath,'$$ORIGIN/../cdos-settings-daemon-3.0' \
	  -L"$(PLUGINDIR)" -l:libcsd.so "$(GNOME_DESKTOP_LIBRARY)" $(shell pkg-config --libs gtk+-3.0 libnotify gmodule-2.0) -o "$@"

$(LIBEXEC)/csd-locate-pointer: locate-pointer/csd-locate-pointer.c locate-pointer/csd-timeline.c locate-pointer/csd-locate-pointer.h locate-pointer/csd-timeline.h | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter $(shell pkg-config --cflags $(GTK)) $(filter %.c,$^) $(LDFLAGS) $(shell pkg-config --libs $(GTK)) -lm -o "$@"

$(LIBEXEC)/csd-test-input-helper: input-helper/test-input-helper.c input-helper/csd-input-helper.c input-helper/csd-input-helper.h | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations $(shell pkg-config --cflags $(INPUT)) $(filter %.c,$^) $(LDFLAGS) $(shell pkg-config --libs $(INPUT)) -o "$@"

$(LIBEXEC)/csd-backlight-helper: power/csd-backlight-helper.c | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags gudev-1.0) $< $(LDFLAGS) $(shell pkg-config --libs gudev-1.0) -o "$@"

GCM_LIBS = gio-2.0 libgeoclue-2.0 colord
GCM_SOURCES = color/gcm-self-test.c color/gcm-edid.c color/csd-night-light.c color/csd-night-light-common.c color/csd-datetime-source.c
$(LIBEXEC)/gcm-self-test: $(GCM_SOURCES) $(wildcard color/*.h) common/config.h $(GNOME_DESKTOP_LIBRARY) | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DHAVE_TIMERFD=1 -Wno-deprecated-declarations -Wno-unused-parameter -Icommon \
	  $(shell pkg-config --cflags $(GCM_LIBS)) $(GCM_SOURCES) $(LDFLAGS) -Wl,--allow-shlib-undefined \
	  "$(GNOME_DESKTOP_LIBRARY)" $(shell pkg-config --libs $(GCM_LIBS)) -lm -o "$@"

$(LIBEXEC)/csd-camera-helper: device-control/csd-camera-helper.c | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LDFLAGS) -Wl,-rpath,'/usr/lib/cdos-settings-daemon-3.0' -ldl -o "$@"

$(LIBEXEC)/csd-cpu-handler-helper: power/csd-cpu-handler-helper.c | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags upower-glib) $< $(LDFLAGS) $(shell pkg-config --libs upower-glib) -o "$@"

DATETIME_LIBS = dbus-glib-1 gio-2.0 polkit-gobject-1
$(LIBEXEC)/csd-datetime-mechanism: $(wildcard datetime/*.c datetime/*.h) datetime/csd-datetime-mechanism.xml | $(LIBEXEC)
	@set -e; glue_dir=$$(mktemp -d); trap 'rm -rf "$$glue_dir"' EXIT; \
	if ! dbus-binding-tool --prefix=csd_datetime_mechanism --mode=glib-server \
	  --output="$$glue_dir/csd-datetime-mechanism-glue.h" datetime/csd-datetime-mechanism.xml >"$$glue_dir/dbt.log" 2>&1; then \
	  cat "$$glue_dir/dbt.log" >&2; exit 1; \
	fi; \
	grep -vE '^(WARNING: (Using --header and --body|The token "NONE" is deprecated)|INFO: Reading /tmp/dbus-binding-tool-)' "$$glue_dir/dbt.log" >&2 || true; \
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -I"$$glue_dir" \
	  $(shell pkg-config --cflags $(DATETIME_LIBS)) $(filter %.c,$^) \
	  $(LDFLAGS) $(shell pkg-config --libs $(DATETIME_LIBS)) -o "$@"

$(LIBEXEC)/csd-hd-helper: power/csd-hd-helper.c $(FOUND_DESKTOP_LIBRARY) | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags glib-2.0) $< $(LDFLAGS) -Wl,--allow-shlib-undefined \
	  "$(FOUND_DESKTOP_LIBRARY)" $(shell pkg-config --libs glib-2.0) -o "$@"

$(LIBEXEC)/csd-kbd-backlight-helper: power/csd-kbd-backlight-helper.c | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags glib-2.0) $< $(LDFLAGS) $(shell pkg-config --libs glib-2.0) -o "$@"

$(LIBEXEC)/csd-tlp-helper: csd-tlp-helper.c | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags glib-2.0) $< $(LDFLAGS) $(shell pkg-config --libs glib-2.0) -o "$@"

$(LIBEXEC)/csd-printer: print-notifications/csd-printer.c common/config.h | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -Icommon $(CUPS_CFLAGS) $(shell pkg-config --cflags gtk+-3.0 libnotify) \
	  $< $(LDFLAGS) $(CUPS_LIBS) $(shell pkg-config --libs gtk+-3.0 libnotify) -o "$@"

$(LIBEXEC)/found-screen-color: screen-color/found-screen-color.c screen-color/colorramp.c screen-color/colorramp.h $(FOUND_DESKTOP_LIBRARY) | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags glib-2.0 xcb-randr) $(filter %.c,$^) $(LDFLAGS) \
	  -Wl,--allow-shlib-undefined "$(FOUND_DESKTOP_LIBRARY)" $(shell pkg-config --libs glib-2.0 xcb-randr) -lxcb -lm -o "$@"

$(LIBEXEC)/system-privacy: device-control/system-privacy.c common/config.h | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-unused-parameter -Icommon $(shell pkg-config --cflags gio-2.0) $< $(LDFLAGS) $(shell pkg-config --libs gio-2.0) -o "$@"

TIMEZONE_LIBS = $(INPUT) libnotify libgeoclue-2.0 polkit-gobject-1
$(PLUGINDIR)/libtimezone.so: $(wildcard timezone/csd-*.c timezone/csd-*.h) timezone/timezone-exports.map \
                            timezone/timedated1-interface.xml $(INPUT_PLUGIN_COMMON) $(GEOCODE_LIBRARY) \
                            common/config.h common/cdos-settings-plugin.h $(CSD_LIBRARY) | $(PLUGINDIR)
	@set -e; glue_dir=$$(mktemp -d); trap 'rm -f "$$glue_dir/timedated.c" "$$glue_dir/timedated.h"; rmdir "$$glue_dir"' EXIT; \
	gdbus-codegen --interface-prefix org.freedesktop. --generate-c-code "$$glue_dir/timedated" timezone/timedated1-interface.xml; \
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -Icommon -I"$$glue_dir" \
	  $(shell pkg-config --cflags $(TIMEZONE_LIBS) geocode-glib-2.0) $(filter %.c,$^) "$$glue_dir/timedated.c" $(LDFLAGS) \
	  -shared -fPIC -Wl,-z,defs -Wl,-rpath,'$$ORIGIN' -Wl,--version-script=timezone/timezone-exports.map \
	  -L"$(PLUGINDIR)" -l:libcsd.so "$(GEOCODE_LIBRARY)" $(shell pkg-config --libs $(TIMEZONE_LIBS)) -lm -o "$@"

$(PLUGINDIR)/liba11y-keyboard.so: a11y-keyboard/csd-a11y-keyboard.c
$(PLUGINDIR)/liba11y-keyboard.so: INPUT_PLUGIN_LIBS = atspi-2
$(PLUGINDIR)/liba11y-keyboard.so: INPUT_PLUGIN_LINK = -Wl,-soname,liba11y-keyboard.so
$(PLUGINDIR)/liba11y-settings.so: $(A11Y_MANAGER) a11y-settings/csd-a11y-settings-plugin.c a11y-settings/csd-a11y-settings-plugin.h
$(PLUGINDIR)/libautomount.so: $(AUTOMOUNT_MANAGER) automount/csd-automount-plugin.c automount/csd-automount-plugin.h core/cdos-settings-session.h
$(PLUGINDIR)/libclipboard.so: clipboard/csd-clipboard-manager.c clipboard/csd-clipboard-manager.h clipboard/csd-clipboard-plugin.c clipboard/csd-clipboard-plugin.h clipboard/list.c clipboard/list.h clipboard/xutils.c clipboard/xutils.h
$(PLUGINDIR)/libcolor.so: $(filter-out color/gcm-self-test.c,$(wildcard color/*.c color/*.h)) color/color-exports.map xrandr/gnome-rr.h $(INPUT_PLUGIN_COMMON) $(GNOME_DESKTOP_LIBRARY) $(FOUND_DESKTOP_LIBRARY)
$(PLUGINDIR)/libcolor.so: NOTIFY_LIB = libnotify
$(PLUGINDIR)/libcolor.so: INPUT_PLUGIN_LIBS = xi colord libcanberra-gtk3 libgeoclue-2.0 lcms2
$(PLUGINDIR)/libcolor.so: INPUT_PLUGIN_CFLAGS = -Iinput-helper -Ixrandr -DCSD_EXPORT_TIMEZONE_ALIASES -DCSD_COLOR_RUNTIME -DHAVE_TIMERFD=1 -DBINDIR='"/usr/bin"' -DPACKAGE_NAME='"cdos-settings-daemon"' -DPACKAGE_VERSION='"4.0.4"'
$(PLUGINDIR)/libcolor.so: INPUT_PLUGIN_LINK = -Wl,-soname,libcolor.so -Wl,--version-script=color/color-exports.map -Wl,--allow-shlib-undefined "$(GNOME_DESKTOP_LIBRARY)" "$(FOUND_DESKTOP_LIBRARY)" -lm
$(PLUGINDIR)/libcursor.so: $(wildcard cursor/*.c cursor/*.h) cursor/cursor-exports.map $(INPUT_PLUGIN_COMMON)
$(PLUGINDIR)/libcursor.so: INPUT_PLUGIN_LIBS = xi xfixes
$(PLUGINDIR)/libcursor.so: INPUT_PLUGIN_LINK = -Wl,--version-script=cursor/cursor-exports.map -lm
$(PLUGINDIR)/libmouse.so: $(wildcard mouse/csd-*.c mouse/csd-*.h) mouse/mouse-exports.map $(INPUT_PLUGIN_COMMON)
$(PLUGINDIR)/libmouse.so: INPUT_PLUGIN_LIBS = xi
$(PLUGINDIR)/libmouse.so: INPUT_PLUGIN_LINK = -Wl,-soname,libmouse.so -Wl,--version-script=mouse/mouse-exports.map -lm
$(PLUGINDIR)/liborientation.so: $(wildcard orientation/csd-*.c orientation/csd-*.h) orientation/orientation-exports.map $(INPUT_PLUGIN_COMMON)
$(PLUGINDIR)/liborientation.so: INPUT_PLUGIN_LIBS = xi gudev-1.0
$(PLUGINDIR)/liborientation.so: INPUT_PLUGIN_LINK = -Wl,--version-script=orientation/orientation-exports.map -lm
$(PLUGINDIR)/libcursor.so $(PLUGINDIR)/libmouse.so $(PLUGINDIR)/liborientation.so: INPUT_PLUGIN_CFLAGS = -Iinput-helper
$(PLUGINDIR)/libdevice-control.so: $(DEVICE_MANAGER) device-control/csd-device-control-plugin.c
$(PLUGINDIR)/libhousekeeping.so: $(wildcard housekeeping/csd-*.c housekeeping/csd-*.h)
$(PLUGINDIR)/libhousekeeping.so: INPUT_PLUGIN_LIBS = gio-unix-2.0
$(PLUGINDIR)/libhousekeeping.so: NOTIFY_LIB = libnotify
$(PLUGINDIR)/libkeyboard.so: $(wildcard keyboard/*.c keyboard/*.h)
$(PLUGINDIR)/libkeyboard.so: KEYBOARD_LIBS = libgnomekbdui libgnomekbd libxklavier
$(PLUGINDIR)/libmedia-keys.so: $(wildcard media-keys/*.c media-keys/*.h media-keys/cut-n-paste/*.c media-keys/cut-n-paste/*.h) media-keys/media-keys-exports.map $(INPUT_PLUGIN_COMMON)
$(PLUGINDIR)/libmedia-keys.so: INPUT_PLUGIN_LIBS = gio-unix-2.0 xi gudev-1.0 libcanberra libpulse libpulse-mainloop-glib
$(PLUGINDIR)/libmedia-keys.so: INPUT_PLUGIN_CFLAGS = -Iinput-helper -Imedia-keys/cut-n-paste -DHAVE_GUDEV -DCSD_EXPORT_TIMEZONE_ALIASES -DPACKAGE_VERSION='"4.0.4"'
$(PLUGINDIR)/libmedia-keys.so: INPUT_PLUGIN_LINK = -Wl,-soname,libmedia-keys.so -Wl,--version-script=media-keys/media-keys-exports.map -lm
$(PLUGINDIR)/libpower.so: $(filter-out %helper.c,$(wildcard power/*.c)) $(wildcard power/*.h) power/power-exports.map xrandr/gnome-rr.h $(INPUT_PLUGIN_COMMON) $(GNOME_DESKTOP_LIBRARY)
$(PLUGINDIR)/libpower.so: NOTIFY_LIB = libnotify
$(PLUGINDIR)/libpower.so: INPUT_PLUGIN_LIBS = gio-unix-2.0 xi xext gudev-1.0 upower-glib libcanberra-gtk3
$(PLUGINDIR)/libpower.so: INPUT_PLUGIN_CFLAGS = -Iinput-helper -Ixrandr -DCSD_EXPORT_TIMEZONE_ALIASES
$(PLUGINDIR)/libpower.so: INPUT_PLUGIN_LINK = -Wl,-soname,libpower.so -Wl,--version-script=power/power-exports.map -Wl,--allow-shlib-undefined "$(GNOME_DESKTOP_LIBRARY)" -lm
$(PLUGINDIR)/libprint-notifications.so: $(PRINT_MANAGER) print-notifications/csd-print-notifications-plugin.c print-notifications/csd-print-notifications-plugin.h
$(PLUGINDIR)/librfkill.so: $(wildcard rfkill/*.c rfkill/*.h) core/csd-desktop.h
$(PLUGINDIR)/librfkill.so: RFKILL_LIBS = gio-unix-2.0 gudev-1.0
$(PLUGINDIR)/libscreensaver-proxy.so: $(SCREENSAVER_MANAGER) screensaver-proxy/csd-screensaver-proxy-plugin.c screensaver-proxy/csd-screensaver-proxy-plugin.h
$(PLUGINDIR)/libxrandr.so: $(wildcard xrandr/*.c xrandr/*.h) xrandr/xrandr-exports.map $(INPUT_PLUGIN_COMMON) $(GNOME_DESKTOP_LIBRARY) $(WACOM_LIBRARY)
$(PLUGINDIR)/libxrandr.so: INPUT_PLUGIN_LIBS = xi upower-glib
$(PLUGINDIR)/libxrandr.so: INPUT_PLUGIN_CFLAGS = -Iinput-helper -DCSD_EXPORT_TIMEZONE_ALIASES $(shell pkg-config --cflags libwacom)
$(PLUGINDIR)/libxrandr.so: INPUT_PLUGIN_LINK = -Wl,--version-script=xrandr/xrandr-exports.map -Wl,--allow-shlib-undefined "$(GNOME_DESKTOP_LIBRARY)" "$(WACOM_LIBRARY)" -lm
$(PLUGINDIR)/libxsettings.so: $(wildcard xsettings/*.c xsettings/*.h) core/csd-desktop.h
$(PLUGINDIR)/libxsettings.so: INPUT_PLUGIN_LIBS = fontconfig
$(PLUGINDIR)/libxsettings.so: INPUT_PLUGIN_CFLAGS = -DGTK_MODULES_DIRECTORY='"/usr/lib/cdos-settings-daemon-3.0/gtk-modules/"'
$(PLUGINDIR)/libxsettings.so: INPUT_PLUGIN_LINK = -Wl,-soname,libxsettings.so
$(PLUGINDIR)/libsound.so: $(SOUND_MANAGER) sound/csd-sound-plugin.c sound/csd-sound-plugin.h
$(PLUGINDIR)/libsound.so $(LIBEXEC)/csd-test-sound: AUDIO_LIB = libpulse
$(PLUGINDIR)/libprint-notifications.so $(LIBEXEC)/csd-test-print-notifications: PRINT_CFLAGS = $(CUPS_CFLAGS)
$(PLUGINDIR)/libprint-notifications.so $(LIBEXEC)/csd-test-print-notifications: PRINT_LIBS = $(CUPS_LIBS)
$(PLUGINDIR)/libprint-notifications.so: NOTIFY_LIB = libnotify
$(PLUGINS): common/config.h common/cdos-settings-plugin.h $(CSD_LIBRARY) | $(PLUGINDIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -Icommon -Icore $(PRINT_CFLAGS) $(shell pkg-config --cflags $(GTK) gmodule-2.0 $(AUDIO_LIB) $(NOTIFY_LIB) $(KEYBOARD_LIBS) $(RFKILL_LIBS) $(INPUT_PLUGIN_LIBS)) $(INPUT_PLUGIN_CFLAGS) $(filter %.c,$^) \
	  $(LDFLAGS) -shared -fPIC -Wl,-z,defs -Wl,-rpath,'$$ORIGIN' -L"$(PLUGINDIR)" -l:libcsd.so $(PRINT_LIBS) $(shell pkg-config --libs $(GTK) gmodule-2.0 $(AUDIO_LIB) $(NOTIFY_LIB) $(KEYBOARD_LIBS) $(RFKILL_LIBS) $(INPUT_PLUGIN_LIBS)) $(INPUT_PLUGIN_LINK) -o "$@"

$(LIBEXEC)/csd-test-a11y-settings: $(A11Y_MANAGER) a11y-settings/test-a11y-settings.c
$(LIBEXEC)/csd-test-automount: $(AUTOMOUNT_MANAGER) automount/test-automount.c core/cdos-settings-session.h $(CSD_LIBRARY)
$(LIBEXEC)/csd-test-automount: TEST_FEATURES = x11
$(LIBEXEC)/csd-test-automount: TEST_LINK = -Wl,-rpath,'$$ORIGIN/../cdos-settings-daemon-3.0' -L"$(PLUGINDIR)" -l:libcsd.so
$(LIBEXEC)/csd-test-device-control: $(DEVICE_MANAGER) device-control/test-device-control.c
$(LIBEXEC)/csd-test-orientation: orientation/csd-orientation-manager.c orientation/csd-orientation-manager.h orientation/test-orientation.c
$(LIBEXEC)/csd-test-orientation: TEST_FEATURES = gudev-1.0
$(LIBEXEC)/csd-test-orientation: TEST_CPPFLAGS = -Iinput-helper
$(LIBEXEC)/csd-test-print-notifications: $(PRINT_MANAGER) print-notifications/test-print-notifications.c
$(LIBEXEC)/csd-test-screensaver-proxy: $(SCREENSAVER_MANAGER) screensaver-proxy/test-screensaver-proxy.c
$(LIBEXEC)/csd-test-sound: $(SOUND_MANAGER) sound/test-sound.c
$(LIBEXEC)/csd-test-timezone: timezone/test-timezone.c timezone/csd-datetime-manager.h $(PLUGINDIR)/libtimezone.so
$(LIBEXEC)/csd-test-timezone: TEST_LINK = -Wl,--allow-shlib-undefined -Wl,-rpath,'$$ORIGIN/../cdos-settings-daemon-3.0' -L"$(PLUGINDIR)" -l:libtimezone.so
$(filter-out $(LIBEXEC)/csd-test-xsettings,$(LINKED_TEST_TARGETS)): $(LIBEXEC)/csd-test-%: plugin-tests/test-linked-manager.c $(PLUGINDIR)/lib%.so
$(LINKED_TEST_TARGETS): MANAGER_PREFIX = csd_$(subst -,_,$*)
$(LIBEXEC)/csd-test-xsettings: plugin-tests/test-linked-manager.c $(PLUGINDIR)/libxsettings.so
$(LIBEXEC)/csd-test-xsettings: MANAGER_PREFIX = cdos_xsettings
$(LINKED_TEST_TARGETS): TEST_CPPFLAGS = -DMANAGER_PREFIX=$(MANAGER_PREFIX)
$(LINKED_TEST_TARGETS): TEST_LINK = -Wl,--allow-shlib-undefined -Wl,-rpath,'$$ORIGIN/../cdos-settings-daemon-3.0' \
                                   -L"$(PLUGINDIR)" -l:lib$*.so
$(PLUGIN_TESTS): $(LIBEXEC)/csd-test-%: common/config.h common/test-plugin.h | $(LIBEXEC)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -Wno-unused-parameter -Icommon -Icore $(TEST_CPPFLAGS) -DPLUGIN_NAME='"$*"' \
	  $(PRINT_CFLAGS) $(shell pkg-config --cflags gtk+-3.0 libnotify $(AUDIO_LIB) $(TEST_FEATURES)) $(filter %.c,$^) \
	  $(LDFLAGS) $(TEST_LINK) $(PRINT_LIBS) $(shell pkg-config --libs gtk+-3.0 libnotify $(AUDIO_LIB) $(TEST_FEATURES)) -o "$@"
