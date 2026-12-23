#include <Servo.h>

Servo myservo;

const int ServoPin = 10;

const int DemuxPins[8] = {2, 3, 4, 5, 6, 7, 8, 9};

const int ACTIVE_STATE = LOW;

int pos = 0;

int lastStep = -1;

int readDemuxPosition() {
  for (int i = 0; i < 8; i++) {
    if (digitalRead(DemuxPins[i]) == ACTIVE_STATE) {
      if (i != lastStep) {
        Serial.print("Обрана позиція: ");
        Serial.println(i);
      }
      return i;
    }
  }
  return -1;
}

void setServoPosition(int step) {
  const int minAngle = 0;
  const int maxAngle = 180;

  step = constrain(step, 0, 7);
  int targetAngle = map(step, 0, 7, minAngle, maxAngle);

  if (targetAngle > pos) {
    for (; pos <= targetAngle; pos += 1) {
      myservo.write(pos);
      delay(15);
    }
    pos = targetAngle;
  } else if (targetAngle < pos) {
    for (; pos >= targetAngle; pos -= 1) {
      myservo.write(pos);
      delay(15);
    }
    pos = targetAngle;
  }
}

void setup() {
  Serial.begin(9600);

  for (int i = 0; i < 8; i++) {
    pinMode(DemuxPins[i], INPUT);
  }

  myservo.attach(ServoPin);
  myservo.write(pos);
}

void loop() {
  int currentStep = readDemuxPosition();

  if (currentStep != -1 && currentStep != lastStep) {
    lastStep = currentStep;
    setServoPosition(currentStep);
  }

  delay(20);
}