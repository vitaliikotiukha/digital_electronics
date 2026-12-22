/*
 * Лабораторна робота №8 — Ping-pong bot (Версія v1.0, без зовнішніх бібліотек)
 *
 * Апаратура:
 *   - Arduino Uno + L293D Motor Driver Shield (пряме керування 74HC595 + PWM)
 *   - D2  <- вихід 1Q (HD74LS73P pin 12): HIGH = вперед, LOW = назад
 *   - A0  <- вихід 1Y (SN74HC02 pin 1):   HIGH = перешкода з обох сторін (СТОП)
 *   - M1: переднє ліве (FL), M2: заднє ліве (BL), M3: заднє праве (BR), M4: переднє праве (FR)
 *
 * УВАГА: ОДНОЧАСНО НЕ ПІДКЛЮЧАТИ АКБ (7.4 В) ТА USB!
 */

// Входи від цифрової логіки
const uint8_t PIN_DIR  = 2;   // Напрямок від HD74LS73P (1Q)
const uint8_t PIN_STOP = A0;  // Сигнал СТОП від SN74HC02 (обидва давачі)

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

// Розташування бітів напрямку в 74HC595 (схема L293D Shield v1)
const uint8_t BIT_M1_A = 2, BIT_M1_B = 3;
const uint8_t BIT_M2_A = 1, BIT_M2_B = 4;
const uint8_t BIT_M3_A = 5, BIT_M3_B = 7;
const uint8_t BIT_M4_A = 0, BIT_M4_B = 6;

const uint8_t MOTOR_SPEED      = 180; // Швидкість 0..255
const unsigned long LOOP_DELAY = 300; // Навмисний delay() для демонстрації v1.0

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

void driveForward()  { setMotors(+1, +1, +1, +1, MOTOR_SPEED); }
void driveBackward() { setMotors(-1, -1, -1, -1, MOTOR_SPEED); }
void stopMotors()    { setMotors( 0,  0,  0,  0, 0); }

void setup() {
  Serial.begin(115200);

  pinMode(PIN_DIR, INPUT);
  pinMode(PIN_STOP, INPUT);
  initMotorShield();

  stopMotors();
  Serial.println(F("Ping-pong bot v1.0 ready"));
}

void loop() {
  bool isStop    = (digitalRead(PIN_STOP) == HIGH);
  bool isForward = (digitalRead(PIN_DIR) == HIGH);

  if (isStop) {
    stopMotors();
    Serial.println(F("State: STOP (both obstacles)"));
  } else if (isForward) {
    driveForward();
    Serial.println(F("State: FORWARD (D2=HIGH)"));
  } else {
    driveBackward();
    Serial.println(F("State: BACKWARD (D2=LOW)"));
  }

  // Блокуюча затримка: поки Arduino "спить" у delay(), зміна стану на D2/A0
  // ігнорується, тому робот за інерцією трохи заїжджає за перешкоду перед розворотом.
  delay(LOOP_DELAY);
}
