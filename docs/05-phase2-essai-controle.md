# 05 — Phase 2 : premier essai de contrôle du tapis

> ⚠️ **À faire par l'utilisateur seulement**, debout sur les **rails latéraux**, avec la **clé de sécurité attachée**. La courroie va bouger.

## Préparation
1. App Yesoul fermée : le tapis n'accepte qu'un client.
2. Flasher la version avec contrôle (le firmware par défaut reste en lecture seule) :
   ```
   pio run -e xiao_esp32c6_control -t upload
   pio device monitor -f time -f log2file
   ```
3. Attendre `Treadmill ready` puis `Control Point 0x2AD9 ready (indications on)`. Appuyer sur **R** si le démarrage a été manqué.

## Commandes de la console série
| Commande | Effet |
|---|---|
| `help` | liste des commandes |
| `status` | état : tapis, contrôle accordé, vitesse, inclinaison, start autorisé |
| `start` | démarre la courroie. **Refusé sans appui sur BOOT dans les 30 s précédentes** |
| `speed 6` | consigne de vitesse en km/h. Bornée à 1–14, montée par paliers de 2 km/h au plus. **Refusée si la courroie est arrêtée** (faire `start` d'abord) |
| `incline 2` | consigne d'inclinaison en %. Arrondie au % entier, bornée à 0–10, paliers de 2 % au plus. **Refusée si la courroie est arrêtée** |
| `pause` | pause (prioritaire sur tout, réessayée jusqu'à 3 fois) |
| `stop` | arrêt |

## Déroulé proposé
1. `status` → `treadmill=1`, `control=0` au départ.
2. `start` **sans** appuyer sur BOOT → doit être **refusé**.
3. Appuyer sur **BOOT**, puis `start` dans les 30 s → `Control request-control -> ok` puis `Control start -> ok`. La courroie démarre.
4. `speed 3` → la vitesse monte à 3 km/h.
5. `speed 8` → montée par paliers (5, puis 7, puis 8 km/h environ).
6. `incline 2` → 2 %. Puis `incline 0`.
7. `pause` → la courroie s'arrête. Puis `speed 5` seul : **refusé** (`Speed refused: belt not running`), rien ne bouge.
8. BOOT + `start` → la courroie repart **lentement**, pas à une vitesse demandée pendant la pause. Puis `stop`.
9. Essai de valeurs hors limites : `speed 30` → la consigne affichée est **14** (ne pas attendre d'y arriver, faire `pause`).

À noter pour chaque étape : la commande, la réaction de la courroie et les lignes `Control …` du log.

## Page web (téléphone)
La version `xiao_esp32c6_control` active aussi le Wi-Fi et une page web mobile.

### Premier démarrage : choisir le réseau Wi-Fi
1. Sans réseau enregistré, le XIAO crée le point d'accès **SoulStride-setup**, mot de passe **soulstride**.
2. Sur le téléphone, rejoindre ce réseau, puis ouvrir **http://192.168.4.1/setup**.
3. Entrer le nom et le mot de passe du Wi-Fi de la maison → « Enregistrer et redémarrer ».
4. Le XIAO redémarre et rejoint le réseau. Le moniteur série affiche l'adresse : `Wi-Fi: connected, http://soulstride.local or http://192.168.x.y`.
5. Si le réseau est introuvable pendant 20 s, le point d'accès SoulStride-setup revient (le XIAO continue d'essayer le réseau en parallèle).

### Utiliser la page
Ouvrir **http://soulstride.local** (ou l'adresse IP affichée) sur le téléphone, connecté au même Wi-Fi.
- Pastilles en haut : connexion de la page, tapis, contrôle, fenêtre BOOT (secondes restantes).
- **Start** : appuyer d'abord sur **BOOT** sur le boîtier, puis Start dans les 30 s.
- **− / + 0,5 km/h**, raccourcis **5 / 8 / 10 / 12**, **− / + 1 %**, **Pause**, **Stop**.
- Les refus s'affichent en jaune (par exemple « Courroie arrêtée : fais Start d'abord »).

### Sécurité propre à la page
- Le téléphone qui a envoyé la dernière commande devient le « contrôleur ». Il envoie un signal chaque seconde.
- **Si le contrôleur se tait plus de 5 s** (écran verrouillé, page fermée, Wi-Fi perdu) **ou se déconnecte, le tapis se met en pause.**
- Un téléphone qui regarde seulement (aucune commande envoyée) ne déclenche jamais de pause.

### Déroulé proposé (sur les rails, clé de sécurité attachée)
1. Ouvrir la page : les pastilles passent au vert « En ligne » et « Tapis connecté ».
2. **Start sans BOOT** → message jaune, rien ne bouge.
3. **BOOT** puis **Start** → la courroie démarre.
4. **8** → montée par paliers jusqu'à 8 km/h. **− 0,5** → 7,5.
5. **+ 1 %** deux fois → 2 %.
6. **Verrouiller l'écran du téléphone** → le tapis doit se mettre en **pause en 6 s au plus** (log : `Control client silent -> pausing belt` ou `controlling phone disconnected`).
7. Rouvrir la page, BOOT + Start, puis **Stop**.

## Séances d'intervalles (page web)
Section « Séance » en bas de la page.

### Écrire une séance
Une étape par ligne : `durée vitesse inclinaison`. La durée s'écrit en secondes (`90`) ou en minutes:secondes (`1:30`). La virgule décimale est acceptée (`6,5`).
```
5:00 6 0
1:00 10 1
1:00 6 1
5:00 5 0
```
- 32 étapes au maximum, durée de 1 s à 99:59 par étape.
- Vitesse de 1 à 14 km/h, inclinaison de 0 à 10 %. **Une valeur hors limites fait refuser la séance**, avec le numéro de la ligne en cause : rien n'est ramené en silence.
- Les boutons **6×1 min**, **Côtes** et **Progressif** remplissent la zone avec une séance type, modifiable avant de charger.

### Déroulement
1. **Charger** → message « Séance chargée : N étapes, durée totale ».
2. **BOOT** puis **Start** (la séance ne démarre jamais la courroie elle-même).
3. **Démarrer la séance** → la première étape s'applique, avec les mêmes paliers et limites que les commandes manuelles. L'encadré affiche l'étape, le temps restant et les consignes.
4. Les boutons manuels (vitesse, inclinaison) restent utilisables : ils valent jusqu'à l'étape suivante.
5. **Pause séance** fige le chrono de la séance, la courroie garde sa vitesse.
6. Si la **courroie s'arrête** (Pause, Stop, téléphone perdu, clé), la séance se met en pause. Pour continuer : BOOT + Start, puis **Reprendre**. Rien ne remonte tout seul.
7. À la fin : « Séance terminée », la courroie garde la vitesse de la dernière étape.

**Garde l'écran du téléphone allumé** pendant la séance : le téléphone reste le « contrôleur », et 5 s sans signal mettent le tapis en pause.

### Essai proposé (rails, clé attachée)
1. Charger une séance courte, par exemple :
   ```
   0:30 4 0
   0:20 6 2
   0:20 4 0
   ```
2. **Démarrer la séance sans Start** → refus « Courroie arrêtée : BOOT + Start d'abord ».
3. BOOT + Start, puis **Démarrer la séance** → 4 km/h, puis 6 km/h et 2 % à 30 s, puis 4 km/h et 0 %.
4. Pendant une étape : **Pause** (le bouton du tapis, pas « Pause séance ») → la séance passe « En pause ». BOOT + Start : la courroie repart à 1 km/h **sans** reprendre la séance. **Reprendre** → la consigne de l'étape revient, le chrono reprend où il s'était arrêté.
5. Laisser finir → « Séance terminée », la courroie reste à 4 km/h. Stop.
