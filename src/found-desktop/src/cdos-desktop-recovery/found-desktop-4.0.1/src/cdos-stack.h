/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
#ifndef __CDOS_STACK_H__
#define __CDOS_STACK_H__

#include "st.h"

#define CDOS_TYPE_STACK (cdos_stack_get_type ())
G_DECLARE_FINAL_TYPE (CdosStack, cdos_stack, CDOS, STACK, StWidget)

#endif /* __CDOS_STACK_H__ */
