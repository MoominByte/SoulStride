# MQTT et Home Assistant

SoulStride publie l'état du tapis sur MQTT. Home Assistant le découvre tout seul (MQTT discovery) : un appareil **SoulStride** apparaît avec ses capteurs. Tu peux alors piloter un ventilateur, l'éclairage, etc. selon la vitesse ou l'état de la courroie.

**Lecture seule.** Home Assistant voit le tapis mais **ne peut pas le commander** : aucun message MQTT ne fait bouger la courroie. Versions Wi-Fi seulement (`xiao_esp32c6_control`).

## Réglage
1. Dans Home Assistant : un broker MQTT (module complémentaire **Mosquitto broker**) et l'intégration **MQTT**. Crée un utilisateur Home Assistant dédié (par exemple `soulstride`) : Mosquitto accepte les comptes Home Assistant.
2. Sur http://soulstride.local/setup, section **MQTT** : adresse du broker (l'IP de Home Assistant), port 1883, utilisateur, mot de passe. **Enregistrer et redémarrer.**
3. Dans Home Assistant : Paramètres → Appareils et services → MQTT → appareil **SoulStride**.

Broker vide = MQTT désactivé. Le mot de passe est stocké dans la NVS du XIAO (en clair, comme le mot de passe Wi-Fi).

## Entités
| Entité | Contenu |
|---|---|
| `sensor.soulstride_speed` | Vitesse (km/h) |
| `sensor.soulstride_incline` | Inclinaison (%) |
| `sensor.soulstride_distance` | Distance de la séance (m) |
| `sensor.soulstride_elapsed` | Temps de la séance (s) |
| `binary_sensor.soulstride_running` | Courroie en marche |
| `binary_sensor.soulstride_treadmill` | Tapis connecté au XIAO |
| `binary_sensor.soulstride_watch` | Montre connectée au footpod |

Les noms affichés sont en français (Vitesse, Inclinaison…). Les identifiants ci-dessus sont ceux que crée la découverte ; vérifie-les dans Home Assistant.

- État publié **chaque seconde courroie en marche**, toutes les 30 s à l'arrêt, et tout de suite quand la vitesse, l'inclinaison ou un état change.
- Si SoulStride s'éteint, les entités passent à « indisponible » (message de dernière volonté sur `soulstride/status`).
- Topics : `soulstride/state` (JSON), `soulstride/status` (`online` / `offline`), configs sous `homeassistant/…/soulstride_xxxxxx/…`.

## Exemples d'automatisations
Remplace `fan.ventilateur_tapis` et `light.salle_sport` par tes entités.

**Ventilateur proportionnel à la vitesse** (30 % à 5 km/h, 100 % à 12 km/h) :
```yaml
alias: Tapis - ventilateur selon la vitesse
mode: restart
trigger:
  - platform: state
    entity_id: sensor.soulstride_speed
condition:
  - condition: state
    entity_id: binary_sensor.soulstride_running
    state: "on"
action:
  - service: fan.set_percentage
    target:
      entity_id: fan.ventilateur_tapis
    data:
      percentage: >
        {% set v = states('sensor.soulstride_speed') | float(0) %}
        {{ [30, [100, (30 + (v - 5) * 10) | round(0)] | min] | max | int }}
```

**Éclairage allumé pendant la course, éteint 5 min après l'arrêt** (et ventilateur coupé) :
```yaml
alias: Tapis - lumière et ventilateur
mode: restart
trigger:
  - platform: state
    entity_id: binary_sensor.soulstride_running
    to: "on"
    id: start
  - platform: state
    entity_id: binary_sensor.soulstride_running
    to: "off"
    for: "00:05:00"
    id: stop
action:
  - choose:
      - conditions: "{{ trigger.id == 'start' }}"
        sequence:
          - service: light.turn_on
            target:
              entity_id: light.salle_sport
      - conditions: "{{ trigger.id == 'stop' }}"
        sequence:
          - service: light.turn_off
            target:
              entity_id: light.salle_sport
          - service: fan.turn_off
            target:
              entity_id: fan.ventilateur_tapis
```

Un ventilateur qui n'a que des vitesses fixes (prise connectée) : remplace `fan.set_percentage` par un `choose` sur des seuils de vitesse.

## Essai
1. Flash USB ou OTA de la version 0.3.0.
2. Réglage du broker sur `/setup`. Log attendu : `MQTT: connecting`, `MQTT: connected`, `Home Assistant discovery sent (7 entities)`.
3. Dans Home Assistant, l'appareil SoulStride montre les 7 entités ; « Tapis connecté » = activé.
4. Courroie en marche (au tapis ou par la page web) : la vitesse suit chaque seconde ; « Courroie en marche » passe à activé.
5. Débranche le XIAO : les entités passent à « indisponible » en moins d'une minute environ.
6. Redémarre Home Assistant : les entités reviennent (découverte renvoyée).
