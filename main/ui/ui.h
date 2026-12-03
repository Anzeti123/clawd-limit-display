#pragma once
#include "model/usage.h"

void ui_create();
// Pokliči periodično (npr. 4x na sekundo): osveži številke in odštevanje.
void ui_update(const UsageData &d);
