/*
 * Лабораторна робота №8 — Ping-pong bot (Версія v2.0, без зовнішніх бібліотек, +1 бал)
 *
 * Особливості:
 *   - Не потребує жодних сторонніх бібліотек (пряме керування 74HC595 + PWM на L293D Shield)
 *   - Повністю неблокуючий код на millis() + enum для напрямків і станів
 *   - Плавне імпульсне гальмування від MAX_SPEED до 0 (~480 мс) при зміні напрямку або СТОП
 *   - Якщо перешкода з обох сторін (A0 == HIGH) тримається >= 3 с:
 *     робот випадково обирає напрямок по осі Y (вліво або вправо на колесах Ілона / Mecanum),
 *     від'їжджає на 30–40 см (калібрується ESCAPE_TIME_MS) і відновлює пінг-понг.
 *
 * Розташування двигунів на L293D Shield:
 *   - M1: переднє ліве  (FL)  |  M4: переднє праве (FR)
 *   - M2: заднє ліве    (BL)  |  M3: заднє праве   (BR)
 *   (Ролики Mecanum зверху мають утворювати ромб/O, тобто X на підлозі — як на фото в таблиці.)
 *
 * Піни керування:
 *   - D2  <- HD74LS73P pin 12 (1Q): HIGH = вперед, LOW = назад
 *   - A0  <- SN74HC02  pin 1  (1Y): HIGH = перешкода з обох сторін (СТОП)
 *   - A5  <- вільний аналоговий пін (шум АЦП для randomSeed)
 *
 * УВАГА: ОДНОЧАСНО НЕ ПІДКЛЮЧАТИ АКБ (7.4 В) ТА USB!
 */

// Входи від цифрової логіки
const uint8_t PIN_DIR         = 2;
const uint8_t PIN_STOP        = A0;
const uint8_t PIN_RANDOM_SEED = A5;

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

// Біти напрямку в 74HC595 (схема L293D Shield v1)
const uint8_t BIT_M1_A = 2, BIT_M1_B = 3;
const uint8_t BIT_M2_A = 1, BIT_M2_B = 4;
const uint8_t BIT_M3_A = 5, BIT_M3_B = 7;
const uint8_t BIT_M4_A = 0, BIT_M4_B = 6;

// Швидкості та таймінги
const uint8_t MAX_SPEED              = 100;  // Швидкість вперед/назад (0..255)
const uint8_t STRAFE_SPEED           = 210;  // Швидкість бокового руху по осі Y
const uint8_t BRAKE_SPEED_STEP       = 25;   // Крок зменшення швидкості при гальмуванні
const unsigned long BRAKE_TICK_MS    = 30;   // ~480 мс на повну зупинку (8 імпульсів * 2 * 30 мс)
const unsigned long BLOCKED_WAIT_MS  = 15000; // 3 секунди обох перешкод до маневру по осі Y
const unsigned long ESCAPE_TIME_MS   = 1200; // Підібрати експериментально під 30–40 см на підлозі
const unsigned long TELEMETRY_MS     = 250;

enum Direction {
  DIR_STOP,
  DIR_FORWARD,
  DIR_BACKWARD,
  DIR_STRAFE_LEFT,   // Рух по осі Y вліво
  DIR_STRAFE_RIGHT   // Рух по осі Y вправо
};

enum RobotPhase {
  PHASE_STOPPED,
  PHASE_CRUISING,
  PHASE_BRAKING,
  PHASE_ESCAPING_Y
};

Direction currentDir    = DIR_STOP;
Direction targetDir     = DIR_STOP;
RobotPhase phase        = PHASE_STOPPED;

uint8_t currentSpeed    = 0;
bool brakePulseOn       = true;

