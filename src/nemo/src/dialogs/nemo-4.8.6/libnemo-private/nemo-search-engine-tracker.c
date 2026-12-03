/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 8; tab-width: 8 -*- */
/*
 * Copyright (C) 2005 Mr Jamie McCracken
 *
 * Nemo is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * Nemo is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program; see the file COPYING.  If not,
 * write to the Free Software Foundation, Inc., 51 Franklin Street - Suite 500,
 * Boston, MA 02110-1335, USA.
 *
 * Author: Jamie McCracken <jamiemcc@gnome.org>
 *
 */

#include <config.h>
#include "nemo-search-engine-tracker.h"
#include <gmodule.h>
#include <string.h>
#include <gio/gio.h>

#include <libtracker-sparql/tracker-sparql.h>

typedef struct {
	NemoSearchEngineTracker *engine;
	GCancellable *cancellable;
	TrackerSparqlCursor *cursor;
	gboolean show_hidden;
} TrackerSearch;

struct NemoSearchEngineTrackerDetails {
	TrackerSparqlConnection *connection;
	NemoQuery *query;
	TrackerSearch *active;
};

typedef NemoSearchEngineTrackerDetails NemoSearchEngineTrackerPrivate;

NemoSearchEngineTracker *current_tracker;

G_DEFINE_TYPE_WITH_PRIVATE (NemoSearchEngineTracker,
                            nemo_search_engine_tracker,
                            NEMO_TYPE_SEARCH_ENGINE)

static void
append_literal (GString *sparql, const char *text)
{
	g_autofree char *escaped = tracker_sparql_escape_string (text);

	g_string_append_printf (sparql, "\"%s\"", escaped);
}

static void
append_date (GString *sparql, const char *operator, GDateTime *date)
{
	g_autoptr (GDateTime) utc = g_date_time_to_utc (date);
	g_autofree char *formatted = g_date_time_format (utc, "%Y-%m-%dT%H:%M:%SZ");

	g_string_append_printf (sparql, " && ?mtime %s ", operator);
	append_literal (sparql, formatted);
	g_string_append (sparql, "^^xsd:dateTime");
}

static GString *
build_sparql (NemoQuery *query)
{
	g_autofree char *text = nemo_query_get_text (query);
	g_autofree char *location = nemo_query_get_location (query);
	g_autoptr (GPtrArray) dates = nemo_query_get_date_range (query);
	g_autoptr (GPtrArray) sizes = nemo_query_get_size_range (query);
	GList *types = nemo_query_get_mime_types (query);
	gboolean content = nemo_query_get_method_type (query) == NEMO_QUERY_CONTENT;
	gboolean has_text = text != NULL && *text != '\0';
	gboolean has_dates = dates != NULL && dates->len >= 2;
	gboolean has_sizes = sizes != NULL && sizes->len >= 2;
	GString *sparql = g_string_new ("SELECT DISTINCT nie:url(?urn) WHERE { "
	                                "?urn a nfo:FileDataObject ; tracker:available true");

	if (types != NULL) {
		g_string_append (sparql, " ; nie:mimeType ?mime");
	}
	if (has_dates) {
		g_string_append (sparql, " ; nfo:fileLastModified ?mtime");
	}
	if (has_sizes) {
		g_string_append (sparql, " ; nfo:fileSize ?size");
	}
	if (content && has_text) {
		for (char *p = text; *p != '\0'; p++) {
			if (*p == '"') {
				*p = ' ';
			}
		}
		g_autofree char *phrase = g_strdup_printf ("\"%s\"*", text);
		g_string_append (sparql, " ; fts:match ");
		append_literal (sparql, phrase);
	}

	g_string_append (sparql, " . FILTER (true");
	if (location != NULL) {
		g_autofree char *prefix = g_str_has_suffix (location, "/") ?
			g_strdup (location) : g_strconcat (location, "/", NULL);
		g_string_append (sparql, " && fn:starts-with(nie:url(?urn), ");
		append_literal (sparql, prefix);
		g_string_append_c (sparql, ')');
	}
	if (!content && has_text) {
		g_autofree char *lower = g_utf8_strdown (text, -1);
		g_string_append (sparql, " && fn:contains(fn:lower-case(nfo:fileName(?urn)), ");
		append_literal (sparql, lower);
		g_string_append_c (sparql, ')');
	}
	if (types != NULL) {
		g_string_append (sparql, " && (");
		for (GList *type = types; type != NULL; type = type->next) {
			if (type != types) {
				g_string_append (sparql, " || ");
			}
			g_string_append (sparql, "?mime = ");
			append_literal (sparql, type->data);
		}
		g_string_append_c (sparql, ')');
		g_list_free_full (types, g_free);
	}
	if (has_dates) {
		append_date (sparql, ">=", g_ptr_array_index (dates, 0));
		append_date (sparql, "<=", g_ptr_array_index (dates, 1));
	}
	if (has_sizes) {
		g_string_append_printf (sparql, " && ?size >= %" G_GOFFSET_FORMAT " && ?size <= %" G_GOFFSET_FORMAT,
		                        (goffset) g_ptr_array_index (sizes, 0),
		                        (goffset) g_ptr_array_index (sizes, 1));
	}

	g_string_append (sparql, content && has_text ?
	                 ") } ORDER BY DESC(fts:rank(?urn)) ASC(nie:url(?urn))" :
	                 ") } ORDER BY DESC(nie:url(?urn))");
	return sparql;
}

