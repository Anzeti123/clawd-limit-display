#pragma once
#include <stdint.h>

// Zadnji podatki o limitih, kot jih pošlje Pi.
struct UsageData {
  bool valid = false;        // vsaj en veljaven paket prejet
  float s5h = -1;            // 5h session, porabljeno v %
  int32_t s5hResetS = -1;    // sekunde do reseta ob prejemu
  float w7d = -1;            // tedensko, porabljeno v %
  int32_t w7dResetS = -1;    // sekunde do reseta ob prejemu
  uint32_t rxMs = 0;         // čas prejema (ms od zagona)
  int32_t bridgeAgeS = -1;   // starost podatkov na Pi-ju ob pošiljanju
  char model[24] = "";       // opcijsko: trenutni model (prazno = skrij)
};

uint32_t now_ms();
