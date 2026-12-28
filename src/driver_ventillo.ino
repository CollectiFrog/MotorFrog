/**
 * @file driver_ventillo.ino
 * @brief Pilotage d'un moteur pas-à-pas A3967/EasyDriver.
 * @details Contrôle par Pixfrog (NZR) ou port série, et modulation sinusoidale de vitesse pour ESP32-C3.
 */

// ===== INCLUDES =====

#include <math.h>

// ===== BROCHES =====

/** @name Broches matérielles
 * Broches selon le câblage utilisé.
 *  @{ */
const int PIN_STEP = 4; ///< Broche STEP du pilote moteur.
const int PIN_DIR = 5;  ///< Broche de sélection du sens DIR.
const int PIN_MS1 = 6;  ///< Première broche de réglage des micro-pas.
const int PIN_MS2 = 7;  ///< Deuxième broche de réglage des micro-pas.
const int PIN_NZR = 10; ///< Entrée NZR venant de Pixfrog.
/** @} */

// ===== RÉGLAGES =====

/** @name Réglages des canaux c1, c2, c3 (0 à 255)
 *  @{ */
#define CTRL_OFF_MAX 9          ///< 0 à 9 : arrêt (c1) / pas de vague (c2).
#define CTRL_LOW_MAX 127        ///< Fin de la moitié basse : anti-horaire (c1) / régulier (c2).
#define CTRL_MID_MAX 137        ///< Fin de la zone d'arrêt du milieu (au dessus : horaire / aléatoire).
#define SPEED_MAX 1000          ///< Vitesse maximale en pas/s, pour c1 = 10 ou 255.
#define SPEED_MIN 100           ///< Vitesse minimale en pas/s, pour c1 = 127 ou 138. En dessous : arrêt.
#define WAVE_PAUSE_MAX 600000.0 ///< Pause la plus longue entre deux vagues en ms (10 min), pour c2 = 10 ou 138.
#define WAVE_RANDOM_MIN 3000.0  ///< Pause moyenne la plus courte en aléatoire, en ms, pour c2 = 255.
/** @} */

/** @name Réglages de la rampe et de la vague
 *  @{ */
#define TICK_MS 5      ///< Période de calcul de ramp() et wave(), en ms.
#define RAMP_STEP 10   ///< Variation de vitesse à chaque tick, en pas/s.
#define WAVE_STEP 0.01 ///< Avance de la vague à chaque tick (environ 3 s par vague).
/** @} */

/** @name Timer de STEP
 *  @{ */
#define TIMER_FREQ 1000000.0 ///< Fréquence de comptage en Hz : 1 tick = 1 µs.
/** @} */

/** @name Entrée NZR
 *  @{ */
#define NZR_FREQ 10000000  ///< Mesure des impulsions : 1 tick = 0,1 µs.
#define NZR_SEUIL 6        ///< Impulsion plus longue que 0,6 µs = bit à 1.
#define NZR_FIN 200        ///< 20 µs sans impulsion = fin de trame.
#define NZR_PERDU_MS 30000 ///< Sans trame pendant ce temps : vitesse mini.
/** @} */

// ===== ÉTAT ===== 
int microstepFactor = 1;
bool motorEnabled = true;   // Prêt dès le démarrage, mais c1 = 0 : attend Pixfrog
float vitessCible = 0;      // Vitesse demandée par c1 (négative = anti-horaire)
float vitessBase = 0;       // Vitesse actuelle sans la vague (négative = anti-horaire)
float wavePause = -1;       // Pause entre deux vagues en ms (-1 = pas de vague)
bool waveRandom = false;    // Si vrai, wavePause est une moyenne et la pause est tirée au sort
float waveAmp = 0;          // Amplitude de la vague (0.0 à 1.0)
hw_timer_t *stepTimer;      // Timer matériel qui génère STEP
volatile bool stepOn = false; // Faux : le timer tourne, mais STEP ne bouge plus
rmt_data_t nzr[48];         // Impulsions reçues : 1 case = 1 bit
size_t nzrLen;              // Nombre d'impulsions reçues
uint32_t nzrTrame = 0;      // Dernière trame valide : c1, c2, c3

// ===== FCT MOTEUR =====

