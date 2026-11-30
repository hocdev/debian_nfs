/* gnome-rr-output-info.c
 * -*- c-basic-offset: 4 -*-
 *
 * Copyright 2010 Giovanni Campagna
 *
 * This file is part of the Gnome Desktop Library.
 *
 * The Gnome Desktop Library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * The Gnome Library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public
 * License along with the Gnome Desktop Library; see the file COPYING.LIB.  If not,
 * write to the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

#ifndef FD_DESKTOP_USE_UNSTABLE_API
#define FD_DESKTOP_USE_UNSTABLE_API
#endif

#include <config.h>

#include "fd-rr-config.h"

#include "fd-rr-private.h"

G_DEFINE_TYPE_WITH_PRIVATE (FdRROutputInfo, fd_rr_output_info, G_TYPE_OBJECT)

static void
fd_rr_output_info_init (FdRROutputInfo *self)
{
    self->priv = fd_rr_output_info_get_instance_private (self);

    self->priv->name = NULL;
    self->priv->on = FALSE;
    self->priv->rotation = FD_RR_ROTATION_0;
    self->priv->display_name = NULL;
    self->priv->connector_type = NULL;
}

static void
fd_rr_output_info_finalize (GObject *gobject)
{
    FdRROutputInfo *self = FD_RR_OUTPUT_INFO (gobject);

    g_free (self->priv->name);
    g_free (self->priv->display_name);
    g_free (self->priv->connector_type);
    g_free (self->priv->product);
    g_free (self->priv->serial);
    g_free (self->priv->vendor);

    G_OBJECT_CLASS (fd_rr_output_info_parent_class)->finalize (gobject);
}

static void
fd_rr_output_info_class_init (FdRROutputInfoClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

    gobject_class->finalize = fd_rr_output_info_finalize;
}

/**
 * fd_rr_output_info_get_name:
 *
 * Returns: (transfer none): the output name
 */
char *fd_rr_output_info_get_name (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), NULL);

    return self->priv->name;
}

/**
 * fd_rr_output_info_is_active:
 *
 * Returns: whether there is a CRTC assigned to this output (i.e. a signal is being sent to it)
 */
gboolean fd_rr_output_info_is_active (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FALSE);

    return self->priv->on;
}

void fd_rr_output_info_set_active (FdRROutputInfo *self, gboolean active)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    self->priv->on = active;
}

static void fd_rr_output_info_get_tiled_geometry (FdRROutputInfo *self,
                                                     int *x,
                                                     int *y,
                                                     int *width,
                                                     int *height)
{
    FdRROutputInfo **outputs;
    gboolean active;
    int i;
    guint ht, vt;
    int total_w = 0, total_h = 0;

    outputs = fd_rr_config_get_outputs (self->priv->config);

    /*
     * iterate over all the outputs from 0,0 -> h,v
     * find the output for each tile,
     * if it is the 0 tile, store the x/y offsets.
     * if the tile is active, add the tile to the total w/h
     * for the output if the tile is in the 0 row or 0 column.
     */
    for (ht = 0; ht < self->priv->tile.max_horiz_tiles; ht++)
    {
        for (vt = 0; vt < self->priv->tile.max_vert_tiles; vt++)
        {
            for (i = 0; outputs[i]; i++)
            {
                FdRRTile *this_tile = &outputs[i]->priv->tile;

                if (!outputs[i]->priv->is_tiled)
                    continue;

                if (this_tile->group_id != self->priv->tile.group_id)
                    continue;

                if (this_tile->loc_horiz != ht ||
                    this_tile->loc_vert != vt)
                    continue;

                if (vt == 0 && ht == 0)
                {
                    if (x)
                        *x = outputs[i]->priv->x;
                    if (y)
                        *y = outputs[i]->priv->y;
                }

                active = fd_rr_output_info_is_active (outputs[i]);
                if (!active)
                    continue;

                if (this_tile->loc_horiz == 0)
                    total_h += outputs[i]->priv->height;

                if (this_tile->loc_vert == 0)
                    total_w += outputs[i]->priv->width;
            }
        }
    }

    if (width)
        *width = total_w;
    if (height)
        *height = total_h;
}

/**
 * fd_rr_output_info_get_geometry:
 * @self: a #FdRROutputInfo
 * @x: (out) (allow-none):
 * @y: (out) (allow-none):
 * @width: (out) (allow-none):
 * @height: (out) (allow-none):
 *
 * Get the geometry for the monitor connected to the specified output.
 * If the monitor is a tiled monitor, it returns the geometry for the complete monitor.
 */
