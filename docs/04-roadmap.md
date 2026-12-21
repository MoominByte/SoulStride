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
  - 2026-12-19, course de 2 km : console 2,00 km, montre et Connect 1,97 km (**−1,5 %**). La montre a perdu le lien 70 s en pleine course (code 520, délai de supervision dépassé) et a estimé ce passage au poignet (vitesse max 10,7 km/h enregistrée alors que le tapis plafonnait à 9,6). → puissance TX à +9 dBm
  - 2026-12-19, course de 1 km (TX +9 dBm) : console 1,00 km / 6:49, montre 1,00 km / 6:47, Connect 1,00 km / 6:48 → **écart < 1 %** (à la résolution d'affichage de 10 m). Aucune coupure. La montre impose un intervalle de 1 s avec un délai de supervision de 4 s
  - Reste à faire : 3 km sans coupure, log complet enregistré avec `pio device monitor -f time -f log2file`

**Acceptation** :
- la montre affiche la vitesse du tapis avec moins de 2 s de latence ; ✅ (2026-12-19)
- écart de distance montre/console **< 1 %** sur 3 km ;
- reconnexion automatique après coupure du tapis ou de l'ESP32, sans ré-appairer la montre. ✅ tapis (mise en veille et retour) et montre (reflash sans ré-appairage), 2026-12-19

## Phase 2 — Contrôle bidirectionnel (seulement dans le scénario A)
- [x] `FtmsClient` : indication 0x2AD9, Request Control, file de commandes avec attente de réponse (timeout 3 s). Codé, env `xiao_esp32c6_control` + console série. **Essai sur le tapis le 2026-12-19** (`docs/05-phase2-essai-controle.md`) : start refusé sans BOOT ✅, start avec BOOT ✅, speed 3 ✅, incline 2 puis 0 ✅, pause ✅, stop ✅, commande inconnue rejetée ✅. Second essai : montée par paliers 3 → 5 → 7 → 8 km/h ✅ ; `speed 8` pendant une pause n'a rien fait bouger ✅, **mais elle était mémorisée et appliquée après BOOT + start** → corrigé : consignes refusées tant que la courroie est arrêtée. Troisième essai : `speed 8` en pause refusé ✅, BOOT + start repart à 1 km/h sans reprise ✅, montée 8 → 14 par paliers ✅, `speed 16` ramené à 14 ✅, descente 14 → 1 par paliers ✅, stop ✅. **Chemin de contrôle validé sur le tapis.**
- [x] Wi-Fi : point d'accès « SoulStride-setup » au premier démarrage, puis mode station (identifiants en NVS). **Validé le 2026-12-19** (setup AP puis station, accès par http://soulstride.local)
- [x] `WebUi` : page mobile (WebSocket) avec vitesse +/−, inclinaison +/−, start/pause/stop, presets, état en direct. **Validé le 2026-12-19** : start refusé sans BOOT, start avec BOOT, vitesse jusqu'à 14 km/h et inclinaison jusqu'à 10 % par paliers, pause, stop
- [x] Heartbeat WebSocket → `SafetyGovernor::heartbeat`, pause si silence > 5 s ou déconnexion du téléphone qui contrôle. **Validé le 2026-12-19** : écran verrouillé courroie en marche → déconnexion détectée, pause acceptée par le tapis en 144 ms. Le délai de 5 s sans signal (connexion ouverte mais muette) n'a pas encore été déclenché en réel
- [x] Confirmation locale (bouton BOOT) pour autoriser start (vérifiée aussi au moment de l'envoi)
- [x] Séances d'intervalles simples (liste de {durée, vitesse, inclinaison}, saisie sur la page web, format texte `5:00 6 0` par ligne). **Validé le 2026-12-19** : séance de 4 × 15 s (étapes à 10 ms près), refus courroie arrêtée et séance déjà en cours, pause/reprise de séance, fin de séance. Pas encore essayé : arrêt de la courroie en pleine séance (couvert par un test natif)
- [x] Tests natifs : file de commandes et lecteur d'intervalles (logique dans `lib/protocol`) : `ControlQueue` (`control.h`) et `WorkoutPlayer` (`workout.h`), 18 tests

**Acceptation** : toute commande hors limites est clampée, la perte du téléphone met le tapis en pause en moins de 6 s, et aucun start n'est possible sans appui sur le bouton.

## Phase 3 — Intégrations
- [x] `FtmsProxy` : serveur FTMS 0x1826 qui relaie Treadmill Data et transmet le Control Point via `SafetyGovernor`. Env `xiao_esp32c6_control`. **Essai du 2026-12-19 :** `scan` montre SoulStride avec FTMS. `dump` montre le service complet (1–14 km/h par 0,1 ; 0–10 % par 1). `watch` donne 60 enregistrements en 60 s qui suivent le tapis ; kcal/h et kcal/min valent « non disponible », comme sur le tapis. La montre reçoit le footpod pendant ce temps. Control Point via `ftms_probe.py control` (fait par l'utilisateur) : Start sans BOOT refusé (05) ; vitesse 2 km/h, inclinaison 1 % puis 0 %, Pause et Stop appliqués sur le tapis. Courroie lancée depuis la page web, puis app coupée par Ctrl+C : le tapis se met en pause tout seul en quelques secondes. **Proxy validé.** Captures : `docs/recon/soulstride-proxy-*`
- [x] 👤 Zwift (2026-12-19) : voit « SoulStride », les km/h et les spm suivent le tapis, pendant que la montre Garmin reçoit le footpod en activité tapis
- [ ] 👤 Tester une app Connect IQ FTMS via le proxy
- [x] MQTT + découverte Home Assistant, **lecture seule** (vitesse, inclinaison, distance, temps, courroie en marche, tapis et montre connectés). esp-mqtt (ESP-IDF), broker réglé sur `/setup`. Codé et compilé, procédure et exemples (ventilateur, éclairage) dans `docs/09-mqtt-home-assistant.md`
- [ ] 👤 Essai MQTT avec Home Assistant
- [ ] Contrôle depuis Home Assistant (`number`/`button`) : pas prévu pour l'instant (sécurité : BOOT pour Start, pause si le client se tait)
- [x] OTA par la page web (`/update`, versions Wi-Fi) : BOOT + courroie arrêtée, retour automatique à l'ancienne version si la nouvelle n'a pas de réseau. Env `xiao_esp32c6_control_ota` pour envoyer depuis le PC. Codé et compilé, procédure dans `docs/08-ota.md`
- [ ] 👤 Essai OTA (`docs/08-ota.md`, étapes 1 à 5)

## Phase 4 — Optionnel
- [x] Diffusion de l'inclinaison dans les annonces BLE (donnée fabricant 0xFFFF), toutes versions du firmware. À vérifier : `ftms_probe.py adv`
- [x] Champ Connect IQ « SoulStride Pente » (`ciq/SoulStrideField`, epix Pro 51 mm) : écoute les annonces sans connexion (la montre a déjà appairé SoulStride comme footpod), affiche la pente, enregistre pente + « D+ tapis » dans le FIT. **Essai du 2026-12-19 :** la montre cache au champ les annonces du capteur qu'elle a appairé (scan : 230 annonces, aucune de SoulStride). Corrigé en diffusant l'inclinaison depuis une adresse aléatoire fixe pendant que la montre est connectée : **le champ affiche la bonne pente (2 %)**.
- [ ] 👤 Course avec le champ : footpod toujours connecté, pente affichée, graphique et D+ visibles dans Garmin Connect
- [ ] ~~Contrôle depuis les boutons de la montre~~ : **abandonné (2026-12-20).** Un champ de données ne reçoit pas les boutons ; il faudrait une app Connect IQ complète qui remplace l'activité Tapis de course native, ce que l'utilisateur ne veut pas
- [ ] Boîtier 3D (XIAO + bouton + LED visible), fixation sur la console
