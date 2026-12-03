#include "config.h"
#include "cdos-license.h"

#include <gio/gio.h>
#include <json-glib/json-glib.h>

#define LICENSE_NAME "com.vos.license"
#define LICENSE_PATH "/com/vos/license/Info"
#define LICENSE_INTERFACE "com.vos.license.Info"

typedef struct _CdosLicenseClass
{
    GObjectClass parent_class;
} CdosLicenseClass;

typedef struct
{
    gchar *name;
    GDBusConnection *connection;
    gchar *owner;
    guint watch_id;
    guint subscription;
    guint serial;
    gint status;
} CdosLicensePrivate;

struct _CdosLicense
{
    GObject parent_instance;
    CdosLicensePrivate *priv;
};

typedef struct
{
    CdosLicense *license;
    guint serial;
} LicenseQuery;

G_DEFINE_TYPE_WITH_PRIVATE (CdosLicense, cdos_license, G_TYPE_OBJECT)

static guint changed_signal;

static void
license_status_received (GObject *source, GAsyncResult *result, gpointer data)
{
    LicenseQuery *query = data;
    CdosLicense *self = query->license;
    CdosLicensePrivate *priv = self->priv;
    g_autoptr(GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, NULL);

    if (reply && query->serial == priv->serial)
    {
        const gchar *json;
        g_variant_get (reply, "(&s)", &json);
        g_autoptr(JsonParser) parser = json_parser_new ();
        if (json_parser_load_from_data (parser, json, -1, NULL))
        {
            JsonNode *root = json_parser_get_root (parser);
            if (root && JSON_NODE_HOLDS_OBJECT (root))
            {
                JsonNode *state = json_object_get_member (json_node_get_object (root), "state");
                if (state && json_node_get_value_type (state) == G_TYPE_INT64)
                {
                    gint64 status = json_node_get_int (state);
                    if (status >= G_MININT && status <= G_MAXINT && status != priv->status)
                    {
                        priv->status = status;
                        g_signal_emit (self, changed_signal, 0, priv->status);
                    }
                }
            }
        }
    }

    g_object_unref (self);
    g_free (query);
}

static void
request_status (CdosLicense *self)
{
    CdosLicensePrivate *priv = self->priv;
    LicenseQuery *query = g_new (LicenseQuery, 1);
    query->license = g_object_ref (self);
    query->serial = ++priv->serial;
    g_dbus_connection_call (priv->connection, priv->owner, LICENSE_PATH, LICENSE_INTERFACE,
                            "GetLicenseStatus", g_variant_new ("(s)", priv->name),
                            G_VARIANT_TYPE ("(s)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                            license_status_received, query);
}

static void
license_changed (GDBusConnection *connection, const gchar *sender,
                 const gchar *path, const gchar *interface, const gchar *signal,
                 GVariant *parameters, gpointer data)
{
    CdosLicense *self = data;
    const gchar *name;
    if (g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(s)")))
    {
        g_variant_get (parameters, "(&s)", &name);
        if (self->priv->connection == connection && g_strcmp0 (name, self->priv->name) == 0)
            request_status (self);
    }
}

static void
clear_owner (CdosLicense *self)
{
    CdosLicensePrivate *priv = self->priv;
    priv->serial++;
    if (priv->subscription)
    {
        g_dbus_connection_signal_unsubscribe (priv->connection, priv->subscription);
        priv->subscription = 0;
    }
    g_clear_object (&priv->connection);
    g_clear_pointer (&priv->owner, g_free);
}

static void
license_appeared (GDBusConnection *connection, const gchar *name,
                  const gchar *owner, gpointer data)
{
    CdosLicense *self = data;
    CdosLicensePrivate *priv = self->priv;
    clear_owner (self);
    priv->connection = g_object_ref (connection);
    priv->owner = g_strdup (owner);
    priv->subscription = g_dbus_connection_signal_subscribe (connection, owner, LICENSE_INTERFACE,
        "licenseSuccess", LICENSE_PATH, NULL, G_DBUS_SIGNAL_FLAGS_NONE, license_changed, self, NULL);
    request_status (self);
}

static void
license_vanished (GDBusConnection *connection, const gchar *name, gpointer data)
{
    clear_owner (data);
}

static void
cdos_license_dispose (GObject *object)
{
    CdosLicense *self = (CdosLicense *) object;
    g_clear_handle_id (&self->priv->watch_id, g_bus_unwatch_name);
    clear_owner (self);
    G_OBJECT_CLASS (cdos_license_parent_class)->dispose (object);
}

static void
cdos_license_finalize (GObject *object)
{
    CdosLicense *self = (CdosLicense *) object;
    g_free (self->priv->name);
    G_OBJECT_CLASS (cdos_license_parent_class)->finalize (object);
}

static void
cdos_license_class_init (CdosLicenseClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS (klass);
    object_class->dispose = cdos_license_dispose;
    object_class->finalize = cdos_license_finalize;
    changed_signal = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT);
}

static void
cdos_license_init (CdosLicense *self)
{
    CdosLicensePrivate *priv = self->priv = cdos_license_get_instance_private (self);
    g_autofree gchar *contents = NULL;

    priv->status = 1;
    if (g_file_get_contents ("/etc/licenses.d/os", &contents, NULL, NULL))
    {
        gchar *newline = strchr (contents, '\n');
        if (newline)
            *newline = '\0';
    }
    priv->name = g_strdup (contents && *contents ? contents : "os");
    priv->watch_id = g_bus_watch_name (G_BUS_TYPE_SYSTEM, LICENSE_NAME, G_BUS_NAME_WATCHER_FLAGS_NONE,
                                     license_appeared, license_vanished, self, NULL);
}

CdosLicense *
cdos_license_get_default (void)
{
    static CdosLicense *default_license;

    if (!default_license)
        default_license = g_object_new (cdos_license_get_type (), NULL);

    return default_license;
}

gint
cdos_license_get_status (CdosLicense *license)
{
    g_return_val_if_fail (G_TYPE_CHECK_INSTANCE_TYPE (license, cdos_license_get_type ()), 1);
    return license->priv->status;
}
