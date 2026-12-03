#pragma once

// HTTP strežnik na portu 80:
//   GET  /     -> stanje (verzija, uptime, RSSI, starost podatkov)
//   POST /ota  -> nov firmware (.bin) v telesu, glava X-OTA-Token
void ota_server_start();
// -1 = ni posodobitve, sicer 0..100
int ota_progress();
// Ob zagonu nove verzije: potrdi jo, ko pride na WiFi; sicer vrni prejšnjo.
void ota_confirm_or_rollback_async();
