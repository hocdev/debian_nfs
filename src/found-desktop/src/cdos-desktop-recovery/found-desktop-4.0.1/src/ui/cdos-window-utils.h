
#include <clutter/clutter.h>
#include <meta/window.h>


/*公有函数定义*/

GList *cdos_create_window_clone (MetaWindow *metaWindow,
                                 gfloat width,
                                 gfloat height,
                                 gboolean withTransients,
                                 gboolean withPositions);
