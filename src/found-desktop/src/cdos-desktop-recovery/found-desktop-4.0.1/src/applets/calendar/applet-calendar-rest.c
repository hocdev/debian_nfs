/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "applet-calendar-rest.h"

#include <json-glib/json-glib.h>

typedef struct
{
    GHashTable *years;
} AppletCalendarRestPrivate;

struct _AppletCalendarRest
{
    GObject parent;
    AppletCalendarRestPrivate *priv;
};

G_DEFINE_TYPE_WITH_PRIVATE (AppletCalendarRest, applet_calendar_rest, G_TYPE_OBJECT)

static void
applet_calendar_rest_finalize (GObject *object)
{
    AppletCalendarRest *self = APPLET_CALENDAR_REST (object);
    g_hash_table_unref (self->priv->years);
    G_OBJECT_CLASS (applet_calendar_rest_parent_class)->finalize (object);
}

static void
applet_calendar_rest_class_init (AppletCalendarRestClass *klass)
{
    G_OBJECT_CLASS (klass)->finalize = applet_calendar_rest_finalize;
}

static void
applet_calendar_rest_init (AppletCalendarRest *self)
{
    self->priv = applet_calendar_rest_get_instance_private (self);
    self->priv->years = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL,
                                              (GDestroyNotify) json_object_unref);
}

static JsonObject *
lookup_year (AppletCalendarRest *self, gint year)
{
    gpointer key = GINT_TO_POINTER (year);
    JsonObject *object = g_hash_table_lookup (self->priv->years, key);

    if (object)
        return object;

    g_autofree gchar *filename =
        g_strdup_printf (CDOS_DATADIR "/data/holiday/data_%d.json", year);
    g_autoptr(JsonParser) parser = json_parser_new ();

    if (!json_parser_load_from_file (parser, filename, NULL))
        return NULL;

    JsonNode *root = json_parser_get_root (parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT (root))
        return NULL;

    object = json_node_dup_object (root);
    g_hash_table_insert (self->priv->years, key, object);
    return object;
}

gint
applet_calendar_rest_is_rest_day (AppletCalendarRest *self, GDateTime *date)
{
    g_return_val_if_fail (APPLET_IS_CALENDAR_REST (self), -1);
    g_return_val_if_fail (date != NULL, -1);

    JsonObject *year = lookup_year (self, g_date_time_get_year (date));
    if (!year)
        return -1;

    gchar month[3], day[3];
    g_snprintf (month, sizeof month, "%d", g_date_time_get_month (date));
    g_snprintf (day, sizeof day, "%d", g_date_time_get_day_of_month (date));

    JsonNode *month_node = json_object_get_member (year, month);
    if (!month_node || !JSON_NODE_HOLDS_OBJECT (month_node))
        return -1;

    JsonNode *day_node = json_object_get_member (json_node_get_object (month_node), day);
    if (!day_node || !JSON_NODE_HOLDS_VALUE (day_node) ||
        json_node_get_value_type (day_node) != G_TYPE_INT64)
        return -1;

    gint64 value = json_node_get_int (day_node);
    return value >= G_MININT && value <= G_MAXINT ? (gint) value : -1;
}
