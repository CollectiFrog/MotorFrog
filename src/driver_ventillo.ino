/**
 * @file driver_ventillo.ino
 * @brief Pilotage d'un moteur pas-à-pas A3967/EasyDriver.
 * @details Contrôle série et modulation sinusoidale de vitesse pour Arduino Mega 1280.
 * @author
 * @date
 */

// ===== INCLUDES =====

#include <limits.h>
#include <math.h>

// ===== BROCHES =====

/** @name Broches matérielles
 * Broches selon le câblage utilisé.
 *  @{ */
const int PIN_STEP = 2; ///< Broche STEP du pilote moteur.
const int PIN_DIR = 3;  ///< Broche de sélection du sens DIR.
const int PIN_MS1 = 4;  ///< Première broche de réglage des micro-pas.
const int PIN_MS2 = 5;  ///< Deuxième broche de réglage des micro-pas.
/** @} */

// ===== RÉGLAGES =====      tous les define

/** @name Réglages des canaux c1, c2, c3 (0 à 255)
 *  @{ */
#define CTRL_OFF_MAX 9          ///< 0 à 9 : arrêt (c1) / pas de vague (c2).
#define CTRL_CW_MAX 127         ///< c1 : fin du sens horaire.
#define CTRL_STOP_MAX 137       ///< c1 : fin de la zone d'arrêt du milieu (au dessus : anti-horaire).
#define SPEED_MAX 1000          ///< Vitesse maximale en pas/s, pour c1 = 127 ou 255.
#define WAVE_PAUSE_MAX 600000.0 ///< Pause maximale de vague en ms (10 min), pour c2 = 10.
/** @} */

/** @name Réglages de la rampe et de la vague
 *  @{ */
#define TICK_MS 5      ///< Période de calcul de ramp() et wave(), en ms.
#define RAMP_STEP 10   ///< Variation de vitesse à chaque tick, en pas/s.
#define WAVE_STEP 0.01 ///< Avance de la vague à chaque tick (environ 3 s par vague).
/** @} */

// ===== ÉTAT =====          variables
int microstepFactor = 1;
bool motorEnabled = false;
bool dirClockwise = true;   // Sens réel, mis à jour par ramp()
float vitessCible = 0;      // Vitesse demandée par c1 (négative = anti-horaire)
float vitessBase = 0;       // Vitesse actuelle sans la vague (négative = anti-horaire)
float stepsPerSecond = 0;   // Vitesse envoyée au moteur, vague comprise (toujours positive)
float wavePause = -1;       // Pause entre deux vagues en ms (-1 = pas de vague)
float waveAmp = 0;          // Amplitude de la vague (0.0 à 1.0)
float WaveIncr = 0;         // Position dans la vague (0 à 2 pi, 0 = en pause)
unsigned long lastWave = 0; // Fin de la dernière vague

unsigned long lastStepMicros = 0;
bool stepPinState = LOW;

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

/**
 * @brief Génère les impulsions STEP du moteur sans blocage série.
 * @details La vitesse utilisée est celle de stepsPerSecond.
 */
void runMotor()
{
  // Generation des impulsions STEP sans bloquer la reception serie
  if (motorEnabled && stepsPerSecond > 0.0)
  {
    unsigned long halfPeriodMicros = (unsigned long)(500000.0 / stepsPerSecond);
    if (halfPeriodMicros < 20)
      halfPeriodMicros = 20; // Garde-fou frequence max

    unsigned long now = micros();
    if (now - lastStepMicros >= halfPeriodMicros)
    {
      lastStepMicros = now;
      stepPinState = !stepPinState;
      digitalWrite(PIN_STEP, stepPinState);
    }
  }
}

// ===== FCT VITESSE =====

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

  if (vitessBase != 0)
  {
    dirClockwise = vitessBase > 0;
    digitalWrite(PIN_DIR, dirClockwise ? HIGH : LOW);
  }
}

/**
 * @brief Calcule stepsPerSecond : vitessBase avec la vague par-dessus.
 */
