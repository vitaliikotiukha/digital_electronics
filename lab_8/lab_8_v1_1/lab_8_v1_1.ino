/*
 * Лабораторна робота №8 — Ping-pong bot (Версія v1.1, без зовнішніх бібліотек)
 *
 * Особливості:
 *   - Повністю без блокуючих затримок (тільки таймер на millis())
 *   - Напрямок задається через enum Direction
 *   - Плавне імпульсне гальмування від MAX_SPEED до 0 за ~0.48 с перед зупинкою/розворотом
 *   - Пряме керування L293D Shield через 74HC595 + analogWrite (не чіпає Timer0/millis)
 *
 * Апаратура:
 *   - D2  <- HD74LS73P pin 12 (1Q): HIGH = вперед, LOW = назад
 *   - A0  <- SN74HC02  pin 1  (1Y): HIGH = перешкода з обох сторін (СТОП)
 *   - M1: FL, M2: BL, M3: BR, M4: FR
 *
 * УВАГА: ОДНОЧАСНО НЕ ПІДКЛЮЧАТИ АКБ (7.4 В) ТА USB!
 */

// Входи від цифрової логіки
const uint8_t PIN_DIR  = 2;
const uint8_t PIN_STOP = A0;

// Піни регістра 74HC595 на L293D Motor Shield v1
const uint8_t PIN_MOTOR_LATCH  = 12; // RCLK
const uint8_t PIN_MOTOR_CLK    = 4;  // SRCLK
const uint8_t PIN_MOTOR_ENABLE = 7;  // OE (активний LOW)
const uint8_t PIN_MOTOR_DATA   = 8;  // SER

// PWM-піни швидкості двигунів
const uint8_t PIN_PWM_M1 = 11; // M1 - Front Left
const uint8_t PIN_PWM_M2 = 3;  // M2 - Back Left
const uint8_t PIN_PWM_M3 = 6;  // M3 - Back Right
const uint8_t PIN_PWM_M4 = 5;  // M4 - Front Right

// Біти напрямку в 74HC595
const uint8_t BIT_M1_A = 2, BIT_M1_B = 3;
const uint8_t BIT_M2_A = 1, BIT_M2_B = 4;
const uint8_t BIT_M3_A = 5, BIT_M3_B = 7;
const uint8_t BIT_M4_A = 0, BIT_M4_B = 6;

// Налаштування швидкості та плавного гальмування
const uint8_t MAX_SPEED           = 200; // Максимальна швидкість (0..255)
const uint8_t BRAKE_SPEED_STEP    = 25;  // Крок зниження PWM за один імпульс
const unsigned long BRAKE_TICK_MS = 30;  // 8 імпульсів * 2 фази * 30 мс = 480 мс (< 1 с)
const unsigned long TELEMETRY_MS  = 250; // Період виводу стану в Serial

enum Direction {
  DIR_STOP,
  DIR_FORWARD,
  DIR_BACKWARD
};

enum DrivePhase {
  PHASE_STOPPED,
  PHASE_CRUISING,
  PHASE_BRAKING
};

Direction currentDir  = DIR_STOP;
Direction targetDir   = DIR_STOP;
DrivePhase phase      = PHASE_STOPPED;

uint8_t currentSpeed  = 0;
bool brakePulseOn     = true;

unsigned long lastBrakeTickMs = 0;
unsigned long lastTelemetryMs = 0;

void latchShiftRegister(uint8_t value) {
  digitalWrite(PIN_MOTOR_LATCH, LOW);
  shiftOut(PIN_MOTOR_DATA, PIN_MOTOR_CLK, MSBFIRST, value);
  digitalWrite(PIN_MOTOR_LATCH, HIGH);
}

void initMotorShield() {
  pinMode(PIN_MOTOR_LATCH,  OUTPUT);
  pinMode(PIN_MOTOR_CLK,    OUTPUT);
  pinMode(PIN_MOTOR_ENABLE, OUTPUT);
  pinMode(PIN_MOTOR_DATA,   OUTPUT);

  pinMode(PIN_PWM_M1, OUTPUT);
  pinMode(PIN_PWM_M2, OUTPUT);
  pinMode(PIN_PWM_M3, OUTPUT);
  pinMode(PIN_PWM_M4, OUTPUT);

  latchShiftRegister(0);
  digitalWrite(PIN_MOTOR_ENABLE, LOW);
}

