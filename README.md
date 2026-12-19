# SoulStride

**Ton tapis Yesoul T3S Plus devient un footpod pour ta montre Garmin, et tu peux le piloter si le tapis le permet.**

SoulStride est un firmware open source pour le **Seeed Studio XIAO ESP32-C6**. Le petit module lit la vitesse, la distance et l'inclinaison que le tapis diffuse en Bluetooth (protocole FTMS), puis les renvoie à la montre sous forme de **footpod Bluetooth (profil RSC)**. Garmin enregistre alors la vraie vitesse et la vraie distance du tapis, sans calibration et sans dérive de l'accéléromètre.

```
Yesoul T3S Plus ──FTMS──► XIAO ESP32-C6 ──Footpod RSC──► Garmin
                 ◄─cmd──        └── Wi-Fi : UI web / Home Assistant (phase 2-3)
```

> Projet personnel, non affilié à Yesoul ni à Garmin.

## Fonctionnalités prévues

| Phase | Fonction | État |
|---|---|---|
| 0 | Reconnaissance du protocole BLE du tapis | ⏳ à faire |
| 1 | Pont en lecture seule FTMS → footpod Garmin | 🧱 squelette, couche protocole testée |
| 2 | Contrôle : vitesse, inclinaison, start/pause/stop via UI web | 📋 planifié |
| 3 | Proxy FTMS (Zwift, apps Connect IQ) + MQTT Home Assistant + OTA | 📋 planifié |
| 4 | Data field Connect IQ (inclinaison dans le FIT), boîtier 3D | 💡 optionnel |

## Matériel
- Seeed Studio XIAO ESP32-C6 (BLE 5 + Wi-Fi 6)
- Câble USB-C et alimentation 5 V stable (le port USB du tapis s'il en a un, sinon un chargeur mural)
- Montre Garmin qui accepte les footpods Bluetooth (Forerunner, Fenix, Epix, Venu…)

## Démarrage rapide (dev)
```bash
# 1. Reconnaissance du tapis depuis un portable (fermer l'app Yesoul d'abord)
pip install bleak
python tools/ftms_probe.py scan
python tools/ftms_probe.py dump  <ADRESSE>
python tools/ftms_probe.py watch <ADRESSE> 60

# 2. Tests unitaires (sans matériel)
pio test -e native

# 3. Firmware
pio run -e xiao_esp32c6 -t upload && pio device monitor
```

## Appairer la montre (une fois la phase 1 terminée)
Sur la montre : **Paramètres → Capteurs et accessoires → Ajouter → Footpod**, puis choisis **SoulStride**. Lance une activité **Course sur tapis**, et la vitesse viendra du tapis.

Pour la LED du XIAO : un clignotement rapide veut dire qu'il cherche le tapis, un clignotement lent que le tapis est connecté mais pas la montre, et une lumière fixe que les deux sont connectés.

## Documentation
- [`docs/00-recherche-existants.md`](docs/00-recherche-existants.md) : état de l'art
- [`docs/01-architecture.md`](docs/01-architecture.md) : architecture et choix techniques
- [`docs/02-phase0-reconnaissance.md`](docs/02-phase0-reconnaissance.md) : procédure pour analyser le tapis
- [`docs/03-protocoles-ble.md`](docs/03-protocoles-ble.md) : FTMS et RSC octet par octet
- [`docs/04-roadmap.md`](docs/04-roadmap.md) : phases, tâches, critères d'acceptation
- [`CLAUDE.md`](CLAUDE.md) : consignes pour Claude Code

## Sécurité
Un tapis motorisé peut blesser. SoulStride limite vitesse et inclinaison (1–14 km/h, 0–10 %), n'accepte pas de démarrage à distance sans confirmation locale, et met le tapis en pause si le client qui le contrôle se déconnecte. Garde toujours la **clé de sécurité** du tapis attachée.

## Licence
MIT. Voir [LICENSE](LICENSE).