void fd_rr_output_info_get_geometry (FdRROutputInfo *self, int *x, int *y, int *width, int *height)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    if (self->priv->is_tiled)
    {
        fd_rr_output_info_get_tiled_geometry (self, x, y, width, height);
        return;
    }

    if (x)
	*x = self->priv->x;
    if (y)
	*y = self->priv->y;
    if (width)
	*width = self->priv->width;
    if (height)
	*height = self->priv->height;
}

static void fd_rr_output_info_set_tiled_geometry (FdRROutputInfo *self, int x, int y, int width, int height)
{
    FdRROutputInfo **outputs;
    gboolean primary_tile_only = FALSE;
    guint ht, vt;
    int i, x_off;

    primary_tile_only = TRUE;

    if (width == self->priv->total_tiled_width &&
        height == self->priv->total_tiled_height)
        primary_tile_only = FALSE;

    outputs = fd_rr_config_get_outputs (self->priv->config);
    /*
     * iterate over all the outputs from 0,0 -> h,v
     * find the output for each tile,
     * if only the primary tile is being set, disable
     * the non-primary tiles, and set the output up
     * for tile 0 only.
     * if all tiles are being set, then store the
     * dimensions for this tile, and increase the offsets.
     * y_off is reset per column of tiles,
     * addx is incremented for the first row of tiles
     * to set the correct x offset.
     */
    x_off = 0;
    for (ht = 0; ht < self->priv->tile.max_horiz_tiles; ht++)
    {
        int y_off = 0;
        int addx = 0;
        for (vt = 0; vt < self->priv->tile.max_vert_tiles; vt++)
        {
            for (i = 0; outputs[i]; i++)
            {
                FdRRTile *this_tile = &outputs[i]->priv->tile;

                if (!outputs[i]->priv->is_tiled)
                    continue;

                if (this_tile->group_id != self->priv->tile.group_id)
                    continue;

                if (this_tile->loc_horiz != ht ||
                    this_tile->loc_vert != vt)
                    continue;

                /* for primary tile only configs turn off non-primary
                   tiles - turn them on for tiled ones */
                if (ht != 0 || vt != 0)
                {
                    if (self->priv->on == FALSE)
                        outputs[i]->priv->on = FALSE;
                    else
                        outputs[i]->priv->on = !primary_tile_only;
                }

                if (primary_tile_only)
                {
                        if (ht == 0 && vt == 0)
                        {
                            outputs[i]->priv->x = x;
                            outputs[i]->priv->y = y;
                            outputs[i]->priv->width = width;
                            outputs[i]->priv->height = height;
                        }
                }
                else
                {
                    outputs[i]->priv->x = x + x_off;
                    outputs[i]->priv->y = y + y_off;
                    outputs[i]->priv->width = this_tile->width;
                    outputs[i]->priv->height = this_tile->height;

                    y_off += this_tile->height;
                    if (vt == 0)
                        addx = this_tile->width;
                }
            }
        }
        x_off += addx;
    }
}

/**
 * fd_rr_output_info_set_geometry:
 * @self: a #FdRROutputInfo
 * @x: x offset for monitor
 * @y: y offset for monitor
 * @width: monitor width
 * @height: monitor height
 *
 * Set the geometry for the monitor connected to the specified output.
 * If the monitor is a tiled monitor, it sets the geometry for the complete monitor.
 */

void fd_rr_output_info_set_geometry (FdRROutputInfo *self, int x, int y, int width, int height)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    if (self->priv->is_tiled)
    {
        fd_rr_output_info_set_tiled_geometry (self, x, y, width, height);
        return;
    }
    self->priv->x = x;
    self->priv->y = y;
    self->priv->width = width;
    self->priv->height = height;
}

int fd_rr_output_info_get_refresh_rate (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), 0);

    return self->priv->rate;
}

void fd_rr_output_info_set_refresh_rate (FdRROutputInfo *self, int rate)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    self->priv->rate = rate;
}

FdRRRotation fd_rr_output_info_get_rotation (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FD_RR_ROTATION_0);

    return self->priv->rotation;
}

