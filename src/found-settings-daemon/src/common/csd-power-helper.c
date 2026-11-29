/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stddef.h>

#include "csd-power-backend.h"

void csd_power_suspend (void)
{
    cdos_settings_run_power_action ("Suspend", "CanSuspend", "S3");
}

void csd_power_poweroff (void)
{
    cdos_settings_run_power_action ("PowerOff", NULL, NULL);
}

void csd_power_hibernate (void)
{
    cdos_settings_run_power_action ("Hibernate", "CanHibernate", "S4");
}
