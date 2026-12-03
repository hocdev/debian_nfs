#ifndef __CDOS_INPUT_METHOD_H__
#define __CDOS_INPUT_METHOD_H__

#include <clutter/clutter.h>

#define CDOS_TYPE_INPUT_METHOD cdos_input_method_get_type ()

G_DECLARE_FINAL_TYPE (CdosInputMethod, cdos_input_method, CDOS, INPUT_METHOD, ClutterInputMethod)

ClutterInputMethod *cdos_input_method_new (void);
GType cdos_input_method_fcitx_get_type (void);
ClutterInputMethod *cdos_input_method_fcitx_new (void);

ClutterInputMethod *cdos_input_method_get (void);

#endif // __CDOS_INPUT_METHOD_H__
