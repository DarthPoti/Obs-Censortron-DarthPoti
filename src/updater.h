/* Censortron by DarthPoti - actualizador integrado
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
/* Compara versiones "1.2.3" (acepta "v" delante). <0, 0, >0 */
int censortron_version_compare(const char *a, const char *b);
bool censortron_is_prerelease(const char *v);
void censortron_updater_init(void);
void censortron_updater_shutdown(void);
