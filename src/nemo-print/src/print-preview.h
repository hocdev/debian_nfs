/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NEMO_PRINT_PREVIEW_H
#define NEMO_PRINT_PREVIEW_H

#include <gtk/gtk.h>

void nemo_print_connect_preview (GtkPrintOperation *operation, GtkPageSetup **preview_setup);

#endif
