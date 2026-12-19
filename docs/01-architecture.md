# 01 — Architecture

## Vue d'ensemble
```
┌──────────────┐  FTMS 0x1826            ┌──────────────────────────────────────┐
│ Yesoul       │  notify 0x2ACD  ───────►│ FtmsClient (BLE central)             │
│ T3S Plus     │  indicate 0x2AD9 ◄──────│   └─► StateStore g_state              │
└──────────────┘  write 0x2AD9           │                                      │
                                         │ SafetyGovernor ◄── WebUi / Mqtt      │ phase 2-3
                                         │                ◄── FtmsProxy         │ phase 3
┌──────────────┐  RSC 0x1814             │                                      │
│ Garmin       │◄── notify 0x2A53 ───────│ RscServer (BLE peripheral)           │
└──────────────┘                         └──────────────────────────────────────┘
                                                 XIAO ESP32-C6
```

## Modules

| Module | Emplacement | Rôle | Phase |
|---|---|---|---|
| `ftms` | `lib/protocol` | Décodage Treadmill Data, Features, Ranges, encodage du Control Point | ✅ |
| `rsc` | `lib/protocol` | Encodage RSC Measurement | ✅ |
| `StrideModel`, `DistanceTracker` | `lib/protocol` | Cadence et foulée estimées, distance monotone | ✅ |
| `SafetyGovernor` | `lib/protocol` | Clamp de plage et de pas, confirmation locale, perte de lien | ✅ |
| `StateStore` | `src/` | État partagé thread-safe | ✅ |
| `FtmsClient` | `src/ble` | Scan, connexion, souscriptions, reconnexion, écritures de contrôle | 1–2 |
| `RscServer` | `src/ble` | Footpod pour la montre | 1 |
| `WebUi` | `src/web` | UI locale (WebSocket) + API REST | 2 |
| `FtmsProxy` | `src/ble` | Serveur FTMS qui relaie l'état du tapis et transmet les commandes | 3 |
| `Mqtt` | `src/net` | Autodiscovery Home Assistant | 3 |

## Choix techniques
- **PlatformIO + Arduino-ESP32 3.x (fork pioarduino) + NimBLE-Arduino 2.x.** Le C6 exige le core 3.x. Si la compatibilité NimBLE pose problème, on se rabat sur ESP-IDF 5.x avec esp-nimble-cpp, qui offre la même API.
- **Couche protocole sans dépendance** : tout ce qui est logique (décodage, sécurité, modèles) vit dans `lib/protocol` et se teste sur PC.
- **Un seul fil logique** : les callbacks NimBLE écrivent dans `g_state`, et `loop()` lit des snapshots. Pas de travail lourd dans les callbacks.
- **Radio partagée** : BLE central, BLE périphérique et Wi-Fi utilisent la même radio 2,4 GHz. On arrête le scan pendant `connect()` et on garde un advertising RSC à intervalle modéré (~100–200 ms) jusqu'à ce que la montre se connecte.

## Machine à états de FtmsClient
```
Idle → Scanning ──match FTMS──► Connecting ──ok──► Discovering ──subs ok──► Ready
          ▲                         │fail              │fail                   │ disconnect /
          └──────── Backoff (1 s → 30 s) ◄─────────────┴───────────────────────┘ watchdog 5 s
```

## Sécurité (phase 2+)
| Règle | Mécanisme |
|---|---|
| Vitesse ∈ [1, 14] km/h, inclinaison ∈ [0, 10] % | `SafetyGovernor::clamp*` |
| Pas max 2 km/h et 2 % par commande | `max_*_step` |
| Pas de start à distance sans action physique | `noteLocalConfirm()` (bouton BOOT) + fenêtre de 30 s |
| Perte du client de contrôle → pause | `heartbeat()` + `linkLost()` (5 s) |
| Perte du tapis → plus aucune commande, footpod à 0 | `FtmsClient` watchdog |
| La clé de sécurité physique du tapis reste prioritaire | matériel, rien à coder |

## Limites assumées
- **L'inclinaison n'arrive pas sur la montre** via RSC. Les solutions sont un data field Connect IQ (phase 4) ou la synchro Zwift.
- La cadence et la foulée envoyées à Garmin sont **estimées**, puisque le tapis ne compte pas les pas.
- Probablement un seul client BLE sur le tapis : l'app Yesoul ne pourra pas se connecter tant que SoulStride est branché. Le proxy de la phase 3 contourne ça pour les apps standards.
