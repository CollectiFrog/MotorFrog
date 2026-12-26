# driver_ventillo

Pilote un moteur NEMA par USB. Mega 2560 + EasyDriver (A3967).

## 🔌 Câblage

| Mega | EasyDriver |
|---|---|
| 2 | STEP |
| 3 | DIR |
| 4 | MS1 |
| 5 | MS2 |
| GND | GND |

⚠️ **Ne jamais débrancher le moteur sous tension** : ça grille le driver.

## 🚀 Lancer

```
pio run -t upload
pio device monitor
```

Port : `COM5`. Le moteur est **à l'arrêt** au boot : tape `d`.

## ⌨️ Commandes

| Tape | Effet |
|---|---|
| `d` / `s` | marche / arrêt (ou `start` / `stop`) |
| `c1 104` | vitesse et sens |
| `c2 205` | pause entre deux vagues |
| `c3 204` | profondeur de la vague |
| `cw` / `ccw` | change le sens, garde la vitesse |
| `m8` | micro-pas (1, 2, 4, 8) |
| `?` | état |

## 🎚️ Canaux (0 à 255)

| `c1` | Vitesse |
|---|---|
| 0 à 9 | arrêt |
| 10 à 127 | horaire, lent → rapide |
| 128 à 137 | arrêt |
| 138 à 255 | anti-horaire, lent → rapide |

| `c2` | Pause entre deux vagues |
|---|---|
| 0 à 9 | pas de vague |
| 10 | 10 min |
| 128 | 1 min 24 |
| 205 | 5 s |
| 255 | non-stop |

`c3` : profondeur de la vague, 0 = 0 %, 204 = 80 %, 255 = 100 %.

Au démarrage : `c1 104`, `c2 205`, `c3 204`.

## 🌊 Vague

La vitesse baisse puis remonte (3 s). Relance le moteur s'il s'est bloqué.

⚠️ Garde `c3` à 204 ou plus : à 20 %, la vague ne relance rien.

## 🧮 Vitesse

Moteur 200 pas/tour, en `m8` :

| Horaire | Anti-horaire | pas/s | tr/min |
|---|---|---|---|
| `c1 21` | `c1 149` | 100 | 3,75 |
| `c1 68` | `c1 196` | 500 | 19 |
| `c1 104` | `c1 231` | 800 | 30 |
| `c1 127` | `c1 255` | 1000 | 37,5 |

## 🆘 Souci ?

- **Vibre sans tourner** → baisse la vitesse (`c1`), reste en `m8`
- **Se bloque et ne repart pas** → il faut une vague : `c2 205` et `c3 204`
- **Chauffe à l'arrêt** → normal, `stop` ne coupe pas le courant
- **S'arrête quand on ouvre ou ferme le moniteur** → normal, ça redémarre la carte. Retape `d`
- **Pas de réponse** → 115200 bauds + touche Entrée