static void
tracker_search_done (TrackerSearch *search, const GError *error)
{
	NemoSearchEngineTracker *tracker = search->engine;
	if (tracker->details->active == search) {
		tracker->details->active = NULL;
		if (current_tracker == tracker) {
			current_tracker = NULL;
		}
		if (error != NULL) {
			nemo_search_engine_error (NEMO_SEARCH_ENGINE (tracker), error->message);
		} else {
			nemo_search_engine_finished (NEMO_SEARCH_ENGINE (tracker));
		}
	}

	g_clear_object (&search->cursor);
	g_object_unref (search->cancellable);
	g_object_unref (tracker);
	g_free (search);
}

static void
cursor_callback (GObject *object, GAsyncResult *result, gpointer data)
{
	TrackerSearch *search = data;
	g_autoptr (GError) error = NULL;
	gboolean next = tracker_sparql_cursor_next_finish (search->cursor, result, &error);
	(void) object;

	if (!next || g_cancellable_is_cancelled (search->cancellable)) {
		tracker_search_done (search, error);
		return;
	}

	const char *uri = tracker_sparql_cursor_get_string (search->cursor, 0, NULL);
	if (uri != NULL) {
		g_autoptr (GFile) file = g_file_new_for_uri (uri);
		g_autofree char *name = g_file_get_basename (file);
		if (search->show_hidden || name == NULL || (name[0] != '.' && !g_str_has_suffix (name, "~"))) {
			GList hit = { (gpointer) uri, NULL, NULL };

			nemo_search_engine_hits_added (NEMO_SEARCH_ENGINE (search->engine), &hit);
		}
	}

	if (g_cancellable_is_cancelled (search->cancellable)) {
		tracker_search_done (search, NULL);
	} else {
		tracker_sparql_cursor_next_async (search->cursor, search->cancellable, cursor_callback, search);
	}
}

static void
query_callback (GObject *object, GAsyncResult *result, gpointer data)
{
	TrackerSearch *search = data;
	g_autoptr (GError) error = NULL;

	search->cursor = tracker_sparql_connection_query_finish (TRACKER_SPARQL_CONNECTION (object), result, &error);
	if (search->cursor == NULL || g_cancellable_is_cancelled (search->cancellable)) {
		tracker_search_done (search, error);
	} else {
		tracker_sparql_cursor_next_async (search->cursor, search->cancellable, cursor_callback, search);
	}
}

