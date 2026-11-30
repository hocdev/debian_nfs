#include <gtk/gtk.h>
#include "gd/fd-rr-config.h"

#define FD_TYPE_RR_LABELER (fd_rr_labeler_get_type())
#define FD_RR_LABELER(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_RR_LABELER, FdRRLabeler))
#define FD_IS_RR_LABELER(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_RR_LABELER))

typedef struct {
    FdRRConfig *config;
    GtkWidget **windows;
    gint num_outputs;
    GdkRGBA *palette;
} FdRRLabelerPrivate;

typedef struct _FdRRLabeler {
    GObject parent_instance;
    FdRRLabelerPrivate *priv;
} FdRRLabeler;

typedef struct _FdRRLabelerClass {
    GObjectClass parent_class;
} FdRRLabelerClass;

enum {
    PROP_0,
    PROP_CONFIG
};

static const GdkRGBA default_palette[] = {
    { 0.78, 0.25, 0.25, 1.0 },
    { 0.25, 0.62, 0.35, 1.0 },
    { 0.25, 0.45, 0.78, 1.0 },
    { 0.78, 0.58, 0.20, 1.0 },
    { 0.58, 0.30, 0.72, 1.0 },
    { 0.20, 0.65, 0.68, 1.0 }
};

GType fd_rr_labeler_get_type(void);
G_DEFINE_TYPE_WITH_PRIVATE(FdRRLabeler, fd_rr_labeler, G_TYPE_OBJECT)

static void
fd_rr_labeler_dispose(GObject *object)
{
    FdRRLabeler *self = FD_RR_LABELER(object);
    if (self->priv->windows) {
        for (gint i = 0; i < self->priv->num_outputs; i++) {
            if (self->priv->windows[i])
                gtk_widget_destroy(self->priv->windows[i]);
        }
        g_free(self->priv->windows);
        self->priv->windows = NULL;
    }
    g_clear_object(&self->priv->config);
    g_free(self->priv->palette);
    self->priv->palette = NULL;
    G_OBJECT_CLASS(fd_rr_labeler_parent_class)->dispose(object);
}

static void
fd_rr_labeler_set_property(GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec)
{
    FdRRLabeler *self = FD_RR_LABELER(object);
    switch (prop_id) {
        case PROP_CONFIG:
            g_set_object(&self->priv->config, g_value_get_object(value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void
fd_rr_labeler_init(FdRRLabeler *self)
{
    self->priv = fd_rr_labeler_get_instance_private(self);
}

static void
fd_rr_labeler_class_init(FdRRLabelerClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = fd_rr_labeler_dispose;
    object_class->set_property = fd_rr_labeler_set_property;

    g_object_class_install_property(
        object_class, PROP_CONFIG,
        g_param_spec_object("config", "Configuration", "RandR configuration to label",
                            FD_TYPE_RR_CONFIG, G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_NICK | G_PARAM_STATIC_BLURB));
}

FdRRLabeler *
fd_rr_labeler_new(FdRRConfig *config)
{
    g_return_val_if_fail(FD_IS_RR_CONFIG(config), NULL);
    FdRRLabeler *self = g_object_new(FD_TYPE_RR_LABELER, "config", config, NULL);
    FdRROutputInfo **outputs = fd_rr_config_get_outputs(config);
    gint count = 0;
    if (outputs) {
        while (outputs[count] != NULL)
            count++;
    }
    self->priv->num_outputs = count;
    self->priv->palette = g_new0(GdkRGBA, count > 0 ? count : 1);
    for (gint i = 0; i < count; i++) {
        self->priv->palette[i] = default_palette[i % G_N_ELEMENTS(default_palette)];
    }
    return self;
}

void
fd_rr_labeler_hide(FdRRLabeler *labeler)
{
    g_return_if_fail(FD_IS_RR_LABELER(labeler));
    if (!labeler->priv->windows)
        return;
    for (gint i = 0; i < labeler->priv->num_outputs; i++) {
        if (labeler->priv->windows[i]) {
            gtk_widget_destroy(labeler->priv->windows[i]);
            labeler->priv->windows[i] = NULL;
        }
    }
}

void
fd_rr_labeler_get_rgba_for_output(FdRRLabeler *labeler, FdRROutputInfo *output, GdkRGBA *rgba_out)
{
    g_return_if_fail(FD_IS_RR_LABELER(labeler));
    g_return_if_fail(FD_IS_RR_OUTPUT_INFO(output));
    g_return_if_fail(rgba_out != NULL);

    *rgba_out = default_palette[0];
    if (!labeler->priv->config)
        return;
    FdRROutputInfo **outputs = fd_rr_config_get_outputs(labeler->priv->config);
    if (!outputs)
        return;
    for (gint i = 0; outputs[i] != NULL && i < labeler->priv->num_outputs; i++) {
        if (outputs[i] == output) {
            *rgba_out = labeler->priv->palette[i];
            return;
        }
    }
}