/**
 * @brief Configure le mode de micro-pas A3967.
 * @param mode Facteur demandé : 1, 2, 4 ou 8.
 */
void setMicrostepping(int mode)
{
  digitalWrite(PIN_MS1, mode == 2 || mode == 8);
  digitalWrite(PIN_MS2, mode == 4 || mode == 8);
  microstepFactor = mode;
}

/** @brief Interruption du timer : bascule STEP, quoi que fasse loop(). */
void IRAM_ATTR onStepTimer()
{
  if (stepOn)
    digitalWrite(PIN_STEP, !digitalRead(PIN_STEP));
}

/**
 * @brief Règle la vitesse du moteur. Le timer fait le reste.
 * @param v Vitesse en pas/s, toujours positive.
 */
void setMotorSpeed(float v)
{
  stepOn = v >= SPEED_MIN;
  if (stepOn)
    timerAlarm(stepTimer, TIMER_FREQ / (2 * v), true, 0); // 2 interruptions par pas : STEP monte, puis descend
}

// ===== FCT VITESSE =====

/** @brief Vrai si le moteur tourne en sens horaire (ou est à l'arrêt). */
inline bool isClockwise()
{
  return vitessBase >= 0;
}

/**
 * @brief Rapproche vitessBase de vitessCible d'un petit pas, sans attendre.
 * @details Un changement de sens passe par 0 : la vitesse change de signe.
 */
void ramp()
{
  if (vitessBase < vitessCible)
    vitessBase = min(vitessBase + RAMP_STEP, vitessCible);
  else
    vitessBase = max(vitessBase - RAMP_STEP, vitessCible);

  digitalWrite(PIN_DIR, isClockwise() ? HIGH : LOW);
}

/**
 * @brief Ajoute la vague à vitessBase.
 * @return Vitesse à envoyer au moteur en pas/s, toujours positive.
 */
float wave()
{
  static float WaveIncr = 0;         // Position dans la vague (0 à 2 pi, 0 = en pause)
  static unsigned long lastWave = 0; // Fin de la dernière vague
  static float hasard = 1;           // Entre 0 et 2, tiré une seule fois par pause

  // Si le temps a dépassé l'heure de la prochaine vague, la pause est finie
  float pause = waveRandom ? wavePause * hasard : wavePause;
  bool enPause = wavePause < 0 || millis() - lastWave < pause;
  if (WaveIncr > 0 || !enPause) // une vague commencée va jusqu'au bout
    WaveIncr += WAVE_STEP;
  if (WaveIncr > TWO_PI)
  {
    WaveIncr = 0;
    lastWave = millis();
    hasard = random(0, 201) / 100.0;
  }
  return abs(vitessBase) * (1 - (1 - cos(WaveIncr)) / 2 * waveAmp);
}

// ===== FCT CONVERT DMX =====

/**
 * @brief Convertit la valeur du canal c1 en vitesse moteur.
 * @param x Valeur DMX comprise entre 0 et 255.
 * @return Vitesse en pas/s : négative = anti-horaire, 0 = arrêt, positive = horaire.
 */
int ctrlToSpeed(int x)
{
  if (x <= CTRL_OFF_MAX)
    return 0;
  if (x <= CTRL_LOW_MAX)
    return map(x, CTRL_OFF_MAX + 1, CTRL_LOW_MAX, -SPEED_MAX, -SPEED_MIN);
  if (x <= CTRL_MID_MAX)
    return 0;
  return map(x, CTRL_MID_MAX + 1, 255, SPEED_MIN, SPEED_MAX);
}

/**
 * @brief Convertit la valeur du canal c2 en pause entre vagues.
 * @param x Valeur DMX comprise entre 0 et 255.
 * @param[out] aleatoire Mis à vrai si la pause doit être tirée au sort.
 * @return Pause en ms (moyenne si aléatoire), -1 pour aucune vague ou 0 pour un fonctionnement continu.
 */
