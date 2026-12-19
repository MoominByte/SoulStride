# 00 — Recherche : projets existants (déc. 2026)

## Constat de départ
- **Yesoul T3S Plus** : Bluetooth 5.0 côté tapis, 1–14 km/h, inclinaison motorisée de 0 à 10 %. La fiche produit cite Zwift, Kinomap et Peloton, mais pour le **miroir d'écran** (DP Alt Mode). Elle ne mentionne jamais FTMS. Le modèle T3S de base est vendu « compatible Zwift et Kinomap ». → **FTMS probable mais pas confirmé** (c'est le rôle de la phase 0).
- **Garmin ne lit pas FTMS nativement** pour un tapis. Les utilisateurs le réclament sur les forums Garmin depuis des années. Il reste deux voies :
  1. émuler un **footpod BLE (RSC 0x1814)**, compatible avec toutes les Garmin récentes, mais qui ne transmet **pas l'inclinaison** ;
  2. une **app Connect IQ** qui lit FTMS directement (par ex. « FTMS Treadmill »). Fiabilité variable : un utilisateur signale des déconnexions vers 96 s sur Fenix 8.

## Projets évalués

| Projet | Matériel | Licence | Ce qu'il fait | Pertinence pour SoulStride |
|---|---|---|---|---|
| **RunBridge** (runbridge.dev) | XIAO nRF52840 | Fermé, kit payant | FTMS → footpod RSC. Cadence estimée depuis la vitesse | ★★★ C'est exactement notre phase 1, mais fermé, en lecture seule et sans inclinaison. Il prouve que l'approche marche sur Garmin |
| **QZ / qdomyos-zwift** (cagnulein) | App iOS/Android/PC | GPL-3.0 | Pont universel. Contrôle d'inclinaison et de vitesse sur certaines machines. Footpod ANT+ vers Garmin | ★★★ Référence pour les protocoles propriétaires et les particularités des tapis. Nécessite un téléphone ou une tablette allumé |
| **imwitti/FootpodMimic**, **mobilars/RSC** | ESP32 | ? | Émulation RSC (vitesse venant d'un capteur) | ★★ Bonne base RSC. Problèmes d'appairage Garmin signalés (« ajoute puis refuse de se connecter ») |
| **lefty01/ESP32_TTGO_FTMS** | ESP32 + écran | MIT | Serveur FTMS NimBLE alimenté par des capteurs (vitesse, inclinaison) | ★★ Modèle de serveur FTMS NimBLE, utile pour le proxy de la phase 3 |
| **samsonovss/ESPHome-Treadmill-FTMS** | ESP32-S3 | ? | Remplace la console via UART et fait du FTMS bidirectionnel avec Home Assistant | ★ Intrusif (UART interne). Bonne inspiration pour l'intégration Home Assistant |
| **dudanov/hassio-ftms** (pyftms) | Home Assistant | ? | Client FTMS complet en Python, contrôle inclus | ★★ Référence pour le Control Point |
| **janposselt/treadmill-monitor** | Navigateur | ? | Contrôle FTMS en Web Bluetooth | ★ Référence d'UI |
| **AdvancedBLE/Discovering_BLE_Treadmills** | Guide | — | Méthode pour identifier le protocole d'un tapis | ★★ Utile pour la phase 0 |
| **peteh/pacekeeper** | ESP32 | ? | Pont WalkingPad → MQTT Home Assistant | ★ Inspiration MQTT |

## Le créneau de SoulStride
Aucun projet ouvert ne combine, **sur un seul ESP32 autonome** :
- client FTMS → footpod RSC pour Garmin (lecture),
- contrôle du tapis avec un garde-fou de sécurité (UI web, Home Assistant),
- re-diffusion FTMS pour que Zwift ou une app Connect IQ restent utilisables malgré la limite d'un seul client.

## Liens
- https://the5krunner.com/2026/03/03/runbridge-garmin-treadmill/
- https://github.com/cagnulein/qdomyos-zwift
- https://github.com/imwitti/FootpodMimic · https://github.com/mobilars/RSC
- https://github.com/lefty01/ESP32_TTGO_FTMS
- https://github.com/samsonovss/ESPHome-Treadmill-FTMS
- https://github.com/dudanov/hassio-ftms
- https://github.com/janposselt/treadmill-monitor
- https://github.com/AdvancedBLE/Discovering_BLE_Treadmills
- https://forums.garmin.com/developer/connect-iq/f/discussion/289131/garmin-shows-0-0-speed-sent-by-esp32-over-ble
- https://yesoulfitness.ca/products/yesoul-t3s-plus-treadmill
