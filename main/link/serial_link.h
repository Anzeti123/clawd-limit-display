#pragma once

// USB serial (vgrajen USB-JTAG): sprejema JSON vrstice od Pi-ja, odgovori "ok"/"err".
// Ostane kot rezervni kanal, če je figura priklopljena na Pi s kablom.
void serial_link_start();
