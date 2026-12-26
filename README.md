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

Port : `COM5`. Le moteur **démarre tout seul** au boot.

## ⌨️ Commandes

| Tape | Effet |
|---|---|
| `d` / `s` | marche / arrêt (ou `start` / `stop`) |
| `cw` / `ccw` | sens |
| `v800` | vitesse (10 à 2000, multiple de 10) |
| `p80` | profondeur de la vague, en % (0 = pas de vague) |
| `m8` | micro-pas (1, 2, 4, 8) |
| `?` | état |

## 🌊 Vague

Toutes les 15 s, la vitesse baisse puis remonte (3 s). Aide le moteur à raccrocher s'il a sauté.

## 🧮 Vitesse

Moteur 200 pas/tour, en `m8` :

| Commande | tr/min |
|---|---|
| `v100` | 3,75 |
| `v1600` | 60 |
| `v2000` | 75 |

## 🆘 Souci ?

- **Vibre sans tourner** → baisse `v`, reste en `m8`
- **Chauffe à l'arrêt** → normal, `stop` ne coupe pas le courant
- **Repart quand on ferme le moniteur** → normal, ça redémarre la carte. Pour l'arrêter : couper le 12 V
- **Pas de réponse** → 115200 bauds + touche Entrée
