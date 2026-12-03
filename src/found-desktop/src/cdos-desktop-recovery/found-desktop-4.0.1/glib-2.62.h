#ifndef __GLIB_2_62_PATCH__
#define __GLIB_2_62_PATCH__

#include <glib.h>

#if GLIB_VERSION_MAX_ALLOWED < (G_ENCODE_VERSION (2, 62))

void g_clear_signal_handler (gulong *handler_id_ptr, gpointer instance);

#define g_clear_signal_handler(handler_id_ptr, instance)            \
  do {                                                    \
    G_STATIC_ASSERT (sizeof *(handler_id_ptr) == sizeof (gulong));  \
    gulong _handler_id = *(handler_id_ptr);                         \
    if (_handler_id > 0 )                                           \
      {                                                             \
          g_signal_handler_disconnect ((instance), _handler_id);    \
          *(handler_id_ptr) = 0;                                    \
      }                                                             \
  } while(0)


#endif

#endif // __GLIB_2_62_PATCH__