float ctrlToWavePause(int x, bool &aleatoire)
{
  aleatoire = x > CTRL_MID_MAX;
  if (x <= CTRL_OFF_MAX || (x > CTRL_LOW_MAX && x <= CTRL_MID_MAX))
    return -1;

  int debut = aleatoire ? CTRL_MID_MAX + 1 : CTRL_OFF_MAX + 1;
  int fin = aleatoire ? 255 : CTRL_LOW_MAX;
  float r = (fin - x) / (float)(fin - debut); // 1 = rare, 0 = fréquent
  float pause = WAVE_PAUSE_MAX * r * r * r;   // cube : plus de finesse sur les pauses courtes
  return aleatoire ? pause + WAVE_RANDOM_MIN : pause;
}

/**
 * @brief Convertit la valeur du canal c3 en amplitude normalisée.
 * @param x Valeur DMX comprise entre 0 et 255.
 * @return Amplitude comprise entre 0.0 et 1.0.
 */
float ctrlToWaveAmp(int x)
{
  return x / 255.0;
}

/**
 * @brief Applique la valeur d'un canal, reçue par l'UART ou par Pixfrog.
 * @param n Numéro du canal : 1 = vitesse, 2 = pause entre vagues, 3 = amplitude.
 * @param x Valeur comprise entre 0 et 255.
 */
void setChannel(int n, int x)
{
  x = constrain(x, 0, 255);
  if (n == 1)
    vitessCible = ctrlToSpeed(x);
  if (n == 2)
    wavePause = ctrlToWavePause(x, waveRandom);
  if (n == 3)
    waveAmp = ctrlToWaveAmp(x);
}

// ===== FCT NZR =====

/** @brief Attend la prochaine trame, sans bloquer. */
void nzrListen()
{
  nzrLen = 48;
  rmtReadAsync(PIN_NZR, nzr, &nzrLen);
}

/** @brief Lit la trame de Pixfrog et applique les 3 canaux. */
void nzrRead()
{
  static unsigned long lastNzr = 0; // Heure de la dernière trame (0 = pas de signal)

  if (rmtReceiveCompleted(PIN_NZR))
  {
    if (nzrLen == 24) // sinon trame prise en cours de route : ignorée
    {
      for (int i = 0; i < 24; i++)
        nzrTrame = (nzrTrame << 1) | (nzr[i].duration0 > NZR_SEUIL);
      nzrTrame &= 0xFFFFFF; // garde les 24 derniers bits
      setChannel(1, nzrTrame >> 16);
      setChannel(2, (nzrTrame >> 8) & 255);
      setChannel(3, nzrTrame & 255);
      lastNzr = millis();
    }
    nzrListen();
  }

  if (lastNzr > 0 && millis() - lastNzr > NZR_PERDU_MS)
  {
    if (vitessCible != 0)                       // un ventilo arrêté reste arrêté
      setChannel(1, vitessCible > 0 ? 138 : 127); // vitesse mini, même sens
    setChannel(2, 0);                           // pas de vague
    setChannel(3, 0);
    lastNzr = 0;
  }
}

// ===== COMMANDES UART =====

/** @brief Affiche l'état courant du moteur sur le port série. */
void printStatus()
{
  Serial.print(F("Etat: "));
  Serial.print(motorEnabled ? F("MARCHE") : F("STOP"));
  Serial.print(F(" | Sens: "));
  Serial.print(isClockwise() ? F("HORAIRE (CW)") : F("ANTI-HORAIRE (CCW)"));
  Serial.print(F(" | Vitesse: "));
  Serial.print(abs(vitessBase), 1);
  Serial.print(F(" pas/s | Micro-pas: 1/"));
  Serial.print(microstepFactor);
  Serial.print(F(" | NZR: "));
  Serial.println(nzrTrame, HEX);
}

/**
 * @brief Interprète une commande reçue sur le port série.
 * @param cmd Ligne de commande à analyser.
 */
