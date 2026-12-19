# 06 — Phase 3 : proxy FTMS

Le tapis n'accepte qu'un client Bluetooth, et c'est le XIAO. Le proxy fait du XIAO un **second tapis FTMS** : une app (Zwift, Kinomap, une app Connect IQ FTMS, ou `tools/ftms_probe.py`) se connecte au XIAO pendant que la montre reçoit toujours le footpod.

## Ce que fait le proxy
| Caractéristique | Contenu |
|---|---|
| 0x2ACD Treadmill Data | vitesse, distance, inclinaison, énergie, temps écoulé, **réencodés une fois par seconde** dans une seule notification |
| 0x2ADA Machine Status | les notifications du tapis, **relayées telles quelles** (démarré, en pause…) |
| 0x2ACC Features, 0x2AD4/0x2AD5 Ranges | ce que le proxy fournit ; plages = limites du `SafetyGovernor` (1–14 km/h, 0–10 %) |
| 0x2AD9 Control Point | commandes de l'app, **via `applyCommand`** : mêmes clamps et paliers que la page web |

### Règles de sécurité du Control Point
- L'app doit envoyer **Request Control** d'abord, sinon `Control Not Permitted`.
- **Start exige un appui sur BOOT dans les 30 s**, sinon `Control Not Permitted`.
- Vitesse ou inclinaison **refusées courroie arrêtée** (`Operation Failed`).
- Si l'app qui a le contrôle **perd sa connexion Bluetooth, le tapis se met en pause**.
- Reset : rend le contrôle, ne fait rien d'autre.
- La version footpod (`xiao_esp32c6`) **n'a pas de proxy** : seule la variante `xiao_esp32c6_control` l'active.

### Connexions
Le XIAO gère au plus **3 liens Bluetooth** : le tapis, la montre et **une** app.

## Essai
Flasher la variante avec contrôle :
```
pio run -e xiao_esp32c6_control -t upload
pio device monitor --echo -f time -f log2file
```
Au démarrage : `FTMS proxy service ready (control on)` puis `Advertising 'SoulStride' (foot pod + FTMS proxy)`.

### 1. Lecture seule depuis le PC (sans danger, aucune commande envoyée)
```
python tools/ftms_probe.py scan
```
**SoulStride** doit apparaître **marqué FTMS**, à côté du tapis (`YS_T3SPLUS_…`). Noter son adresse, puis :
```
python tools/ftms_probe.py dump <adresse SoulStride>
python tools/ftms_probe.py watch <adresse SoulStride> 60
```
- `dump` : service 0x1826 avec 0x2ACC, 0x2ACD, 0x2AD3, 0x2AD4, 0x2AD5, 0x2AD9, 0x2ADA, plus 0x1814 (footpod) et 0x180A.
- `watch` pendant que tu marches ou cours : vitesse, distance et inclinaison doivent suivre la console du tapis, **en une seule notification par seconde** (le tapis, lui, en envoie deux).

### 2. La montre en même temps
Pendant le `watch`, lancer une activité Tapis de course sur la montre : elle doit toujours recevoir la vitesse du footpod. C'est le point le plus important : **le footpod ne doit pas souffrir du proxy**.

### 3. Une vraie app (optionnel)
Kinomap ou Zwift, en choisissant **SoulStride** comme tapis. Vérifier que la vitesse et l'inclinaison s'affichent.

### 4. Contrôle par le proxy (debout sur les rails, clé attachée)
```
python tools/ftms_probe.py control <adresse SoulStride>
```
- **Sans appuyer sur BOOT**, le Start du script doit être refusé (`Control Not Permitted`, code 05) : la courroie ne bouge pas.
- Avec BOOT pressé juste avant, Start puis les consignes doivent passer, avec les paliers habituels.
- Couper le script (Ctrl+C) courroie en marche : le log doit afficher `proxy: controlling app disconnected -> pausing belt` et le tapis se mettre en pause.
