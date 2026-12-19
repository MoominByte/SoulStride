# 02 — Phase 0 : reconnaissance du tapis

**But** : savoir dans quel scénario on est avant d'écrire le firmware.

| Scénario | Ce qu'on observe | Suite |
|---|---|---|
| **A** | Service 0x1826 **et** Control Point 0x2AD9 qui répond `success` | Projet complet (phases 1→3) |
| **B** | 0x1826 présent, mais 0x2AD9 absent ou qui répond `not_supported` / `control_not_permitted` | Lecture seule (phases 1 et 3 sans contrôle) |
| **C** | Pas de 0x1826, seulement des services propriétaires (UUID 128 bits, `FFF0`…) | Rétro-ingénierie (voir plus bas) |

## Préparation
- Ferme **complètement** l'app Yesoul sur tous les téléphones, sinon elle garde la connexion.
- Allume le tapis, clé de sécurité en place.

## Option 1 : nRF Connect (téléphone)
1. Scanner, puis repérer l'appareil Yesoul (nom, RSSI fort près du tapis). Noter le **nom exact** et l'**adresse**.
2. Connect → noter chaque service et chaque caractéristique (UUID + propriétés R/W/N/I).
3. Lire 0x2ACC, 0x2AD4 et 0x2AD5. Activer les notifications sur 0x2ACD, démarrer le tapis à la console et changer la vitesse et l'inclinaison.
4. Captures d'écran à ranger dans `docs/recon/`.

## Option 2 : script `tools/ftms_probe.py` (portable)
```bash
pip install bleak
python tools/ftms_probe.py scan                    # repère la ligne "<== FTMS"
python tools/ftms_probe.py dump  <ADRESSE>         # → docs/recon/gatt-dump.json
python tools/ftms_probe.py watch <ADRESSE> 60      # → docs/recon/treadmill-data-log.jsonl
```
Pendant `watch` : démarre à la console, monte à 5 km/h puis à 8 km/h, inclinaison à 2 % puis à 5 %, puis pause et stop.
Si le script signale `trailing byte(s)`, relance avec `--pace-u16`.

### Test de contrôle (scénario A ou B), à faire par l'utilisateur uniquement
```bash
python tools/ftms_probe.py control <ADRESSE>
```
⚠️ La courroie va bouger. Reste **debout sur les rails latéraux**, clé de sécurité attachée. Le script demande une confirmation pour chaque commande : start, 2 km/h, inclinaison 1 %, 0 %, pause, stop.

## Scénario C : protocole propriétaire
1. Android : Options développeur → **Journal HCI Bluetooth snoop** activé.
2. Utiliser l'app Yesoul : connexion, start, vitesse +/−, inclinaison +/−, stop. Noter l'heure de chaque action.
3. Récupérer le log (`adb bugreport`), l'ouvrir dans Wireshark avec le filtre `btatt`.
4. Associer chaque écriture ATT à une action. Comparer avec les tapis gérés par QZ (`src/devices/*treadmill*` dans qdomyos-zwift), car Yesoul utilise souvent des cartes OEM (FitShow, etc.).

## Livrable
Remplir `docs/recon/treadmill-profile.md`, puis reporter dans `src/config.h` : `kTreadmillNamePrefix`, `kTreadmillAddress`, `kPaceIsUint16`, et `kEnableControl` si on est dans le scénario A.
