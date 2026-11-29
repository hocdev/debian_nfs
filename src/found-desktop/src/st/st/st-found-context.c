#include "st-found-context.h"

static GQuark
ui_root_key (void)
{
  return g_quark_from_static_string ("st-ui-root");
}

static void
on_root_destroy (ClutterActor *actor,
                 ClutterStage *stage)
{
  if (g_object_get_qdata (G_OBJECT (stage), ui_root_key ()) == actor)
    g_object_set_qdata (G_OBJECT (stage), ui_root_key (), NULL);
}

ClutterActor *
st_get_ui_root (ClutterStage *stage)
{
  g_return_val_if_fail (CLUTTER_IS_STAGE (stage), NULL);

  ClutterActor *root = g_object_get_qdata (G_OBJECT (stage), ui_root_key ());
  return root != NULL ? root : CLUTTER_ACTOR (stage);
}

void
st_set_ui_root (ClutterStage *stage, ClutterActor *container)
{
  g_return_if_fail (CLUTTER_IS_STAGE (stage));
  g_return_if_fail (CLUTTER_IS_ACTOR (container));

  ClutterActor *old = g_object_get_qdata (G_OBJECT (stage), ui_root_key ());
  if (old == container)
    return;
  if (old != NULL)
    g_signal_handlers_disconnect_by_func (old, on_root_destroy, stage);
  g_signal_connect_object (container, "destroy", G_CALLBACK (on_root_destroy), stage, 0);
  g_object_set_qdata_full (G_OBJECT (stage), ui_root_key (), g_object_ref (container),
                           g_object_unref);
}

GSettings *
_st_get_cdos_settings (void)
{
  static gsize settings;
  if (g_once_init_enter (&settings))
    g_once_init_leave (&settings, (gsize) g_settings_new ("org.cdos"));
  return (GSettings *) settings;
}
