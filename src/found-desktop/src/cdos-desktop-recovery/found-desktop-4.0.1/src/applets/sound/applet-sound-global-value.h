//
// Created by cdos on 16-5-10.
//

#ifndef __APPLET_SOUND_GLOBAL_VALUE_H__
#define __APPLET_SOUND_GLOBAL_VALUE_H__

#include "glib/gtypes.h"

const gchar *ICON_PATH = "/usr/share/cdos-de/theme";
const guint VOLUME_NOTIFY_ID = 1;
const guint ICON_SIZE = 28;

/*length:33*/
gchar *compatiable_players[] = {"clementine",       "mpd",           "exaile",       "banshee",    "rhythmbox",
                                "rhythmbox3",       "pragha",        "quodlibet",    "guayadeque", "amarok",
                                "googlemusicframe", "xbmc",          "noise",        "xnoise",     "gmusicbrowser",
                                "spotify",          "audacious",     "vlc",          "beatbox",    "songbird",
                                "pithos",           "gnome-mplayer", "nuvolaplayer", "qmmp",       "deadbeef",
                                "smplayer",         "tomahawk",      "potamus",      "musique",    "bmp",
                                "atunes",           "muine",         "xmms"};

/*length:15*/
gchar *support_seek_back[] = {"clementine",
                              "banshee",
                              "rhythmbox",
                              "rhythmbox3",
                              "pragha",
                              "quodlibet",
                              "amarok",
                              "xnoise",
                              "gmusicbrowser",
                              "spotify",
                              "vlc",
                              "gnome-mplayer",
                              "qmmp",
                              "deadbeef",
                              "audacious"};

/* dummy vars for translation
 * FIXME
 * let x = _("Playing");
 * x = _("Paused");
 * x = _("Stopped");
 *
 */

#endif //__APPLET_SOUND_GLOBAL_VALUE_H__
