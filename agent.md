# agent.md

Contexte pour agents IA. À mettre à jour à chaque changement de comportement.

## Modes

**Par défaut : Assistant.** Seul l'utilisateur change de mode (« passe en mode autonome » / « passe en mode assistant »). Annoncer le mode à chaque changement.

### 🧑‍🏫 Assistant
- Dès que tu vois quelque chose : en parler, expliquer, proposer quoi faire
- Lire le code : oui
- Par défaut : ne pas coder, compiler, téléverser ni committer
- Modifier du code : seulement si l'utilisateur le demande, **et** avec l'un des deux :
  - diff montré dans le chat, puis validé par l'utilisateur avant application
  - liberté donnée explicitement pour une tâche (valable pour cette tâche seulement)
- Ensuite, retour à la règle par défaut

### 🤖 Autonome
- Boucle : modifier → compiler → téléverser → tester par le port série → corriger → recommencer
- Téléversement permis sans demander. Le moteur démarre au boot
- Un commit par changement, message clair. Partir d'un git propre, dans une branche dédiée
- S'arrêter et demander si : câblage à changer, chauffe ou bruit anormal signalé, même échec 3 fois
- Ce que le port série ne montre pas (rotation, vibration, chaleur) : demander à l'utilisateur, ne pas supposer
- Finir par un résumé : fait, testé, pas testé

## Projet
- Firmware Arduino, un seul fichier : `src/driver_ventillo.ino`
- Carte : SainSmart Mega 2560 (le nom du dossier dit 1280 : faux). Env `megaatmega2560`, COM5, 115200 bauds
- Driver : EasyDriver Geeetech, puce A3967SLBT
- Broches : STEP=2, DIR=3, MS1=4, MS2=5. ENABLE, SLP et RST non pilotés par le code
- `pio` hors PATH : `~/.platformio/penv/Scripts/pio.exe run`

## Conventions
- README : français, style TDAH, texte minimal
- Téléversement : mode Autonome seulement, ou accord explicite
- **Diff minimal** : l'utilisateur veut continuer à comprendre son code. Garder sa structure, pas de refactor, le moins de lignes possible
- Git : branche `master`, premier commit = firmware d'origine

## Faits A3967
| MS1 | MS2 | Pas |
|---|---|---|
| L | L | 1 |
| H | L | 1/2 |
| L | H | 1/4 |
| H | H | 1/8 (défaut, pull-up) |

- ENABLE : actif bas (HIGH = sorties coupées)
- Courant réglable par potentiomètre, 150 à 750 mA/phase
- Source : https://www.schmalzhaus.com/EasyDriver/

## Fonctionnement
- `loop()` : lit une commande série, puis appelle `runMotor()`
- `runMotor()` : génère les impulsions STEP. À appeler en boucle, sinon le moteur s'arrête
- Vitesse en micro-pas/s
- `rampUp()` : 0,2 s à 150, puis +10 toutes les 5 ms. Ne pas repartir de 10 : ça bloque un moteur lancé. Lancée au boot et après chaque commande, sauf `?` et `p`. Commandes lues seulement après la rampe
- Vague (dans `loop()`) : `(1-cos(inc))/2`, de `vitessBase` à `vitessBase * (1 - VaguePercent/100)` et retour, environ 3 s, puis pause 5 s. But : relancer le moteur s'il a décroché. `p<0-100>` règle `VaguePercent`
- `v` accepte 10 à 2000
- Ouvrir **ou fermer** le port série redémarre la carte : le moteur repart, même après `stop`

## Audit 2026-12-26

Corrigé :
1. Table MS1/MS2 inversée (`m1` donnait 1/8, `m8` donnait plein pas)
2. Rampe : le moteur était figé pendant le calcul, puis sautait à la vitesse cible
3. Frappe lente dans le moniteur : figeait le moteur. Réglé par `monitor_filters = send_on_enter` dans `platformio.ini`, sans toucher au code

Connu, laissé tel quel :
- Vitesse réelle trop basse en simulation : `v1000` environ 930, `v5000` environ 3900, `v10000` environ 7300 à 8300
- `v65546` accepté comme `v10` (int 16 bits)
- Message d'erreur : dit « entre 1 et 10000 », la vraie plage est 10 à 2000
- L'aide cite `r` (en commentaire dans le code) et oublie `p`
- Le moteur démarre seul au boot

Refusé par l'utilisateur, ne pas reproposer : couper le courant à l'arrêt (ENABLE), ralentir avant `stop`.

Vérifié : compilation Mega, et simulation avr8js du même code compilé pour Uno.
Testé sur le vrai moteur avec les pales, filmé à la webcam : `v800` pendant 24 s avec 2 vagues, sans saut visible. `v400`, `s`, `d`, `ccw` OK.
Blocages provoqués par logiciel : 12/12 repartent seuls (détails : `docs/rapport-decrochage.md`, branche `tests-decrochage`).
Pas testé : blocage à la main, chauffe.