bool bothBlocked              = false;
unsigned long blockedStartMs  = 0;
unsigned long escapeStartMs   = 0;
unsigned long lastBrakeMs     = 0;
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
  digitalWrite(PIN_MOTOR_ENABLE, LOW); // Увімкнути виходи 74HC595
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
    return;
  }

  switch (dir) {
    case DIR_FORWARD:
      setMotors(+1, +1, +1, +1, speed);
      break;

    case DIR_BACKWARD:
      setMotors(-1, -1, -1, -1, speed);
      break;

    case DIR_STRAFE_RIGHT:
      // Боковий зсув вправо: FL(+), BL(-), BR(+), FR(-)
      setMotors(+1, -1, +1, -1, speed);
      break;

    case DIR_STRAFE_LEFT:
      // Боковий зсув вліво: FL(-), BL(+), BR(-), FR(+)
      setMotors(-1, +1, -1, +1, speed);
      break;

    default:
      setMotors(0, 0, 0, 0, 0);
      break;
  }
}

Direction readHardwareDirection() {
  if (digitalRead(PIN_STOP) == HIGH) {
    return DIR_STOP;
  }
  return (digitalRead(PIN_DIR) == HIGH) ? DIR_FORWARD : DIR_BACKWARD;
}

const char* dirToStr(Direction d) {
  switch (d) {
    case DIR_FORWARD:      return "FORWARD";
    case DIR_BACKWARD:     return "BACKWARD";
    case DIR_STRAFE_LEFT:  return "Y_LEFT";
    case DIR_STRAFE_RIGHT: return "Y_RIGHT";
    default:               return "STOP";
  }
}

void startBraking(unsigned long now) {
  phase        = PHASE_BRAKING;
  lastBrakeMs  = now;
  brakePulseOn = false;
  applyMotors(DIR_STOP, 0);
}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_DIR, INPUT);
  pinMode(PIN_STOP, INPUT);
  initMotorShield();
  randomSeed(analogRead(PIN_RANDOM_SEED));

  applyMotors(DIR_STOP, 0);
  Serial.println(F("Ping-pong bot v2.0 (no libs, smooth brake + 3s Y-escape) ready"));
}

void loop() {
  unsigned long now = millis();
  targetDir = readHardwareDirection();

  // Відстежуємо тривалість блокування з обох боків (A0 == HIGH), крім часу самого маневру по Y
  if (phase == PHASE_ESCAPING_Y || targetDir != DIR_STOP) {
    bothBlocked = false;
  } else if (!bothBlocked) {
    bothBlocked    = true;
    blockedStartMs = now;
  }

  switch (phase) {
    case PHASE_STOPPED:
      if (bothBlocked && (now - blockedStartMs >= BLOCKED_WAIT_MS)) {
        // Перешкода з обох сторін тримається >= 3 секунд -> випадковий зсув по осі Y
        currentDir    = (random(2) == 0) ? DIR_STRAFE_LEFT : DIR_STRAFE_RIGHT;
        currentSpeed  = STRAFE_SPEED;
        escapeStartMs = now;
        bothBlocked   = false;
        applyMotors(currentDir, currentSpeed);
        phase = PHASE_ESCAPING_Y;
        Serial.print(F("3s blocked -> escaping Y: "));
        Serial.println(dirToStr(currentDir));
      } else if (targetDir != DIR_STOP) {
        currentDir   = targetDir;
        currentSpeed = MAX_SPEED;
        applyMotors(currentDir, currentSpeed);
        phase = PHASE_CRUISING;
      }
      break;

    case PHASE_CRUISING:
      if (targetDir != currentDir) {
        startBraking(now);
      }
      break;

    case PHASE_ESCAPING_Y:
      if (now - escapeStartMs >= ESCAPE_TIME_MS) {
        startBraking(now);
      }
      break;

    case PHASE_BRAKING:
      if (now - lastBrakeMs >= BRAKE_TICK_MS) {
        lastBrakeMs = now;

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
    Serial.print(F(" | Speed: "));
    Serial.print(currentSpeed);
    if (bothBlocked && phase == PHASE_STOPPED) {
      Serial.print(F(" | Blocked ms: "));
      Serial.print(now - blockedStartMs);
    }
    Serial.println();
  }
}
