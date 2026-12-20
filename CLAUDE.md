# CLAUDE.md — SoulStride

Instructions pour Claude Code. Lis ce fichier en entier avant toute modification.

## Le projet en une phrase
Firmware pour **Seeed Studio XIAO ESP32-C6** qui se connecte au tapis **Yesoul T3S Plus** en BLE (FTMS) et ré-émet la vitesse et la distance comme **footpod BLE (RSC)** vers une **montre Garmin**. Le contrôle du tapis (vitesse, inclinaison, start/stop) vient ensuite, en option.

## État actuel
- **Phase 0, reconnaissance : FAITE (2026-12-19), scénario A.** Le tapis expose FTMS 0x1826 et le Control Point 0x2AD9 accepte Request Control, Start, Speed, Incline, Pause et Stop. Détails dans `docs/recon/treadmill-profile.md`.
- **Phase 1, footpod : validée sur le tapis et la montre (2026-12-19).** `FtmsClient` (central) → `g_state` → `RscServer` (footpod RSC). Vitesse sur la montre en moins de 2 s, reconnexion automatique, écart de distance < 1 % sur 1 km. Reste : 3 km sans coupure avec log complet. Env `xiao_esp32c6_fake` : vitesse simulée de 10 km/h pour l'appairage sans le tapis.
- Treadmill Data arrive en **deux notifications par seconde** : `0x068D` (distance, inclinaison, etc., sans la vitesse) et `0x2000` (la vitesse seule + 3 octets propriétaires). `StateStore::update` les **fusionne** via `ftms::mergeTreadmillData`.
- **Phase 2, contrôle : validée sur le tapis (2026-12-19).** `ControlQueue` (file du Control Point, clamp au moment de l'envoi) branchée dans `FtmsClient` (indication 0x2AD9 activée avant toute écriture), console série (`src/console.cpp`), Wi-Fi + page web (`src/net/`), heartbeat avec pause, séances d'intervalles (`WorkoutPlayer`). `kEnableControl` et `kEnableWifi` restent `false` par défaut ; seul l'env `xiao_esp32c6_control` les active, pour les essais supervisés décrits dans `docs/05-phase2-essai-controle.md`.
- Le serveur web tourne dans la tâche `async_tcp` : il ne touche jamais `ControlQueue` ni `g_safety`, il passe les commandes à `loop()` par `SpscMailbox`. Garde ce découpage.
- **Phase 3, proxy FTMS : validé (2026-12-19), Zwift compris.** `src/ble/ftms_proxy.cpp`, sur le même serveur NimBLE que le footpod, env `_control` seulement. Le Control Point du proxy passe par `applyCommand` (jamais d'écriture directe). Le serveur a plusieurs centrales : `RscServer` suit la montre par son handle de connexion. Procédure : `docs/06-phase3-proxy-ftms.md`. MQTT / Home Assistant reporté après la phase 4.
- **Phase 4, en cours.** Inclinaison diffusée dans les annonces BLE (toutes versions du firmware) et champ Connect IQ `ciq/SoulStrideField` qui affiche la bonne pente sur l'epix Pro (2026-12-19). Reste : une vraie course avec le champ (D+ et graphique dans Garmin Connect). Procédure : `docs/07-phase4-champ-connect-iq.md`.
- **OTA (phase 3) : codé, pas encore essayé.** `POST /update` dans les versions Wi-Fi (`src/net/ota_web.cpp`), décisions dans `OtaPolicy` (`lib/protocol/src/ota.h`) : BOOT dans les 60 s, courroie arrêtée, Start refusé pendant la mise à jour. Rollback : `src/ota_boot.cpp` ne confirme une nouvelle image qu'avec le réseau. Procédure : `docs/08-ota.md`.
- **MQTT / Home Assistant (phase 3) : codé, pas encore essayé.** `src/net/mqtt_bridge.cpp` (esp-mqtt d'ESP-IDF, sa propre tâche ; `loop()` ne fait qu'`enqueue`), payloads de découverte dans `lib/protocol/src/ha_mqtt.h`. **Lecture seule** : rien sur MQTT ne commande le tapis. esp-mqtt coûte ~146 Kio de flash (la version complète est à ~88 %). Procédure : `docs/09-mqtt-home-assistant.md`.
- `lib/protocol/` : décodage FTMS, encodage RSC, modèle de cadence, garde-fou de sécurité, file de commandes, séances, balise d'annonce. Testé en `native`.
- Partitions `min_spiffs.csv` (2 × 1,9 Mo) : la version Wi-Fi fait ~1,56 Mo. L'env footpod utilise `lib_ldf_mode = chain+` pour ne pas embarquer la pile réseau ; l'env `_control` reste en `chain`.
- Versions figées dans `platformio.ini` : pioarduino 61.04.00 (core Arduino-ESP32 4.0.0), NimBLE-Arduino 2.6.0.

Feuille de route complète et critères d'acceptation : `docs/04-roadmap.md`.

## Commandes
```bash
pio test -e native                  # tests unitaires lib/protocol (sans matériel)
pio run -e xiao_esp32c6             # compiler le firmware (Windows : PowerShell, pas Git Bash)
pio run -e xiao_esp32c6 -t upload   # flasher (USB-C)
pio device monitor                  # logs série 115200
pip install bleak && python tools/ftms_probe.py scan   # outil de reconnaissance (phase 0)
```

## Règles NON négociables
1. **Sécurité d'abord.** Toute commande de vitesse ou d'inclinaison passe par `SafetyGovernor` (`lib/protocol/src/safety.h`). Aucun chemin ne doit écrire sur le Control Point sans clamp.
2. **Pas de démarrage de courroie à distance** sans confirmation locale récente (bouton BOOT GPIO9 ou confirmation explicite dans l'UI). Si le lien avec le client qui contrôle est perdu, le firmware envoie **pause**.
3. `config::kEnableControl` reste `false` par défaut (env footpod). Seul l'env `xiao_esp32c6_control` l'active, pour des essais supervisés.
4. **Ne lance jamais `tools/ftms_probe.py control`** toi-même : la courroie bouge. C'est à l'utilisateur de le faire, debout sur les rails latéraux, avec la clé de sécurité attachée. Les commandes `scan`, `dump` et `watch` sont en lecture seule et sans danger.
5. Limites matérielles du T3S Plus : **1–14 km/h, 0–10 %**. Ne les élargis jamais dans `config.h`.

## Architecture
```
Tapis ──FTMS notify 0x2ACD──► FtmsClient (central) ──► g_state (StateStore)
                                                          │
       ◄─Control Point 0x2AD9── SafetyGovernor ◄── UI web / MQTT / proxy (phases 2-3)
                                                          ▼
                                   RscServer (peripheral) ──RSC 0x2A53──► Garmin
```
- `lib/protocol/` : C++17 pur, **aucune dépendance Arduino**, pour pouvoir le tester en `native`. Toute logique testable va ici.
- `src/` : intégration Arduino et NimBLE seulement (glue mince).
- Pile BLE : **NimBLE-Arduino 2.x**. L'API diffère de la 1.x (callbacks avec `NimBLEConnInfo&`, etc.). Pars des exemples fournis avec la version installée, pas de ta mémoire.
- Une seule radio est partagée par le BLE central, le BLE périphérique et le Wi-Fi : arrête le scan avant `connect()`.

## Conventions
- Code, identifiants et commentaires en **anglais**. Docs (`docs/`, README) en **français**.
- Pas d'allocation dynamique dans les callbacks BLE ni dans la boucle à 1 Hz.
- Logs : `log_i` / `log_w` / `log_e` (ESP32 core), jamais `Serial.print` en direct dans les modules.
- Ajoute un test dans `test/test_protocol/` pour toute nouvelle logique de `lib/protocol`.
- Commits petits, au présent, préfixés par la phase : `phase1: rsc advertising with appearance`.

## Pièges connus
- Treadmill Data : le **bit 0 est inversé** (0 = vitesse présente). Certains tapis répartissent un enregistrement sur plusieurs notifications avec le bit More Data : il faut **fusionner** les champs, pas écraser.
- Champs de pace : uint8 selon la spec, mais parfois uint16 en pratique. Voir `config::kPaceIsUint16` et `ftms_probe.py watch --pace-u16`.
- Garmin peut « ajouter le capteur puis refuser de s'y connecter » avec une émulation RSC sur ESP32 (« device may not be in pairing mode »). **Résolu** en acceptant le bonding « just works » (`config::kRscBonding`) et en réglant l'apparence GAP 0x2A01 sur footpod. Ne retire pas ces réglages. Sur la montre, la vitesse n'apparaît qu'en activité Tapis de course (intérieur).
- Le tapis n'accepte probablement **qu'un client BLE**. L'app Yesoul et SoulStride ne peuvent pas être connectés en même temps.
- L'indication sur 0x2AD9 doit être activée **avant** d'écrire dessus. Il faut aussi envoyer `Request Control (0x00)` en premier.
- La montre Garmin **cache aux apps Connect IQ les annonces d'un capteur qu'elle a appairé**. Le champ Connect IQ (`ciq/SoulStrideField`) lit donc l'inclinaison dans une annonce émise depuis une adresse aléatoire fixe pendant que la montre est connectée (`RscServer::applyAdvertisingMode`, `lib/protocol/src/broadcast.h`). Garde l'adresse publique quand la montre n'est pas connectée, sinon elle ne retrouve plus son footpod.
- XIAO ESP32-C6 : LED utilisateur sur GPIO15 (active à l'état bas). Vérifie sur le wiki Seeed si le comportement diffère.

## Références
- `docs/00-recherche-existants.md` : projets évalués (RunBridge, QZ, FootpodMimic, ESP32_TTGO_FTMS…)
- `docs/03-protocoles-ble.md` : formats d'octets FTMS et RSC
- `docs/02-phase0-reconnaissance.md` : procédure de reconnaissance du tapis
