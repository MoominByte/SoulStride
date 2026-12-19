# Profil BLE — Yesoul T3S Plus

> Phase 0, menée le 2026-12-19 depuis un PC Windows (bleak) avec `tools/ftms_probe.py`.
> Données brutes : `gatt-dump.json`, `treadmill-data-log.jsonl`.

## Identité
| Élément | Valeur |
|---|---|
| Nom annoncé | `YS_T3SPLUS_13439` (le suffixe est probablement la fin du numéro de série) |
| Adresse BLE | `C8:85:41:17:DE:86` |
| Modèle (0x2A24) | `T3SPLUS` |
| N° de série (0x2A25) | `TT3SPLUSAK01F913439` |
| Firmware (0x2A26) | `132` |
| Matériel (0x2A27) | `SDC_T3PLUS_MAIN_V3.00` |
| Logiciel (0x2A28) | `V1.3.2_250701` |
| Fabricant (0x2A29) | `YESOUL` |
| Date du test | 2026-12-19 |

Le service 0x1826 apparaît dans l'advertising : un scan filtré sur FTMS suffit pour trouver le tapis.

## Services trouvés
| UUID service | Nom | Caractéristiques (UUID — propriétés) |
|---|---|---|
| 0x1801 | Generic Attribute | 0x2A05 — indicate |
| 0x1800 | Generic Access | 0x2A00, 0x2A01, 0x2AA6 — read |
| 0x1826 | Fitness Machine | 0x2ACC R · 0x2ACD N · 0x2AD3 R/N · 0x2AD4 R · 0x2AD5 R · 0x2AD9 W/I · 0x2ADA N · `d18d2c10-c44c-11e8-a355-529269fb1459` W |
| 0x180A | Device Information | 0x2A23…0x2A29 — read |
| 0xFFF0 | Propriétaire | FFF2, FFF6, FFF8, FFF9 — R/W/N (FFF9 contient « has WiFi ») |
| 0xFF00 | Propriétaire | FF01 — read (`1c 14 00 00`) |

La caractéristique 128 bits `d18d2c10-…` du service FTMS est en écriture seule et son rôle est inconnu. On ne l'utilise pas.

## FTMS
| Élément | Valeur brute | Décodé |
|---|---|---|
| 0x2ACC Features | machine `0x0000124C`, target `0x00000003` | machine : distance totale, inclinaison, pace (annoncé mais jamais envoyé), énergie, temps écoulé. Target : vitesse et inclinaison |
| 0x2AD4 Speed Range | | 1,0 / 14,0 / 0,1 km/h |
| 0x2AD5 Incline Range | | 0 / 10 / **1 %** (pas entier) |
| Flags typiques 0x2ACD | `0x068D` et `0x2000` | voir ci-dessous |
| Pace sur 16 bits ? | — | **sans objet** : le tapis n'envoie jamais de pace (bits 5 et 6 jamais à 1) |
| Fréquence des notifications | 2 notifications par seconde, envoyées ensemble | 1 Hz par enregistrement |
| Notifications partielles (More Data) ? | | **oui**, chaque enregistrement est réparti sur deux notifications |

### Les deux notifications de 0x2ACD (chaque seconde)
1. **Flags `0x068D`, 17 octets** : More Data = 1 (pas de vitesse), distance (uint24), inclinaison + rampe, énergie, MET, temps écoulé.
   Exemple : `8d 06 | 8e 00 00 | 32 00 | 32 00 | 0a 00 ff ff ff | 00 | cd 00`, soit 142 m, 5,0 %, rampe 5,0, 10 kcal (par heure et par minute = non disponible), MET 0, 205 s.
   La rampe recopie la valeur brute de l'inclinaison (5 % est annoncé comme 5,0°).
2. **Flags `0x2000`, 7 octets** : More Data = 0, donc la vitesse est présente (`f4 01` = 5,00 km/h). Le bit 13 est **réservé** dans la spec et il est suivi de 3 octets non standard.
   Le premier de ces 3 octets monte de 0 à 6 pendant l'accélération puis se stabilise. Sa signification est inconnue. Le décodeur l'ignore : il ne lit que ce que les bits standard annoncent.

**Conséquence pour le firmware** : il faut **fusionner** les deux notifications dans `StateStore`. Aujourd'hui, `StateStore::update` écrase tout l'état, donc la vitesse et la distance s'effaceraient l'une l'autre une fois par seconde.

### Cohérence
- Sur la session, la distance du tapis est passée de 39 à 142 m (+103 m). La vitesse intégrée donne 104 m : la distance est fiable.
- La vitesse affichée suit la rampe d'accélération (pas de 0,1 à 0,8 km/h par seconde).
- Le temps écoulé et la distance se figent à la pause.
- Machine Status (0x2ADA) : `04 00` = démarré par l'utilisateur, `02 02` = mis en pause par l'utilisateur.

## Control Point (0x2AD9)
Test lancé par l'utilisateur le 2026-12-19 (`python tools/ftms_probe.py control C8:85:41:17:DE:86`), debout sur les rails latéraux. L'indication a été activée avant la première écriture, puis Request Control a été envoyé en premier. Chaque commande a reçu son indication `80 <op> 01`.

| Commande | Résultat | La courroie réagit ? | Remarques |
|---|---|---|---|
| Request Control `00` | success | — | |
| Start `07` | success | oui | |
| Speed 2,0 `02 C8 00` | success | oui | |
| Incline 1,0 `03 0A 00` | success | oui | |
| Incline 0 `03 00 00` | success | oui | |
| Pause `08 02` | success | oui | |
| Stop `08 01` | success | oui | Un second Stop, envoyé alors que le tapis était déjà arrêté, renvoie aussi success |

## Verdict
- [x] **Scénario A : FTMS + contrôle** — projet complet (phases 1 à 3)
- [ ] Scénario B : FTMS en lecture seule
- [ ] Scénario C : protocole propriétaire

## Notes
- `kEnableControl` reste à `false` dans `src/config.h` jusqu'à ce que le chemin de contrôle du firmware (SafetyGovernor, confirmation locale, pause sur perte de lien) soit codé et testé en phase 2. La phase 0 l'autorise, mais ne l'impose pas.
- Les données de lecture suffisent pour la phase 1 (footpod RSC) : vitesse à 0,01 km/h près, distance au mètre près.
- Les consignes d'inclinaison devront être arrondies au % entier, car le pas annoncé est de 1 %.
- Sous Windows, `ftms_probe.py` plantait en écrivant le JSON (encodage cp1252). C'est corrigé : les fichiers sont maintenant écrits en UTF-8.
