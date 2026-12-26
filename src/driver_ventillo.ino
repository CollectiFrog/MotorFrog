// Broches selon votre câblage
const int PIN_STEP = 2;
const int PIN_DIR  = 3;
const int PIN_MS1  = 4;
const int PIN_MS2  = 5;

// Paramètres moteur
// Par défaut sur EasyDriver/A3967 : 1/8 de pas (MS1=HIGH, MS2=HIGH)
// Pour un NEMA 17 standard (200 pas/tour) en 1/8 de pas : 1600 pas/tour
int microstepFactor = 1;
bool motorEnabled = true;
bool dirClockwise = true;
float stepsPerSecond = 100.0; // Vitesse initiale en pas/seconde

unsigned long lastStepMicros = 0;
bool stepPinState = LOW;

void setMicrostepping(int mode) {
  // Modes supportés par l'A3967 : 1 (plein pas), 2 (1/2), 4 (1/4), 8 (1/8)
  switch (mode) {
    case 1:
      digitalWrite(PIN_MS1, LOW);
      digitalWrite(PIN_MS2, LOW);
      microstepFactor = 1;
      break;
    case 2:
      digitalWrite(PIN_MS1, HIGH);
      digitalWrite(PIN_MS2, LOW);
      microstepFactor = 2;
      break;
    case 4:
      digitalWrite(PIN_MS1, LOW);
      digitalWrite(PIN_MS2, HIGH);
      microstepFactor = 4;
      break;
    case 8:
    default:
      digitalWrite(PIN_MS1, HIGH);
      digitalWrite(PIN_MS2, HIGH);
      microstepFactor = 8;
      break;
  }
}

void printStatus() {
  Serial.print(F("Etat: "));
  Serial.print(motorEnabled ? F("MARCHE") : F("STOP"));
  Serial.print(F(" | Sens: "));
  Serial.print(dirClockwise ? F("HORAIRE (CW)") : F("ANTI-HORAIRE (CCW)"));
  Serial.print(F(" | Vitesse: "));
  Serial.print(stepsPerSecond, 1);
  Serial.print(F(" pas/s | Micro-pas: 1/"));
  Serial.println(microstepFactor);
}

void handleCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();
  if (cmd.length() == 0) return;

  if (cmd == "cw" || cmd == "h" || cmd == "+") {
    dirClockwise = true;
    digitalWrite(PIN_DIR, HIGH);
    Serial.println(F("OK -> Sens horaire (CW)"));
  } else if (cmd == "ccw" || cmd == "a" || cmd == "-") {
    dirClockwise = false;
    digitalWrite(PIN_DIR, LOW);
    Serial.println(F("OK -> Sens anti-horaire (CCW)"));
  } else if (cmd == "stop") {
    motorEnabled = false;
    digitalWrite(PIN_STEP, LOW);
    Serial.println(F("OK -> Moteur arrete"));
  } else if (cmd == "start" || cmd == "go") {
    motorEnabled = true;
    lastStepMicros = micros();
    Serial.println(F("OK -> Moteur demarre"));
  } else if (cmd.startsWith("v")) {
    // Exemple : v800 pour 800 pas/seconde
    int val = cmd.substring(1).toInt();
    if (val >= 10.0 && val <= 10000.0 && !(val%10)) {
      motorEnabled = true;
      stepsPerSecond = 10.0;

      while ((int)stepsPerSecond != val) {
        stepsPerSecond += 10.0;
        unsigned long t = millis();
        while (millis() - t < 2) runMotor(); // delay(2), mais le moteur tourne
      }

      Serial.print(F("OK -> Nouvelle vitesse : "));
      Serial.print(stepsPerSecond, 1);
      Serial.println(F(" pas/s"));
    } else {
      Serial.println(F("Erreur : vitesse entre 1 et 10000 pas/s (ex: v500) et multiple de 10"));
    }
  } else if (cmd.startsWith("m")) {
    // Exemple : m1, m2, m4, m8
    int mode = cmd.substring(1).toInt();
    if (mode == 1 || mode == 2 || mode == 4 || mode == 8) {
      setMicrostepping(mode);
      Serial.print(F("OK -> Micro-pas regle sur 1/"));
      Serial.println(mode);
    } else {
      Serial.println(F("Erreur : utilisez m1, m2, m4 ou m8"));
    }
  } else if (cmd == "status" || cmd == "?") {
    printStatus();
  } else {
    Serial.println(F("Commandes : cw / ccw | stop / start | v<pas_par_sec> (ex: v600) | m<1|2|4|8> | status"));
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_STEP, OUTPUT);
  pinMode(PIN_DIR, OUTPUT);
  pinMode(PIN_MS1, OUTPUT);
  pinMode(PIN_MS2, OUTPUT);

  digitalWrite(PIN_STEP, LOW);
  digitalWrite(PIN_DIR, dirClockwise ? HIGH : LOW);
  setMicrostepping(8); // 1/8 par defaut

  Serial.println(F("=== Controle Moteur A3967 pret ==="));
  Serial.println(F("Commandes : cw, ccw, stop, start, v500, m8, status"));
  printStatus();
}

void loop() {
  // Lecture des commandes sur le port serie
  if (Serial.available() > 0) {
    String incoming = Serial.readStringUntil('\n');
    handleCommand(incoming);
  }

  runMotor();
}

void runMotor() {
  // Generation des impulsions STEP sans bloquer la reception serie
  if (motorEnabled && stepsPerSecond > 0.0) {
    unsigned long halfPeriodMicros = (unsigned long)(500000.0 / stepsPerSecond);
    if (halfPeriodMicros < 20) halfPeriodMicros = 20; // Garde-fou frequence max

    unsigned long now = micros();
    if (now - lastStepMicros >= halfPeriodMicros) {
      lastStepMicros = now;
      stepPinState = !stepPinState;
      digitalWrite(PIN_STEP, stepPinState);
    }
  }
}