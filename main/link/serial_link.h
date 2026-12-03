#pragma once
#include "model/usage.h"

// Zažene task, ki bere vrstice JSON z vgrajenega USB (Pi -> ESP), npr.:
// {"s5h":34,"s5h_reset_s":8100,"w7d":12,"w7d_reset_s":259200,"age_s":40}
// Na vsako vrstico odgovori "ok" ali "err".
void serial_link_start();

// Skopira zadnje prejete podatke (varno med taski).
void serial_link_get(UsageData &out);
