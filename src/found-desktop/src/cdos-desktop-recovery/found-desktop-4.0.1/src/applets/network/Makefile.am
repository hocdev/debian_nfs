CDOS_APPLETS_DIR=${HOME}/.cdos/applets/
moduledir=$(CDOS_APPLETS_DIR)

network_la_CPPFLAGS=@CINNAMON_CFLAGS@ -I$(top_srcdir)/src -I$(top_srcdir)/src/ui/ -DG_LOG_DOMAIN=\"Applet-NM\"

network_la_CFLAGS   = -fPIC
network_la_SOURCES  = applet-nm-device.c	\
					applet-nm-device-wired.c \
					applet-nm-hash-table.c	\
					applet-nm-message-tray-source.c \
					applet-nm-wired-section-title-menu-item.c \
					applet-nm-wireless-section-menu-item.c \
					applet-nm-device-wireless.c \
					applet-nm-menu-item.c \
					applet-nm.c

network_la_LDFLAGS  = -module -avoid-version -no-undefined
network_la_LIBADD   = $(CLUTTER_LIBS) \
						-lnm-glib \
						-lnm-util

module_LTLIBRARIES = network.la

# post-install hook to remove the .la and .a files we are not interested in
# (There is no way to stop libtool generating static libs locally, and we
# cannot do this globally because of libmuffin-private.so).
#install-exec-hook:
#	-rm $(moduledir)/*.a
#	-rm $(moduledir)/*.la

# Since we removed the .la file, 'make uninstall' doesn't work properly,
# since it counts on libtool to remove the .la files, so just kill the
# .so file manually.
uninstall-local:
	-rm -f $(moduledir)/network.so
