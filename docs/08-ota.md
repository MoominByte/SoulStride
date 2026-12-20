# Mise à jour sans fil (OTA)

Une fois le boîtier fermé, SoulStride se met à jour par le Wi-Fi, sans câble USB. **Seules les versions Wi-Fi (`xiao_esp32c6_control`) ont l'OTA.** La version footpod n'a pas de Wi-Fi. C'est la version complète (`_control`) qui ira dans le boîtier : c'est elle qu'on met à jour par OTA.

## Règles de sécurité
- **Courroie arrêtée.** Une mise à jour est refusée si la courroie tourne. Le redémarrage attend que la courroie s'arrête.
- **Appui sur BOOT dans les 60 s** avant l'envoi : sans présence physique, rien ne s'installe. Un appui sur BOOT vaut pour un seul envoi. Le même appui autorise aussi un Start à distance pendant 30 s, comme avant.
- **Start refusé** pendant l'envoi et jusqu'au redémarrage.
- **Retour automatique à l'ancienne version** (rollback) : au premier démarrage, la nouvelle version doit avoir le réseau (Wi-Fi connecté ou point d'accès de réglage) au bout de 30 s. Sinon, au bout de 3 min, elle rend la main à l'ancienne. Une version qui plante en boucle revient aussi à l'ancienne. Une version footpod envoyée par OTA revient donc à la version précédente : elle n'aurait pas pu recevoir la mise à jour suivante.
- L'image est vérifiée (en-tête, somme de contrôle, puce) avant d'être activée.

## Mettre à jour
**Depuis le PC :**
1. Courroie arrêtée. Appuie sur **BOOT** sur le boîtier.
2. Dans les 60 s, dans PowerShell :
   ```
   pio run -e xiao_esp32c6_control_ota -t upload
   ```
   Si `soulstride.local` ne répond pas, ajoute `--upload-port 192.168.x.y`.
   Astuce : compile d'abord avec `pio run -e xiao_esp32c6_control_ota`, puis appuie sur BOOT, puis lance l'upload. La compilation dépasse souvent 60 s.
3. curl demande d'abord à SoulStride s'il accepte la mise à jour (`/update/ready`). S'il refuse, la commande s'arrête tout de suite avec la raison (BOOT, courroie), sans envoyer le fichier. Sinon curl envoie le firmware et affiche « Mise à jour reçue… ». SoulStride redémarre au bout de quelques secondes.

**Depuis le téléphone ou le navigateur :** http://soulstride.local/update (lien « Mise à jour » en bas de la page principale). Choisis `firmware.bin` (dans `.pio/build/xiao_esp32c6_control/`), appuie sur BOOT, puis sur Envoyer.

La page affiche la version et la partition en cours (`app0` ou `app1`) : elle change à chaque mise à jour réussie.

## Essai (à faire une fois)
1. **Premier flash par USB** de la version 0.2.0 : `pio run -e xiao_esp32c6_control -t upload`, puis `pio device monitor`.
2. http://soulstride.local/update affiche **0.2.0, partition app0**.
3. **Refus sans BOOT :** envoie la mise à jour sans appuyer sur BOOT → « Appuie sur BOOT… » (HTTP 403), rien ne change. ✅ 2026-12-20 : la page `/update` affiche 0.2.0 / app0 ; envoi direct refusé (403) ; `/update/ready` refuse en 0,6 s ; `pio run -e xiao_esp32c6_control_ota -t upload` s'arrête sur le refus sans envoyer le fichier.
4. **Mise à jour réelle :** BOOT puis upload. Attendu dans le log : `OTA: upload started`, `image written`, `rebooting`, puis au redémarrage `first boot of a new image` et, environ 30 s plus tard, `new image confirmed`. La page affiche **app1**. La montre retrouve le footpod.
5. **Rollback :** envoie par la page la version footpod (`.pio/build/xiao_esp32c6/firmware.bin`, compilée avec `pio run -e xiao_esp32c6`). Elle démarre, la montre peut la voir, mais elle n'a pas de réseau : au bout de 3 min, log `rolling back`, puis retour à la version contrôle sur l'autre partition.
6. *(Facultatif, supervisé, sur les rails, clé attachée)* Courroie en marche, BOOT puis upload → refusé (« Courroie en marche… »).
