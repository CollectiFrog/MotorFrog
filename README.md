# driver_ventillo

Pilote un moteur NEMA par Pixfrog (NZR) ou par USB. ESP32-C3 + EasyDriver (A3967).

## 🔌 Câblage

| C3 | EasyDriver |
|---|---|
| 4 | STEP |
| 5 | DIR |
| 6 | MS1 |
| 7 | MS2 |
| GND | GND |

| C3 | Pixfrog (XLR) |
|---|---|
| 10 | 2 (DATA), **par 1 kΩ + 2 kΩ** |
| GND | 1 |

Schéma complet : `cablage-esp32-c3.drawio`

⚠️ **Pont 3/5V de l'EasyDriver soudé avant de brancher la C3** : sinon il lui envoie du 5 V.

⚠️ **Ne jamais débrancher le moteur sous tension** : ça grille le driver.

## 🚀 Lancer

```
pio run -t upload
pio device monitor
```

Port : trouvé tout seul, **débranche la Mega avant**. ⚠️ Le ventilo **fait un tour** à chaque démarrage (après 0,5 s, pendant 4,2 s, rien ne l'arrête sauf couper le 12 V), puis attend Pixfrog, ou `c1 232`.

## ⌨️ Commandes

| Tape | Effet |
|---|---|
| `d` / `s` | marche / arrêt (ou `start` / `stop`) |
| `c1 232` | vitesse et sens |
| `c2 103` | pause entre deux vagues |
| `c3 204` | profondeur de la vague |
| `cw` / `ccw` | change le sens, garde la vitesse |
| `m8` | micro-pas (1, 2, 4, 8) |
| `?` | état |

## 🐸 Pixfrog

Sortie : WS2815, ordre **RGB**, 1 pixel, gamma ×10 = 10, master à 100 %.

| Pixel | Canal |
|---|---|
| R | `c1` |
| G | `c2` |
| B | `c3` |

- Pixfrog écrase ce que tu tapes en USB, sauf `s` et `d`
- **Signal perdu** : rien ne change pendant 30 s, puis vitesse mini sans vague, même sens. Un ventilo arrêté reste arrêté
- `?` affiche la dernière trame reçue : `NZR: E867CC` = `c1 232`, `c2 103`, `c3 204`

## 🎚️ Canaux (0 à 255)

| `c1` | Vitesse |
|---|---|
| 0 à 9 | arrêt |
| 10 à 127 | anti-horaire, **rapide → lent** |
| 128 à 137 | arrêt |
| 138 à 255 | horaire, lent → rapide |

⚠️ `c1 10` = **à fond à l'envers**. Pour un arrêt sans surprise (fondus) : `c1 132`.

| `c2` | Vagues |
|---|---|
| 0 à 9 | aucune |
| 10 à 127 | régulières, rares → non-stop |
| 128 à 137 | aucune |
| 138 à 255 | **aléatoires**, rares → fréquentes |

| Régulier | Pause | Aléatoire | Pause |
|---|---|---|---|
| `c2 10` | 10 min | `c2 138` | 0 à 20 min |
| `c2 70` | 1 min 10 | `c2 198` | 0 à 2 min 30 |
| `c2 103` | 5 s | `c2 228` | 0 à 20 s |
| `c2 127` | non-stop | `c2 255` | 0 à 6 s |

`c3` : profondeur de la vague, 0 = 0 %, 204 = 80 %, 255 = 100 %.

Au démarrage : un tour, puis `c1 0` (arrêt), `c2 103`, `c3 204`.

## 🌊 Vague

La vitesse baisse puis remonte (3 s). Relance le moteur s'il s'est bloqué.

⚠️ Pour que ça relance vite : `c3` à 204 ou plus, et `c2` entre 103 et 127, ou à 228 et plus.

## 🧮 Vitesse

Moteur 200 pas/tour, en `m8` :

| Horaire | Anti-horaire | pas/s | tr/min |
|---|---|---|---|
| `c1 138` | `c1 127` | 100 (mini) | 3,75 |
| `c1 190` | `c1 75` | 500 | 19 |
| `c1 229` | `c1 36` | 800 | 30 |
| `c1 255` | `c1 10` | 1000 | 37,5 |

## 🆘 Souci ?

- **Vibre sans tourner** → baisse la vitesse (`c1`), reste en `m8`
- **Se bloque et ne repart pas** → il faut une vague : `c2 103` et `c3 204`
- **Chauffe à l'arrêt** → normal, `stop` ne coupe pas le courant
- **S'arrête ou fait un tour quand on ouvre ou ferme le moniteur** → la carte a redémarré. Retape `c1 232`
- **Pas de réponse** → 115200 bauds + touche Entrée
