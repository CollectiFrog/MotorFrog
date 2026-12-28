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
- Téléversement permis sans demander. ⚠️ Le moteur fait un tour à chaque boot, donc à chaque téléversement, puis part seul si Pixfrog envoie `c1`
- Un commit par changement, message clair. Partir d'un git propre, dans une branche dédiée
- S'arrêter et demander si : câblage à changer, chauffe ou bruit anormal signalé, même échec 3 fois
- Ce que le port série ne montre pas (rotation, vibration, chaleur) : demander à l'utilisateur, ne pas supposer
- Finir par un résumé : fait, testé, pas testé

## Projet
- Firmware Arduino, un seul fichier : `src/driver_ventillo.ino`
- Carte : ESP32-C3 à USB natif (profil `esp32-c3-devkitm-1`). Env `esp32-c3`, port détecté automatiquement (COM6 le 2026-12-27), `Serial` par l'USB de la puce
- Le nom du dossier dit Mega 1280 : faux. La version Mega 2560 est sur `wave-3ch`
- Driver : EasyDriver Geeetech, puce A3967SLBT
- Broches : STEP=4, DIR=5, MS1=6, MS2=7. NZR=10 (entrée Pixfrog, 5 V ramené à 3,3 V par 1 kΩ + 2 kΩ). ENABLE, SLP et RST non pilotés par le code
- `pio` hors PATH : `~/.platformio/penv/Scripts/pio.exe run`

## Conventions
- README : français, style TDAH, texte minimal
- Téléversement : mode Autonome seulement, ou accord explicite
- **Diff minimal** : l'utilisateur veut continuer à comprendre son code. Garder sa structure, pas de refactor, le moins de lignes possible
- Git : `main` = version de référence, sur ESP32-C3 depuis le 2026-12-28 (premier commit = firmware d'origine), `wave-3ch` = développement sur Mega, `esp32-c3` = migration ESP32-C3, rebasée sur `wave-3ch`

## Faits A3967
| MS1 | MS2 | Pas |
|---|---|---|
| L | L | 1 |
| H | L | 1/2 |
| L | H | 1/4 |
| H | H | 1/8 (défaut, pull-up) |

- ENABLE : actif bas (HIGH = sorties coupées)
- Courant réglable par potentiomètre, 150 à 750 mA/phase
- Avec la C3 : pont 3/5V (SJ2) soudé, logique en 3,3 V, 550 mA/phase au maximum. Remettre TP1 à la même tension qu'avant la soudure
- Source : https://www.schmalzhaus.com/EasyDriver/

## Fonctionnement
- STEP est généré par l'interruption d'un timer matériel (`stepTimer`, `onStepTimer()`) : l'UART, les `print` et `cos()` ne bloquent plus le moteur
- `loop()` : lit l'UART, puis toutes les `TICK_MS` (5 ms) appelle `ramp()` et `setMotorSpeed(wave())`
- `setMotorSpeed(v)` : règle l'alarme du timer à `TIMER_FREQ / (2 * v)` (1 tick = 1 µs). Sous `SPEED_MIN` (100 pas/s, choix de l'utilisateur), `stepOn` passe à faux : le timer tourne, STEP ne bouge plus. Alarme modifiable en marche : si le compteur l'a déjà dépassée, elle se déclenche tout de suite
- Pas de `randomSeed()` : sans lui, `random()` utilise le générateur matériel de la C3
- Avertissement `IRAM_ATTR` à la compilation (section `.iram1.1` ignorée) : sans effet, `onStepTimer()` est bien en RAM
- Vitesse en micro-pas/s. `vitessCible` et `vitessBase` sont signées (négatif = anti-horaire), `wave()` retourne une vitesse toujours positive
- `ramp()` : rapproche `vitessBase` de `vitessCible` de `RAMP_STEP` (10) par tick, depuis la vitesse actuelle. Ne jamais faire chuter la vitesse d'un coup : ça bloque un moteur lancé. Un changement de sens passe par 0
- `wave()` : `(1-cos)/2`, baisse la vitesse de `waveAmp` puis remonte, environ 3 s. But : relancer le moteur s'il a décroché. 80 % marche, 20 % ne relance rien
- `setChannel(n, x)` : applique un canal de 0 à 255. Appelé par l'UART (`c1 232`) et par `nzrRead()`
  - `c1` : 0-9 arrêt, 10-127 anti-horaire (rapide → lent), 128-137 arrêt, 138-255 horaire (lent → rapide). 10 et 255 = `SPEED_MAX`, 127 et 138 = `SPEED_MIN`. 0 = arrêt à cause du blackout DMX. Échelle choisie par l'utilisateur le 2026-12-28 (avant : 10-127 horaire, 138-255 anti-horaire, lent → rapide). Un fondu entre 0 et 128 passe par la pleine vitesse anti-horaire : pour un arrêt en scène, 132
  - `c2` : 0-9 pas de vague, 10-127 régulier (pause de 10 min → non-stop), 128-137 pas de vague, 138-255 aléatoire (pause moyenne de 10 min → 3 s). Courbe au cube
  - Aléatoire : pause = moyenne x `hasard` (0 à 2). `hasard` est tiré une seule fois, à la fin de chaque vague : `wave()` passe 200 fois par seconde, un tirage à chaque passage lancerait la vague presque tout de suite
  - `c3` : amplitude de la vague, 0 à 100 %