void wave()
{
  // Si le temps a dépassé l'heure de la prochaine vague, la pause est finie
  bool enPause = wavePause < 0 || millis() - lastWave < wavePause;
  if (WaveIncr > 0 || !enPause) // une vague commencée va jusqu'au bout
    WaveIncr += WAVE_STEP;
  if (WaveIncr > TWO_PI)
  {
    WaveIncr = 0;
    lastWave = millis();
  }
  stepsPerSecond = abs(vitessBase) * (1 - (1 - cos(WaveIncr)) / 2 * waveAmp);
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
  if (x <= CTRL_CW_MAX)
    return map(x, CTRL_OFF_MAX, CTRL_CW_MAX, 0, SPEED_MAX);
  if (x <= CTRL_STOP_MAX)
    return 0;
  return map(x, CTRL_STOP_MAX, 255, 0, -SPEED_MAX);
}

/**
 * @brief Convertit la valeur du canal c2 en pause entre vagues.
 * @param x Valeur DMX comprise entre 0 et 255.
 * @return Pause en ms, -1 pour aucune vague ou 0 pour un fonctionnement continu.
 */
float ctrlToWavePause(int x)
{
  if (x <= CTRL_OFF_MAX)
    return -1;
  float r = (255 - x) / (float)(255 - CTRL_OFF_MAX - 1);
  return WAVE_PAUSE_MAX * r * r * r; // cube : plus de finesse sur les pauses courtes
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
 * @brief Applique la valeur d'un canal. Servira aussi pour le DMX.
 * @param n Numéro du canal : 1 = vitesse, 2 = pause entre vagues, 3 = amplitude.
 * @param x Valeur comprise entre 0 et 255.
 */
void setChannel(int n, int x)
{
  x = constrain(x, 0, 255);
  if (n == 1)
    vitessCible = ctrlToSpeed(x);
  if (n == 2)
    wavePause = ctrlToWavePause(x);
  if (n == 3)
    waveAmp = ctrlToWaveAmp(x);
}

// ===== COMMANDES UART =====

/** @brief Affiche l'état courant du moteur sur le port série. */
void printStatus()
{
  Serial.print(F("Etat: "));
  Serial.print(motorEnabled ? F("MARCHE") : F("STOP"));
  Serial.print(F(" | Sens: "));
  Serial.print(dirClockwise ? F("HORAIRE (CW)") : F("ANTI-HORAIRE (CCW)"));
  Serial.print(F(" | Vitesse: "));
  Serial.print(stepsPerSecond, 1);
  Serial.print(F(" pas/s | Micro-pas: 1/"));
  Serial.println(microstepFactor);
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
    digitalWrite(PIN_STEP, LOW);
    Serial.println(F("OK -> Moteur arrete"));
  }
  else if (cmd == "start" || cmd == "d")
  {
    motorEnabled = true;
    Serial.println(F("OK -> Moteur demarre"));
    // } else if (cmd == "r") {
    //   // Reset : arrêt, pause, puis rampe jusqu'à la dernière vitesse
    //   motorEnabled = false;
    //   delay(10); // laisse les pales s'arrêter
    //   rampUp(vitessBase);
    //   Serial.println(F("OK -> Reset, rampe terminee"));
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

/** @brief Initialise la communication série, les broches et le pilote moteur. */
void setup()
{
  Serial.begin(115200);

  pinMode(PIN_STEP, OUTPUT);
  pinMode(PIN_DIR, OUTPUT);
  pinMode(PIN_MS1, OUTPUT);
  pinMode(PIN_MS2, OUTPUT);

  digitalWrite(PIN_STEP, LOW);
  digitalWrite(PIN_DIR, dirClockwise ? HIGH : LOW);
  setMicrostepping(8); // 1/8 par defaut

  Serial.println(F("=== Controle Moteur A3967 pret ==="));
  Serial.println(F("Commandes : c1 104, c2 205, c3 204, cw, ccw, stop, start, m8, status"));

  // Valeurs au démarrage (le moteur attend "start")
  setChannel(1, 104); // 805 pas/s, sens horaire
  setChannel(2, 205); // une vague toutes les 5 s
  setChannel(3, 204); // amplitude 80 %
  printStatus();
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
    if (motorEnabled)
      ramp();
    wave();
  }

  runMotor();
}
