/* -*- Mode: C; indent-tabs-mode: nil; c-basic-offset: 4; tab-width: 4 -*- */
/*
 * ccm-debug.c
 * Copyright (C) Nicolas Bruguier 2007-2011 <gandalfn@club-internet.fr>
 *
 * cairo-compmgr is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * cairo-compmgr is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/* addr2line.c -- convert addresses to line number and function name
 Copyright 1997, 1998, 1999, 2000, 2001, 2002 Free Software Foundation, Inc.
 Contributed by Ulrich Lauther <Ulrich.Lauther@mchp.siemens.de>

 This file was part of GNU Binutils.

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2, or (at your option)
 any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.  */

#include "config.h"

#include "cdos-debug.h"
#define HAVE_DEBUG 1

int debug_call = 0;
int debug_mode = 0;

#ifndef __SW64__

#ifndef __USE_GNU
#define __USE_GNU
#endif

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <execinfo.h>

#include <dlfcn.h>
#include <link.h>

#include <time.h>
#include <unistd.h>

/* 150 isn't special; it's just an arbitrary non-ASCII char value.  */
#define OPTION_DEMANGLER (150)
#ifndef false
#define false 0
#endif
#ifndef true
#define true 1
#endif

void
cdos_backtrace (void)
{
	return ;
}

#else
void
cdos_backtrace (void)
{
}
#endif // __SW64__

/**
 * trace.log
 * https://balau82.wordpress.com/2010/10/06/trace-and-profile-function-calls-with-gcc/
 */
/*
#define HAVE_TRACE 0
#if HAVE_TRACE
#define TRACE_FILE "trace.log"

static FILE *fp_trace = NULL;

void __attribute__((constructor))
trace_begin ()
{
    if ((fp_trace = fopen (TRACE_FILE, "w")) == NULL)
    {
        printf ("open %s error.\n", TRACE_FILE);
        return;
    }
}

void __attribute__((destructor))
trace_end ()
{
    if (fp_trace)
        fclose (fp_trace);
}

#define NUM_ITEMS 20
struct syms_cache {
    void *ptr;
    char *name;
}cache[NUM_ITEMS] = {
    {NULL, NULL}
};

static int current_index = -1;

static int find_cache (const void *func)
{
    int i;
    for (i = current_index; i >= 0; i--)
    {
        if (cache[i].ptr == func)
            return i;
    }
    return i;
}

void __attribute__((no_instrument_function))
__cyg_profile_func_enter (void *func, void *caller)
{
    if (debug_call == 0)
        return;
    else if (debug_call == 1)
    {
        if (fp_trace != NULL)
            fprintf (fp_trace, "e %p %p %lu\n", func, caller, time (NULL));
    }
    else if (debug_call == 2)
    {
        void *arr[2];
        arr[0] = func;
        arr[1] = caller;
        char **strings;
        strings = cdos_backtrace_symbols (arr, 2);
        fprintf (fp_trace, "func: %s\n\tcaller: %s %lu\n", strings[0], strings[1], time (NULL));
    }
    else if (debug_call == 3)
    {
        int i = find_cache (func);
        if (i > 0)
        {
            fprintf (fp_trace, "> time: %.3f, func: %s\n",
                    (double)clock()/CLOCKS_PER_SEC*1000, cache[i].name);
        }
        else {
            void *arr[1];
            arr[0] = func;
            char **strings;
            strings = cdos_backtrace_symbols (arr, 1);
            fprintf (fp_trace, "> time: %.3f, func: %s\n",
                    (double)clock()/CLOCKS_PER_SEC*1000, strings[0]);
            if (current_index < NUM_ITEMS - 1)
            {
                i = current_index + 1;
                cache[i].ptr = func;
                cache[i].name = strings[0];
                current_index = i;
            }
        }
        fflush (fp_trace);
    }
}

void __attribute__((no_instrument_function))
__cyg_profile_func_exit (void *func, void *caller)
{
    if (debug_call == 0)
        return;
    if (debug_call == 1)
    {
      if (fp_trace != NULL)
        fprintf (fp_trace, "x %p %p %lu\n", func, caller, time (NULL));
    }
    else if (debug_call == 3)
    {
        clock_t end = clock();
        int i = find_cache (func);
        if (i > 0)
        {
            fprintf (fp_trace, "< time: %.3f, func: %s\n",
                    (double)end/CLOCKS_PER_SEC * 1000, cache[i].name);
            cache[i].ptr = NULL;
            cache[i].name = NULL;
            if (i == current_index)
                current_index -= 1;
        }
        else {
            void *arr[1];
            arr[0] = func;
            char **strings;
            strings = cdos_backtrace_symbols (arr, 1);
            fprintf (fp_trace, "< time: %.3f, func: %s\n",
                (double)end/CLOCKS_PER_SEC*1000, strings[0]);
        }
        fflush (fp_trace);
    }
}
#endif
*/
