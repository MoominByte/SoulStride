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

## Ce qui n'est pas encore fait
- Interface web et heartbeat (pause si le téléphone se tait plus de 5 s).
- Lecteur de séances d'intervalles branché (la logique `WorkoutPlayer` est prête et testée).
