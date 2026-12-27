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
- Téléversement permis sans demander. Le moteur attend `d` au boot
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
- Git : `main` = code de l'utilisateur (premier commit = firmware d'origine), `wave-3ch` = développement en cours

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
- STEP est généré par l'interruption Timer1 : l'UART, les `print` et `cos()` ne bloquent plus le moteur
- `loop()` : lit l'UART, puis toutes les `TICK_MS` (5 ms) appelle `ramp()` et `setMotorSpeed(wave())`
- `setMotorSpeed(v)` : écrit `TIMER1_FREQ / (2 * v)` dans `TIMER1_TOP` (define de `OCR1A`, 1 tick = 0,5 µs). Sous `SPEED_MIN` (16 pas/s), coupe l'interruption (`TIMER1_IRQ_OFF()`). Timer1 en mode 15 : `OCR1A` est tamponné, donc modifiable en marche. Ne pas passer en mode CTC (non tamponné)
- Timer1 occupé : pas de PWM sur les broches 11 et 12
- Vitesse en micro-pas/s. `vitessCible` et `vitessBase` sont signées (négatif = anti-horaire), `wave()` retourne une vitesse toujours positive
- `ramp()` : rapproche `vitessBase` de `vitessCible` de `RAMP_STEP` (10) par tick, depuis la vitesse actuelle. Ne jamais faire chuter la vitesse d'un coup : ça bloque un moteur lancé. Un changement de sens passe par 0
- `wave()` : `(1-cos)/2`, baisse la vitesse de `waveAmp` puis remonte, environ 3 s. But : relancer le moteur s'il a décroché. 80 % marche, 20 % ne relance rien
- `setChannel(n, x)` : applique un canal de 0 à 255. Appelé par l'UART (`c1 104`), et plus tard par le DMX
  - `c1` : 0-9 arrêt, 10-127 horaire, 128-137 arrêt, 138-255 anti-horaire. 0 = arrêt à cause du blackout DMX
  - `c2` : 0-9 pas de vague, 10-127 régulier (pause de 10 min → non-stop), 128-137 pas de vague, 138-255 aléatoire (pause moyenne de 10 min → 3 s). Courbe au cube
  - Aléatoire : pause = moyenne x `hasard` (0 à 2). `hasard` est tiré une seule fois, à la fin de chaque vague : `wave()` passe 200 fois par seconde, un tirage à chaque passage lancerait la vague presque tout de suite
  - `c3` : amplitude de la vague, 0 à 100 %
- Au boot : `motorEnabled = false`, le moteur attend `d`. `s` : arrêt immédiat, puis `d` repart de 0
- Ouvrir **ou fermer** le port série redémarre la carte, donc arrête le moteur

## Audit 2026-12-26

Corrigé :
1. Table MS1/MS2 inversée (`m1` donnait 1/8, `m8` donnait plein pas)
2. Rampe : le moteur était figé pendant le calcul, puis sautait à la vitesse cible
3. Frappe lente dans le moniteur : figeait le moteur. Réglé par `monitor_filters = send_on_enter` dans `platformio.ini`, sans toucher au code

Connu, laissé tel quel :
- Avant Timer1, vitesse réelle un peu trop basse : 800 demandés, environ 780 mesurés à la webcam. À remesurer
- Le bloc `r` en commentaire appelle `rampUp()`, qui n'existe plus
- L'en-tête du fichier dit Mega 1280, la carte est une 2560

Refusé par l'utilisateur, ne pas reproposer : couper le courant à l'arrêt (ENABLE), ralentir avant `stop`.

Vérifié : compilation Mega, et simulation avr8js du même code compilé pour Uno.
Avant les canaux, testé sur le vrai moteur avec les pales, filmé à la webcam : `v800` pendant 24 s avec 2 vagues, sans saut visible. `v400`, `s`, `d`, `ccw` OK.
Blocages provoqués par logiciel : 12/12 repartent seuls (détails : `docs/rapport-decrochage.md`, branche `tests-decrochage`).
Version avec canaux `c1`/`c2`/`c3`, `ramp()` et Timer1 (`e824f20`), testée par l'utilisateur le 2026-12-27 avec les pales :
- Beaucoup plus stable, ne saute plus de pas, même à pleine vitesse
- Si quelqu'un fait sauter le moteur, la vague le relance : garder la vague

Mode aléatoire de `c2` : ni compilé ni testé.

Cause probable des sauts d'avant : pas en retard (sans interruption) et rampe brutale, avec peu de marge à cause des pales. Part de chacun non mesurée.
Pas testé : chauffe.
