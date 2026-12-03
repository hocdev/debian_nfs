/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
#ifndef __CDOS_EMBEDDED_WINDOW_PRIVATE_H__
#define __CDOS_EMBEDDED_WINDOW_PRIVATE_H__

#include "cdos-embedded-window.h"
#include "cdos-gtk-embed.h"

void _cdos_embedded_window_set_actor (CdosEmbeddedWindow *window, CdosGtkEmbed *embed);

void _cdos_embedded_window_allocate (CdosEmbeddedWindow *window, int x, int y, int width, int height);

void _cdos_embedded_window_map (CdosEmbeddedWindow *window);
void _cdos_embedded_window_unmap (CdosEmbeddedWindow *window);

#endif /* __CDOS_EMBEDDED_WINDOW_PRIVATE_H__ */