void setMotors(int8_t m1, int8_t m2, int8_t m3, int8_t m4, uint8_t speed) {
  uint8_t mask = 0;
  if (m1 > 0) mask |= (1 << BIT_M1_A); else if (m1 < 0) mask |= (1 << BIT_M1_B);
  if (m2 > 0) mask |= (1 << BIT_M2_A); else if (m2 < 0) mask |= (1 << BIT_M2_B);
  if (m3 > 0) mask |= (1 << BIT_M3_A); else if (m3 < 0) mask |= (1 << BIT_M3_B);
  if (m4 > 0) mask |= (1 << BIT_M4_A); else if (m4 < 0) mask |= (1 << BIT_M4_B);

  latchShiftRegister(mask);

  analogWrite(PIN_PWM_M1, (m1 == 0) ? 0 : speed);
  analogWrite(PIN_PWM_M2, (m2 == 0) ? 0 : speed);
  analogWrite(PIN_PWM_M3, (m3 == 0) ? 0 : speed);
  analogWrite(PIN_PWM_M4, (m4 == 0) ? 0 : speed);
}

void applyMotors(Direction dir, uint8_t speed) {
  if (speed == 0 || dir == DIR_STOP) {
    setMotors(0, 0, 0, 0, 0);
  } else if (dir == DIR_FORWARD) {
    setMotors(+1, +1, +1, +1, speed);
  } else {
    setMotors(-1, -1, -1, -1, speed);
  }
}

Direction readTargetDirection() {
  if (digitalRead(PIN_STOP) == HIGH) {
    return DIR_STOP;
  }
  return (digitalRead(PIN_DIR) == HIGH) ? DIR_FORWARD : DIR_BACKWARD;
}

const char* dirToStr(Direction d) {
  switch (d) {
    case DIR_FORWARD:  return "FORWARD";
    case DIR_BACKWARD: return "BACKWARD";
    default:           return "STOP";
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_DIR, INPUT);
  pinMode(PIN_STOP, INPUT);
  initMotorShield();

  applyMotors(DIR_STOP, 0);
  Serial.println(F("Ping-pong bot v1.1 (no libs, smooth braking) ready"));
}

void loop() {
  unsigned long now = millis();
  targetDir = readTargetDirection();

  switch (phase) {
    case PHASE_STOPPED:
      if (targetDir != DIR_STOP) {
        currentDir   = targetDir;
        currentSpeed = MAX_SPEED;
        applyMotors(currentDir, currentSpeed);
        phase = PHASE_CRUISING;
      }
      break;

    case PHASE_CRUISING:
      if (targetDir != currentDir) {
        phase           = PHASE_BRAKING;
        lastBrakeTickMs = now;
        brakePulseOn    = false;
        applyMotors(DIR_STOP, 0);
      }
      break;

    case PHASE_BRAKING:
      if (now - lastBrakeTickMs >= BRAKE_TICK_MS) {
        lastBrakeTickMs = now;

        if (brakePulseOn) {
          if (currentSpeed > BRAKE_SPEED_STEP) {
            currentSpeed -= BRAKE_SPEED_STEP;
          } else {
            currentSpeed = 0;
          }

          if (currentSpeed == 0) {
            applyMotors(DIR_STOP, 0);
            currentDir = DIR_STOP;
            phase      = PHASE_STOPPED;
          } else {
            applyMotors(currentDir, currentSpeed);
            brakePulseOn = false;
          }
        } else {
          applyMotors(DIR_STOP, 0);
          brakePulseOn = true;
        }
      }
      break;
  }

  if (now - lastTelemetryMs >= TELEMETRY_MS) {
    lastTelemetryMs = now;
    Serial.print(F("Dir: "));
    Serial.print(dirToStr(currentDir));
    Serial.print(F(" | Target: "));
    Serial.print(dirToStr(targetDir));
    Serial.print(F(" | Speed: "));
    Serial.println(currentSpeed);
  }
}