static void
nemo_search_engine_tracker_start (NemoSearchEngine *engine)
{
	NemoSearchEngineTracker *tracker = NEMO_SEARCH_ENGINE_TRACKER (engine);
	if (tracker->details->active != NULL || tracker->details->query == NULL) {
		return;
	}

	g_autoptr (GString) sparql = build_sparql (tracker->details->query);
	TrackerSearch *search = g_new0 (TrackerSearch, 1);
	search->engine = g_object_ref (tracker);
	search->cancellable = g_cancellable_new ();
	search->show_hidden = nemo_query_get_show_hidden (tracker->details->query);
	tracker->details->active = search;
	current_tracker = tracker;

	tracker_sparql_connection_query_async (tracker->details->connection, sparql->str,
	                                       search->cancellable, query_callback, search);
}

static void
nemo_search_engine_tracker_stop (NemoSearchEngine *engine)
{
	NemoSearchEngineTracker *tracker = NEMO_SEARCH_ENGINE_TRACKER (engine);
	TrackerSearch *search = tracker->details->active;
	tracker->details->active = NULL;
	if (current_tracker == tracker) {
		current_tracker = NULL;
	}
	if (search != NULL) {
		g_cancellable_cancel (search->cancellable);
	}
}

static void
nemo_search_engine_tracker_set_query (NemoSearchEngine *engine, NemoQuery *query)
{
	NemoSearchEngineTracker *tracker = NEMO_SEARCH_ENGINE_TRACKER (engine);
	g_set_object (&tracker->details->query, query);
}

static void
finalize (GObject *object)
{
	NemoSearchEngineTracker *tracker = NEMO_SEARCH_ENGINE_TRACKER (object);
	g_clear_object (&tracker->details->query);
	g_clear_object (&tracker->details->connection);
	G_OBJECT_CLASS (nemo_search_engine_tracker_parent_class)->finalize (object);
}

static void
nemo_search_engine_tracker_class_init (NemoSearchEngineTrackerClass *class)
{
	NemoSearchEngineClass *engine_class = NEMO_SEARCH_ENGINE_CLASS (class);
	G_OBJECT_CLASS (class)->finalize = finalize;
	engine_class->set_query = nemo_search_engine_tracker_set_query;
	engine_class->start = nemo_search_engine_tracker_start;
	engine_class->stop = nemo_search_engine_tracker_stop;
}

static void
nemo_search_engine_tracker_init (NemoSearchEngineTracker *engine)
{
	engine->details = nemo_search_engine_tracker_get_instance_private (engine);
}

static gboolean
tracker_service_available (void)
{
	const char *service = "org.freedesktop.Tracker1";
	g_autoptr (GDBusConnection) bus = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, NULL);
	if (bus == NULL) {
		return FALSE;
	}

	g_autoptr (GVariant) owner = g_dbus_connection_call_sync (bus, "org.freedesktop.DBus",
		"/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
		g_variant_new ("(s)", service), G_VARIANT_TYPE ("(b)"), G_DBUS_CALL_FLAGS_NONE,
		1000, NULL, NULL);
	gboolean has_owner = FALSE;
	if (owner != NULL) {
		g_variant_get (owner, "(b)", &has_owner);
	}
	if (has_owner) {
		return TRUE;
	}

	g_autoptr (GVariant) activatable = g_dbus_connection_call_sync (bus, "org.freedesktop.DBus",
		"/org/freedesktop/DBus", "org.freedesktop.DBus", "ListActivatableNames",
		NULL, G_VARIANT_TYPE ("(as)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL);
	if (activatable == NULL) {
		return FALSE;
	}

	g_autofree const char **names = NULL;
	g_variant_get (activatable, "(^a&s)", &names);
	return g_strv_contains (names, service);
}

NemoSearchEngine *
nemo_search_engine_tracker_new (void)
{
	if (!tracker_service_available ()) {
		return NULL;
	}

	g_autoptr (GError) error = NULL;
	TrackerSparqlConnection *connection = tracker_sparql_connection_get (NULL, &error);
	if (connection == NULL) {
		g_warning ("Could not establish a connection to Tracker: %s",
		           error != NULL ? error->message : "no connection");
		return NULL;
	}

	NemoSearchEngineTracker *engine = g_object_new (NEMO_TYPE_SEARCH_ENGINE_TRACKER, NULL);
	engine->details->connection = connection;
	return NEMO_SEARCH_ENGINE (engine);
}
