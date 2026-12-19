# 04 — Feuille de route

Légende : `[ ]` à faire · `[x]` fait · 👤 = action de l'utilisateur (matériel)

## Phase 0 — Reconnaissance (go/no-go)
- [x] Script `tools/ftms_probe.py` (scan / dump / watch / control)
- [x] 👤 `scan` + `dump` → `docs/recon/gatt-dump.json`
- [x] 👤 `watch` 60 s avec changements de vitesse et d'inclinaison → `docs/recon/treadmill-data-log.jsonl`
- [x] 👤 (si 0x2AD9 présent) `control` → noter les résultats
- [x] Remplir `docs//recon/treadmill-profile.md` et reporter dans `src/config.h`
- [x] Ajouter dans `test//test_protocol` un test qui décode une **vraie trame** capturée

**Acceptation** : scénario A, B ou C identifié et documenté. → **Scénario A** (2026-12-19).

## Phase 1 — Pont en lecture seule (MVP)
- [x] `lib/protocol` : décodage FTMS, encodage RSC, modèle de foulée, sécurité + 16 tests
- [x] Première compilation `xiao_esp32c6` : figer les versions de plateforme et de lib dans `platformio.ini` (pioarduino 61.04.00, core 4.0.0, NimBLE-Arduino 2.6.0)
- [x] `RscServer` : GATT RSC + Device Information, advertising (checklist dans `rsc_server.cpp`). Validé sur montre (vitesse simulée)
- [x] 👤 Appairage montre avec une vitesse **simulée** (constante de 10 km/h derrière un `#define SOULSTRIDE_FAKE_SPEED`) : `pio run -e xiao_esp32c6_fake -t upload`. **Validé le 2026-12-19** : la montre affiche 10,0 km/h en activité Tapis de course. Il a fallu accepter le bonding « just works » (sans, la montre disait « device may not be in pairing mode »)
- [x] `FtmsClient` : scan → connexion → lecture des caractéristiques → notify 0x2ACD → `g_state`. Validé sur le tapis le 2026-12-19 : la vitesse suit sur la montre
- [x] Fusion des notifications partielles (bit More Data) : `ftms::mergeTreadmillData`, utilisée par `StateStore::update`
- [x] Reconnexion avec backoff (1 s → 30 s) + watchdog 5 s (`config::kTreadmillWatchdogMs`)
- [x] `RscServer::loop` branché sur `g_state` + `StrideModel` + `DistanceTracker`
- [x] LED d'état (rapide = recherche du tapis, lent = tapis sans montre, fixe = les deux)
- [ ] 👤 Test réel de 20 min : distance montre vs console
  - 2026-12-19, course de 2 km : la vitesse suit, mais la montre a perdu le lien 70 s (code 520, délai de supervision dépassé) → puissance TX à +9 dBm
  - 2026-12-19, course de 1 km : vitesse suivie jusqu'au bout, aucune coupure dans les 313 m couverts par le log. La montre impose un intervalle de 1 s avec un délai de supervision de 4 s. **Comparaison des distances à faire**

**Acceptation** :
- la montre affiche la vitesse du tapis avec moins de 2 s de latence ; ✅ (2026-12-19)
- écart de distance montre/console **< 1 %** sur 3 km ;
- reconnexion automatique après coupure du tapis ou de l'ESP32, sans ré-appairer la montre. ✅ tapis (mise en veille et retour) et montre (reflash sans ré-appairage), 2026-12-19

## Phase 2 — Contrôle bidirectionnel (seulement dans le scénario A)
- [ ] `FtmsClient` : indication 0x2AD9, Request Control, file de commandes avec attente de réponse (timeout 3 s)
- [ ] Wi-Fi : point d'accès « SoulStride-setup » au premier démarrage, puis mode station (identifiants en NVS)
- [ ] `WebUi` : page mobile (WebSocket) avec vitesse +/−, inclinaison +/−, start/pause/stop, presets, état en direct
- [ ] Heartbeat WebSocket → `SafetyGovernor::heartbeat`, pause si silence > 5 s
- [ ] Confirmation locale (bouton BOOT) pour autoriser start
- [ ] Séances d'intervalles simples (JSON : liste de {durée, vitesse, inclinaison})
- [ ] Tests natifs : file de commandes et lecteur d'intervalles (logique dans `lib/protocol`)

**Acceptation** : toute commande hors limites est clampée, la perte du téléphone met le tapis en pause en moins de 6 s, et aucun start n'est possible sans appui sur le bouton.

## Phase 3 — Intégrations
- [ ] `FtmsProxy` : serveur FTMS 0x1826 qui relaie Treadmill Data et transmet le Control Point via `SafetyGovernor`
- [ ] 👤 Tester Zwift et une app Connect IQ FTMS via le proxy
- [ ] MQTT + autodiscovery Home Assistant (capteurs + `number`/`button` pour le contrôle)
- [ ] OTA (ArduinoOTA ou mise à jour par la page web)

## Phase 4 — Optionnel
- [ ] Data field Connect IQ « SoulStride » : lit le proxy FTMS et écrit l'inclinaison et le dénivelé dans le FIT
- [ ] Contrôle depuis les boutons de la montre
- [ ] Boîtier 3D (XIAO + bouton + LED visible), fixation sur la console