- `nzrRead()` : appelé à chaque tick. Le RMT reçoit une trame WS2815 de 1 pixel (24 bits, RGB = c1, c2, c3). Une trame qui ne fait pas 24 bits est ignorée. Pixfrog répète sa trame en continu, sans contrôle d'erreur
- Signal NZR perdu : tout est gardé pendant `NZR_PERDU_MS` (30 s), puis vitesse mini dans le même sens (`c1` 138 ou 127), sans vague. Si `c1` demandait l'arrêt, le ventilo reste arrêté. Choix de l'utilisateur
- Au boot : `bootTurn()` attend 500 ms puis fait un tour horaire (1595 micro-pas calculés sur 1600, 400 pas/s, 4,2 s, moteur 200 pas/tour en 1/8). Bloquant : UART et Pixfrog ne sont lus qu'après. Demandé par l'utilisateur
- Ensuite : `motorEnabled = true` mais `c1 0`, le moteur attend Pixfrog ou `c1` par l'UART. `s` : arrêt immédiat, prioritaire sur Pixfrog, puis `d` repart de 0
- Ouvrir **ou fermer** le port série peut redémarrer la carte (vu sur Mega et sur C3), donc arrêter le moteur et refaire un tour

## Audit 2026-12-26

Corrigé :
1. Table MS1/MS2 inversée (`m1` donnait 1/8, `m8` donnait plein pas)
2. Rampe : le moteur était figé pendant le calcul, puis sautait à la vitesse cible
3. Frappe lente dans le moniteur : figeait le moteur. Réglé par `monitor_filters = send_on_enter` dans `platformio.ini`, sans toucher au code

Connu, laissé tel quel :
- Avant Timer1, vitesse réelle un peu trop basse : 800 demandés, environ 780 mesurés à la webcam. À remesurer
- Le bloc `r` en commentaire appelle `rampUp()`, qui n'existe plus

Refusé par l'utilisateur, ne pas reproposer : couper le courant à l'arrêt (ENABLE), ralentir avant `stop`.

Vérifié : compilation Mega, et simulation avr8js du même code compilé pour Uno.
Avant les canaux, testé sur le vrai moteur avec les pales, filmé à la webcam : `v800` pendant 24 s avec 2 vagues, sans saut visible. `v400`, `s`, `d`, `ccw` OK.
Blocages provoqués par logiciel : 12/12 repartent seuls (détails : `docs/rapport-decrochage.md`, branche `tests-decrochage`).
Version avec canaux `c1`/`c2`/`c3`, `ramp()` et Timer1 (`e824f20`), testée par l'utilisateur le 2026-12-27 avec les pales :
- Beaucoup plus stable, ne saute plus de pas, même à pleine vitesse
- Si quelqu'un fait sauter le moteur, la vague le relance : garder la vague

Mode aléatoire de `c2` : pas testé.
Version ESP32-C3 : testée le 2026-12-27 sur la carte avec l'EasyDriver. Commandes, rampe et inversion OK par le port série, rotation confirmée par l'utilisateur. Les tests ci-dessus sont sur Mega.
NZR : compilé et téléversé le 2026-12-27, commandes USB et nouvelles vitesses OK. Réception de Pixfrog OK le 2026-12-28 (rack → satellite → XLR 2, sortie 8, univers 7) : `NZR: 6867CC` et 823 pas/s lus par USB (ancienne échelle de `c1`). **Pas testé** : perte de signal, sens anti-horaire depuis Pixfrog. Nouvelle échelle de `c1` (2026-12-28) : compilée, **pas encore téléversée ni testée**.

Cause probable des sauts d'avant : pas en retard (sans interruption) et rampe brutale, avec peu de marge à cause des pales. Part de chacun non mesurée.
Pas testé : chauffe.
