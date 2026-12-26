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
| `start` / `stop` | marche / arrêt |
| `cw` / `ccw` | sens |
| `v1600` | vitesse (10 à 10000, multiple de 10) |
| `m8` | micro-pas (1, 2, 4, 8) |
| `?` | état |

## 🧮 Vitesse

Moteur 200 pas/tour, en `m8` :

| Commande | tr/min |
|---|---|
| `v100` | 3,75 |
| `v1600` | 60 |
| `v8000` | 300 |

## 🆘 Souci ?

- **Vibre sans tourner** → baisse `v`, reste en `m8`
- **Chauffe à l'arrêt** → normal, `stop` ne coupe pas le courant
- **Pas de réponse** → 115200 bauds + touche Entrée
