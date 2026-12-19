# Profil BLE — Yesoul T3S Plus

> À remplir pendant la phase 0 (voir `docs/02-phase0-reconnaissance.md`).

## Identité
| Élément | Valeur |
|---|---|
| Nom annoncé | |
| Adresse BLE | |
| Firmware (Device Information 0x2A26, si présent) | |
| Date du test | |

## Services trouvés
| UUID service | Nom | Caractéristiques (UUID — propriétés) |
|---|---|---|
| | | |

## FTMS
| Élément | Valeur brute | Décodé |
|---|---|---|
| 0x2ACC Features | | machine = , target = |
| 0x2AD4 Speed Range | | min / max / pas |
| 0x2AD5 Incline Range | | min / max / pas |
| Flags typiques 0x2ACD | | |
| Pace sur 16 bits ? | | oui / non |
| Fréquence des notifications | | Hz |
| Notifications partielles (More Data) ? | | oui / non |

## Control Point (0x2AD9)
| Commande | Résultat | La courroie réagit ? | Remarques |
|---|---|---|---|
| Request Control `00` | | | |
| Start `07` | | | |
| Speed 2,0 `02 C8 00` | | | |
| Incline 1,0 `03 0A 00` | | | |
| Pause `08 02` | | | |
| Stop `08 01` | | | |

## Verdict
- [ ] Scénario A : FTMS + contrôle
- [ ] Scénario B : FTMS en lecture seule
- [ ] Scénario C : protocole propriétaire

## Notes
