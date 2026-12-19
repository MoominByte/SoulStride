# 03 — Protocoles BLE (octet par octet)

Tout est en **little-endian**. Implémenté dans `lib/protocol/src/ftms.*` et `rsc.*`.

## FTMS — Fitness Machine Service `0x1826` (le tapis est serveur)

| UUID | Nom | Propriétés | Usage |
|---|---|---|---|
| 0x2ACC | Fitness Machine Feature | R | 2 × uint32 : features machine, features de consigne |
| 0x2ACD | Treadmill Data | N | Données en temps réel |
| 0x2AD3 | Training Status | R/N | optionnel |
| 0x2AD4 | Supported Speed Range | R | min, max, pas (uint16, 0,01 km/h) |
| 0x2AD5 | Supported Inclination Range | R | min, max (sint16, 0,1 %), pas (uint16, 0,1 %) |
| 0x2AD9 | Fitness Machine Control Point | W + I | Commandes |
| 0x2ADA | Fitness Machine Status | N | Événements (démarré, arrêté, consigne changée…) |

### Treadmill Data (0x2ACD)
`flags uint16`, puis les champs **dans l'ordre des bits** :

| Bit | Présent si | Champ(s) | Type | Résolution |
|---|---|---|---|---|
| 0 | **bit = 0** (inversé) | Instantaneous Speed | uint16 | 0,01 km/h |
| 1 | 1 | Average Speed | uint16 | 0,01 km/h |
| 2 | 1 | Total Distance | **uint24** | 1 m |
| 3 | 1 | Inclination + Ramp Angle | sint16 + sint16 | 0,1 % / 0,1° |
| 4 | 1 | Elevation Gain + / − | uint16 + uint16 | 0,1 m |
| 5 | 1 | Instantaneous Pace | uint8 (parfois uint16) | 0,1 km/min |
| 6 | 1 | Average Pace | uint8 (parfois uint16) | 0,1 km/min |
| 7 | 1 | Energy total / heure / minute | uint16 + uint16 + uint8 | kcal |
| 8 | 1 | Heart Rate | uint8 | bpm |
| 9 | 1 | MET | uint8 | 0,1 |
| 10 | 1 | Elapsed Time | uint16 | s |
| 11 | 1 | Remaining Time | uint16 | s |
| 12 | 1 | Force on Belt + Power | sint16 + sint16 | N / W |

Exemple : `0C 04 20 03 D2 04 00 37 00 1F 00 58 02` → 8,00 km/h, 1234 m, 5,5 %, 3,1°, 600 s.

### Control Point (0x2AD9)
Il faut **activer l'indication avant d'écrire**. La séquence obligatoire commence par `Request Control`.

| Op | Commande | Paramètre | Exemple |
|---|---|---|---|
| 0x00 | Request Control | — | `00` |
| 0x01 | Reset | — | `01` |
| 0x02 | Set Target Speed | uint16, 0,01 km/h | 8,5 km/h → `02 52 03` |
| 0x03 | Set Target Inclination | sint16, 0,1 % | −1,5 % → `03 F1 FF` |
| 0x07 | Start or Resume | — | `07` |
| 0x08 | Stop or Pause | uint8 : 01 stop, 02 pause | `08 02` |

Réponse par indication : `80 <op demandée> <résultat>`. Résultat : 01 success, 02 not supported, 03 invalid parameter, 04 operation failed, 05 control not permitted.

## RSC — Running Speed and Cadence `0x1814` (SoulStride est serveur)

| UUID | Nom | Propriétés | Valeur SoulStride |
|---|---|---|---|
| 0x2A53 | RSC Measurement | N | ~1 Hz |
| 0x2A54 | RSC Feature | R | `0x0007` (foulée + distance + statut marche/course) |
| 0x2A5D | Sensor Location | R | `0x02` (dans la chaussure) |

Appearance GAP : `0x0441` (Running Walking Sensor, In-Shoe).

### RSC Measurement (0x2A53)
| Champ | Type | Résolution | Condition |
|---|---|---|---|
| Flags | uint8 | bit0 foulée, bit1 distance, bit2 course (1) / marche (0) | toujours |
| Instantaneous Speed | uint16 | 1/256 m/s | toujours |
| Instantaneous Cadence | uint8 | pas/min | toujours |
| Stride Length | uint16 | 0,01 m | bit0 |
| Total Distance | uint32 | 0,1 m | bit1 |

Exemple : 10,8 km/h, 170 pas/min, 1,06 m, 1234,5 m, course → `07 00 03 AA 6A 00 39 30 00 00`.

## Conversion utile
- km/h → RSC : `round(kmh / 3.6 × 256)`
- foulée (m) = (km/h × 1000 / 60) / cadence
