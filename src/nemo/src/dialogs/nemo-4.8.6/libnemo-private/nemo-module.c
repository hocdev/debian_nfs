/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 8; tab-width: 8 -*- */
/*
 *  nemo-module.h - Interface to nemo extensions
 * 
 *  Copyright (C) 2003 Novell, Inc.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Library General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 51 Franklin Street, Suite 500, MA 02110-1335, USA.
 *
 *  Author: Dave Camp <dave@ximian.com>
 * 
 */

#include <config.h>
#include "nemo-module.h"
#include <libnemo-private/nemo-global-preferences.h>

#include <eel/eel-debug.h>

static GList *module_objects;
static GList *builtin_objects;
/* Registered GTypes keep callbacks in these libraries for the life of Nemo. */
static GHashTable *loaded_modules;
static gboolean refreshing;

G_DEFINE_TYPE (NemoModule, nemo_module, G_TYPE_TYPE_MODULE);

static gboolean
nemo_module_load (GTypeModule *gmodule)
{
	NemoModule *module;
	
	module = NEMO_MODULE (gmodule);
	
	module->library = g_module_open (module->path, G_MODULE_BIND_LAZY | G_MODULE_BIND_LOCAL);

	if (!module->library) {
		g_warning ("%s", g_module_error ());
		return FALSE;
	}

	if (!g_module_symbol (module->library,
			      "nemo_module_initialize",
			      (gpointer *)&module->initialize) ||
	    !g_module_symbol (module->library,
			      "nemo_module_shutdown",
			      (gpointer *)&module->shutdown) ||
	    !g_module_symbol (module->library,
			      "nemo_module_list_types",
			      (gpointer *)&module->list_types)) {

		g_warning ("%s", g_module_error ());
		g_module_close (module->library);
		
		return FALSE;
	}

	module->initialize (gmodule);
	
	return TRUE;
}

static void
nemo_module_unload (GTypeModule *gmodule)
{
	NemoModule *module;
	
	module = NEMO_MODULE (gmodule);
	
	module->shutdown ();
	
	g_module_close (module->library);
	
	module->initialize = NULL;
	module->shutdown = NULL;
	module->list_types = NULL;
}

static void
nemo_module_finalize (GObject *object)
{
	NemoModule *module;
	
	module = NEMO_MODULE (object);

	g_free (module->path);
	
	G_OBJECT_CLASS (nemo_module_parent_class)->finalize (object);
}

static void
nemo_module_init (NemoModule *module)
{
}

static void
nemo_module_class_init (NemoModuleClass *class)
{
	G_OBJECT_CLASS (class)->finalize = nemo_module_finalize;
	G_TYPE_MODULE_CLASS (class)->load = nemo_module_load;
	G_TYPE_MODULE_CLASS (class)->unload = nemo_module_unload;
}

static gboolean
module_is_selected (GType type)
{
    gchar **disabled_list = g_settings_get_strv (nemo_plugin_preferences, NEMO_PLUGIN_PREFERENCES_DISABLED_EXTENSIONS);

    gboolean ret = TRUE;
    guint i = 0;

    for (i = 0; i < g_strv_length (disabled_list); i++) {
        if (g_strcmp0 (disabled_list[i], g_type_name (type)) == 0)
            ret = FALSE;
    }

    g_strfreev (disabled_list);
    return ret;
}

static GList *
find_module_object (GList *objects, GType type)
{
    for (GList *item = objects; item != NULL; item = item->next) {
        if (G_OBJECT_TYPE (item->data) == type) {
            return item;
        }
    }
    return NULL;
}

static void
add_module_objects (NemoModule *module, GList **previous)
{
    const GType *types;
    int num_types;

    module->list_types (&types, &num_types);
    for (int i = 0; i < num_types && types[i] != 0; i++) {
        GType type = types[i];

        if (!module_is_selected (type) ||
            find_module_object (module_objects, type) != NULL ||
            find_module_object (builtin_objects, type) != NULL) {
            continue;
        }

        GList *old = find_module_object (*previous, type);
        if (old != NULL) {
            *previous = g_list_remove_link (*previous, old);
            module_objects = g_list_concat (old, module_objects);
        } else {
            module_objects = g_list_prepend (module_objects, g_object_new (type, NULL));
        }
    }
}

static NemoModule *
get_module (const char *filename)
{
    NemoModule *module = g_hash_table_lookup (loaded_modules, filename);

    if (module != NULL) {
        return module;
    }

    module = g_object_new (NEMO_TYPE_MODULE, NULL);
    module->path = g_strdup (filename);

    if (!g_type_module_use (G_TYPE_MODULE (module))) {
        g_object_unref (module);
        return NULL;
    }

    g_hash_table_insert (loaded_modules, g_strdup (filename), module);
    return module;
}

static void
free_module_objects (void)
{
    g_list_free_full (g_steal_pointer (&module_objects), g_object_unref);
    g_list_free_full (g_steal_pointer (&builtin_objects), g_object_unref);
}

void
nemo_module_refresh (void)
{
    g_autoptr(GDir) directory = NULL;
    GList *previous;
    const char *name;

    if (refreshing) {
        return;
    }
    refreshing = TRUE;
    previous = g_steal_pointer (&module_objects);

    if (loaded_modules == NULL) {
        loaded_modules = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
    }

    directory = g_dir_open (NEMO_EXTENSIONDIR, 0, NULL);
    if (directory != NULL) {
        while ((name = g_dir_read_name (directory)) != NULL) {
            if (!g_str_has_suffix (name, "." G_MODULE_SUFFIX)) {
                continue;
            }
            g_autofree char *filename = g_build_filename (NEMO_EXTENSIONDIR, name, NULL);
            NemoModule *module = get_module (filename);

            if (module != NULL) {
                add_module_objects (module, &previous);
            }
        }
    }

    g_list_free_full (previous, g_object_unref);
    refreshing = FALSE;
}

void
nemo_module_setup (void)
{
    static gboolean initialized;

    if (!initialized) {
        initialized = TRUE;
        nemo_module_refresh ();
        eel_debug_call_at_shutdown (free_module_objects);
    }
}

GList *
nemo_module_get_extensions_for_type (GType type)
{
    GList *extensions = NULL;
    GList *lists[] = { module_objects, builtin_objects };

    for (guint i = 0; i < G_N_ELEMENTS (lists); i++) {
        for (GList *item = lists[i]; item != NULL; item = item->next) {
            if (G_TYPE_CHECK_INSTANCE_TYPE (item->data, type)) {
                extensions = g_list_prepend (extensions, g_object_ref (item->data));
            }
        }
    }

    return extensions;
}

void
nemo_module_extension_list_free (GList *extensions)
{
	GList *l, *next;
	
	for (l = extensions; l != NULL; l = next) {
		next = l->next;
		g_object_unref (l->data);
	}
	g_list_free (extensions);
}

void
nemo_module_add_type (GType type)
{
    builtin_objects = g_list_prepend (builtin_objects, g_object_new (type, NULL));
}
