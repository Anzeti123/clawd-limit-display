#pragma once
#include "model/usage.h"

void ui_create();
// Pokliči periodično (npr. 4x na sekundo): osveži številke, odštevanje in stanje povezave.
// otaPct: -1 = ni posodobitve, sicer 0..100
void ui_update(const UsageData &d, bool wifiUp, int otaPct);
