#pragma once

// Assinatura ECDSA P-256 e HTTPS sao obrigatorios no OTA (SEC-12 / SEC-23).
// Desligar so em testes dedicados, nunca no firmware de producao.
#ifndef OTA_SIGNING_ENABLED_VALUE
#define OTA_SIGNING_ENABLED_VALUE 1
#endif

#if OTA_SIGNING_ENABLED_VALUE
// Gerado por smart-home/scripts/dev/ota_signed_release.py export-header (fora do Git).
// Sem ele o build falha de proposito: nao existe fallback para OTA sem assinatura.
#include "OtaSigningKey.h"
#endif

constexpr bool OTA_SIGNING_ENABLED = OTA_SIGNING_ENABLED_VALUE != 0;
