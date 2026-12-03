#ifndef __CDOS_CONFIRM_DIALOG_H__
#define __CDOS_CONFIRM_DIALOG_H__

#include "st.h"

#define CDOS_TYPE_CONFIRM_DIALOG cdos_confirm_dialog_get_type()
G_DECLARE_FINAL_TYPE (CdosConfirmDialog, cdos_confirm_dialog, CDOS, CONFIRM_DIALOG, StWidget)

CdosConfirmDialog *cdos_confirm_dialog_new (const char *title, const char *body);

#endif // __CDOS_CONFIRM_DIALOG_H__