static void fd_rr_output_info_set_tiled_rotation (FdRROutputInfo *self, FdRRRotation rotation)
{
    FdRROutputInfo **outputs;
    int x_off;
    int base_x = 0, base_y = 0;
    guint ht, vt;
    int i;

    outputs = fd_rr_config_get_outputs (self->priv->config);
    x_off = 0;
    /*
     * iterate over all the outputs from 0,0 -> h,v
     * find the output for each tile,
     * for all tiles set the rotation,
     * for the 0 tile use the base X/Y offsets
     * for non-0 tile, rotate the offsets of each
     * tile so things display correctly.
     */
    for (ht = 0; ht < self->priv->tile.max_horiz_tiles; ht++)
    {
        int y_off = 0;
        int addx = 0;
        for (vt = 0; vt < self->priv->tile.max_vert_tiles; vt++)
        {
            for (i = 0; outputs[i] != NULL; i++)
            {
                FdRRTile *this_tile = &outputs[i]->priv->tile;
                int new_x, new_y;

                if (!outputs[i]->priv->is_tiled)
                    continue;

                if (this_tile->group_id != self->priv->tile.group_id)
                    continue;

                if (this_tile->loc_horiz != ht ||
                    this_tile->loc_vert != vt)
                    continue;

                /* set tile rotation */
                outputs[i]->priv->rotation = rotation;

                /* for non-zero tiles - change the offsets */
                if (ht == 0 && vt == 0)
                {
                    base_x = outputs[i]->priv->x;
                    base_y = outputs[i]->priv->y;
                }
                else
                {
                    if ((rotation & FD_RR_ROTATION_90) || (rotation & FD_RR_ROTATION_270))
                    {
                        new_x = base_x + y_off;
                        new_y = base_y + x_off;
                    }
                    else
                    {
                        new_x = base_x + x_off;
                        new_y = base_y + y_off;
                    }
                    outputs[i]->priv->x = new_x;
                    outputs[i]->priv->y = new_y;
                    outputs[i]->priv->width = this_tile->width;
                    outputs[i]->priv->height = this_tile->height;
                }

                y_off += this_tile->height;
                if (vt == 0)
                    addx = this_tile->width;
            }
        }
        x_off += addx;
    }
}

void fd_rr_output_info_set_rotation (FdRROutputInfo *self, FdRRRotation rotation)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    if (self->priv->is_tiled)
    {
        fd_rr_output_info_set_tiled_rotation (self, rotation);
        return;
    }
    self->priv->rotation = rotation;
}

gboolean fd_rr_output_info_supports_rotation (FdRROutputInfo *self, FdRRRotation rotation)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FALSE);

    return (self->priv->available_rotations & rotation);
}

/**
 * fd_rr_output_info_is_connected:
 *
 * Returns: whether the output is physically connected to a monitor
 */
gboolean fd_rr_output_info_is_connected (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FALSE);

    return self->priv->connected;
}

/**
 * fd_rr_output_info_get_vendor:
 * @self: a #FdRROutputInfo
 */
const char *
fd_rr_output_info_get_vendor (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), NULL);

    return self->priv->vendor;
}

const char *
fd_rr_output_info_get_product (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), NULL);

    return self->priv->product;
}

const char *
fd_rr_output_info_get_serial (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), NULL);

    return self->priv->serial;
}

double fd_rr_output_info_get_aspect_ratio (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), 0);

    return self->priv->aspect;
}

/**
 * fd_rr_output_info_get_display_name:
 *
 * Returns: (transfer none): the display name of this output
 */
char *fd_rr_output_info_get_display_name (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), NULL);

    return self->priv->display_name;
}

gboolean fd_rr_output_info_get_primary (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FALSE);

    return self->priv->primary;
}

void fd_rr_output_info_set_primary (FdRROutputInfo *self, gboolean primary)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    self->priv->primary = primary;
}

int fd_rr_output_info_get_preferred_width (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), 0);

    return self->priv->pref_width;
}

int fd_rr_output_info_get_preferred_height (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), 0);

    return self->priv->pref_height;
}

gboolean fd_rr_output_info_get_underscanning (FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FALSE);

    return self->priv->underscanning;
}

void fd_rr_output_info_set_underscanning (FdRROutputInfo *self,
                                             gboolean underscanning)
{
    g_return_if_fail (FD_IS_RR_OUTPUT_INFO (self));

    self->priv->underscanning = underscanning;
}

/**
 * fd_rr_output_info_is_primary_tile
 * @self: a #FdRROutputInfo
 *
 * Returns: %TRUE if the specified output is connected to
 * the primary tile of a monitor or to an untiled monitor,
 * %FALSE if the output is connected to a secondary tile.
 */
gboolean fd_rr_output_info_is_primary_tile(FdRROutputInfo *self)
{
    g_return_val_if_fail (FD_IS_RR_OUTPUT_INFO (self), FALSE);

    if (!self->priv->is_tiled)
        return TRUE;

    if (self->priv->tile.loc_horiz == 0 &&
        self->priv->tile.loc_vert == 0)
        return TRUE;

    return FALSE;
}