void handleCommand(String cmd)
{
  cmd.trim();
  cmd.toLowerCase();
  if (cmd.length() == 0)
    return;

  if (cmd == "cw" || cmd == "h" || cmd == "+")
  {
    vitessCible = abs(vitessCible);
    Serial.println(F("OK -> Sens horaire (CW)"));
  }
  else if (cmd == "ccw" || cmd == "a" || cmd == "-")
  {
    vitessCible = -abs(vitessCible);
    Serial.println(F("OK -> Sens anti-horaire (CCW)"));
  }
  else if (cmd == "stop" || cmd == "s")
  {
    motorEnabled = false;
    vitessBase = 0; // on repartira de 0
    stepOn = false; // plus aucun pas, tout de suite
    Serial.println(F("OK -> Moteur arrete"));
  }
  else if (cmd == "start" || cmd == "d")
  {
    motorEnabled = true;
    Serial.println(F("OK -> Moteur demarre"));
  }
  else if (cmd[0] == 'c' && cmd[1] >= '1' && cmd[1] <= '3')
  {
    // Exemple : c1 104
    setChannel(cmd[1] - '0', cmd.substring(2).toInt());
    Serial.print(F("OK -> "));
    Serial.println(cmd);
  }
  else if (cmd.startsWith("m"))
  {
    // Exemple : m1, m2, m4, m8
    int mode = cmd.substring(1).toInt();
    if (mode == 1 || mode == 2 || mode == 4 || mode == 8)
    {
      setMicrostepping(mode);
      Serial.print(F("OK -> Micro-pas regle sur 1/"));
      Serial.println(mode);
    }
    else
    {
      Serial.println(F("Erreur : utilisez m1, m2, m4 ou m8"));
    }
  }
  else if (cmd == "status" || cmd == "?")
  {
    printStatus();
  }
  else
  {
    Serial.println(F("Commandes : c1 <0-255> vitesse | c2 <0-255> pause vague | c3 <0-255> amplitude | cw / ccw | stop / start | m<1|2|4|8> | status"));
  }
}

// ===== FCT SETUP / LOOP =====

/** @brief Fait un tour au démarrage (environ 1600 micro-pas, en 1/8). */
void bootTurn()
{
  delay(500); // attend un peu après la mise sous tension
  vitessCible = 400;
  for (int t = 0; t < 4200; t += TICK_MS)
  {
    if (t >= 4000)
      vitessCible = 0; // les 0,2 s restantes servent à ralentir
    ramp();
    setMotorSpeed(vitessBase);
    delay(TICK_MS);
  }
}

/** @brief Initialise la communication série, les broches et le pilote moteur. */
void setup()
{
  Serial.begin(115200);
  Serial.setTimeout(20); // une ligne incomplète ne bloque que 20 ms

  pinMode(PIN_STEP, OUTPUT);
  pinMode(PIN_DIR, OUTPUT);
  pinMode(PIN_MS1, OUTPUT);
  pinMode(PIN_MS2, OUTPUT);

  digitalWrite(PIN_STEP, LOW);
  digitalWrite(PIN_DIR, HIGH);
  setMicrostepping(8); // 1/8 par defaut

  // Timer de STEP : setMotorSpeed() règle la durée entre deux interruptions
  stepTimer = timerBegin(TIMER_FREQ);
  timerAttachInterrupt(stepTimer, &onStepTimer);

  // Entrée NZR
  rmtInit(PIN_NZR, RMT_RX_MODE, RMT_MEM_NUM_BLOCKS_1, NZR_FREQ);
  rmtSetRxMaxThreshold(PIN_NZR, NZR_FIN);
  nzrListen();

  Serial.println(F("=== Controle Moteur A3967 pret ==="));
  Serial.println(F("Commandes : c1 232, c2 103, c3 204, cw, ccw, stop, start, m8, status"));

  // Valeurs au démarrage, avant la première trame
  setChannel(1, 0);   // arrêt
  setChannel(2, 103); // une vague toutes les 5 s, régulière
  setChannel(3, 204); // amplitude 80 %
  printStatus();
  bootTurn();
}

/**
 * @brief Boucle principale Arduino.
 * @details Lit les commandes série, calcule la modulation de vitesse et pilote le moteur.
 */
void loop()
{
  // Lecture des commandes sur le port serie
  if (Serial.available() > 0)
    handleCommand(Serial.readStringUntil('\n'));

  // Calcul de la vitesse toutes les TICK_MS
  static unsigned long lastTick = 0;
  if (millis() - lastTick >= TICK_MS)
  {
    lastTick = millis();
    nzrRead();
    if (motorEnabled)
      ramp();
    setMotorSpeed(wave());
  }
}
