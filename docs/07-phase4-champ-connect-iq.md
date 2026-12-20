# Phase 4 — champ Connect IQ « SoulStride Pente »

Le champ affiche l'**inclinaison du tapis** sur la montre et l'enregistre dans l'activité. Il enregistre aussi un **« D+ tapis »** : la distance du footpod multipliée par l'inclinaison, par activité et par tour.

## Principe : aucune connexion
La montre est déjà appairée à SoulStride comme footpod natif. Une app Connect IQ ne peut pas ouvrir sa propre connexion vers un appareil appairé comme capteur. SoulStride **diffuse donc l'inclinaison dans ses annonces Bluetooth**, et le champ se contente de les écouter.

- Donnée fabricant (AD 0xFF), identifiant 0xFFFF, puis inclinaison en sint16 LE au 0,1 % (0x7FFF = inconnue). Voir `lib/protocol/src/broadcast.h`.
- La diffusion est active dans toutes les versions du firmware : footpod, fake (2,5 % fixe) et control.
- **La montre cache aux apps Connect IQ les annonces d'un capteur qu'elle a appairé** (constaté sur l'epix Pro : 230 annonces reçues par le champ, aucune de SoulStride). Pendant que la montre est connectée, SoulStride diffuse donc l'inclinaison depuis une **seconde adresse, aléatoire et fixe**, dans une annonce non connectable qui ne contient que cette donnée. L'adresse publique revient dès que la montre se déconnecte, pour qu'elle puisse se reconnecter. Dans la version avec proxy, l'annonce reste connectable et complète.
- Tant qu'aucune pente n'est reçue, le champ affiche des compteurs de diagnostic `résultats/nommés SoulStride/trouvés par l'API/trouvés dans les octets bruts` ; ensuite, « -- » si plus rien n'arrive pendant 5 s.
- Journal sur la montre : créer `GARMIN\APPS\LOGS\SOULSTRIDEFIELD.TXT` (fichier vide).
- **Graphiques dans Garmin Connect :** ils ne s'affichent en général que pour une app installée depuis le Connect IQ Store. Avec une app copiée à la main, les données sont dans le fichier FIT, mais Connect ne les montre pas.

## Outils (Windows)
- JDK Temurin 21 ; Connect IQ SDK Manager (`%USERPROFILE%\ConnectIQ\sdk-manager`), avec le SDK et l'appareil **epix Pro (Gen 2) 51mm** téléchargés ; extension VS Code « Monkey C ».
- Clé de développeur : `developer_key` à la racine du dépôt, **ignorée par git**. Garde-en une copie : sans elle, impossible de mettre l'app à jour.

## Compiler
Dans VS Code : `Ctrl+Shift+P` → « Monkey C: Build for Device » → epix2pro51mm. Ou en ligne de commande, dans `ciq/SoulStrideField` :
```
monkeyc -f monkey.jungle -d epix2pro51mm -y ..\..\developer_key -o bin\SoulStrideField.prg -w -l 2
```

## Installer sur la montre (sideload)
1. Brancher la montre au PC en USB ; elle apparaît dans l'Explorateur (« epix Pro »).
2. Copier `ciq/SoulStrideField/bin/SoulStrideField.prg` dans `Internal Storage\GARMIN\APPS`.
3. Débrancher la montre.
4. Activité **Tapis de course** → maintenir MENU → Écrans de données → choisir un champ → **Connect IQ** → « SoulStride Pente ».

## Essai
1. Vérifier que le firmware diffuse : `python tools/ftms_probe.py adv 60` en changeant l'inclinaison sur le tapis (ou version fake : 2,5 % fixe).
2. Lancer l'activité Tapis de course : le footpod doit se connecter comme avant, et le champ doit afficher la pente puis suivre les changements en une ou deux secondes.
3. Après la course : dans Garmin Connect (application ou site), l'activité doit montrer un graphique « Pente » et le « D+ tapis » dans le résumé.
