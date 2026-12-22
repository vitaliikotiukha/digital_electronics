
#include <Adafruit_NeoPixel.h>

#define LED_PIN        3
#define NUM_PIXELS     4
#define BT_BAUD        9600
#define MAX_BRIGHTNESS 100  


#if defined(__AVR_ATmega2560__)
  #define BT_SERIAL     Serial1  
  #define USE_USB_DEBUG 1
#else
  #define BT_SERIAL     Serial  
  #define USE_USB_DEBUG 0
#endif

Adafruit_NeoPixel strip(NUM_PIXELS, LED_PIN, NEO_GRB + NEO_KHZ800);


uint8_t colorR = 0;
uint8_t colorG = 0;
uint8_t colorB = 0;


uint8_t rxBuf[2];
uint8_t rxIndex = 0;
unsigned long lastByteMs = 0;
const unsigned long PACKET_TIMEOUT_MS = 200; 

void applyColor() {
  for (uint8_t i = 0; i < NUM_PIXELS; i++) {
    strip.setPixelColor(i, strip.Color(colorR, colorG, colorB));
  }
  strip.show();
}

bool isValidChannel(uint8_t ch) {
  switch (ch) {
    case 'R': case 'r':
    case 'G': case 'g':
    case 'B': case 'b':
    case 'W': case 'w':
    case 'O': case 'o':
      return true;
    default:
      return false;
  }
}

uint8_t decodeLevel(uint8_t valByte) {

  if (valByte >= '0' && valByte <= '9') {
    return (uint8_t)(((uint16_t)(valByte - '0') * 255) / 9);
  }
 
  return valByte;
}

void processPacket(uint8_t ch, uint8_t valByte) {
  uint8_t level = decodeLevel(valByte);

  switch (ch) {
    case 'R': case 'r':
      colorR = level;
      break;
    case 'G': case 'g':
      colorG = level;
      break;
    case 'B': case 'b':
      colorB = level;
      break;
    case 'W': case 'w':
      colorR = level;
      colorG = level;
      colorB = level;
      break;
    case 'O': case 'o':
      colorR = 0;
      colorG = 0;
      colorB = 0;
      break;
    default:
      return;
  }

  applyColor();

#if USE_USB_DEBUG
  Serial.print("UART RX -> [0x");
  if (ch < 0x10) Serial.print('0');
  Serial.print(ch, HEX);
  Serial.print(" '");
  Serial.print((char)ch);
  Serial.print("', 0x");
  if (valByte < 0x10) Serial.print('0');
  Serial.print(valByte, HEX);
  Serial.print("] => RGB(");
  Serial.print(colorR); Serial.print(", ");
  Serial.print(colorG); Serial.print(", ");
  Serial.print(colorB); Serial.println(")");
#endif
}

void setup() {
  BT_SERIAL.begin(BT_BAUD);

#if USE_USB_DEBUG
  Serial.begin(9600);
  Serial.println("Lab 9 UART HC-06 + SK6812 ready.");
#endif

  strip.begin();
  strip.setBrightness(MAX_BRIGHTNESS);
  strip.clear();
  strip.show();

 
  colorR = 255; colorG = 0;   colorB = 0;   applyColor(); delay(250);
  colorR = 0;   colorG = 255; colorB = 0;   applyColor(); delay(250);
  colorR = 0;   colorG = 0;   colorB = 255; applyColor(); delay(250);
  colorR = 0;   colorG = 0;   colorB = 0;   applyColor();
}

void loop() {

  if (rxIndex > 0 && (millis() - lastByteMs > PACKET_TIMEOUT_MS)) {
    rxIndex = 0;
  }

  while (BT_SERIAL.available() > 0) {
    uint8_t b = BT_SERIAL.read();

   
    if (b == '\r' || b == '\n') {
      continue;
    }

    lastByteMs = millis();

    if (rxIndex == 0) {
     
      if (isValidChannel(b)) {
        rxBuf[0] = b;
        rxIndex = 1;
      }
    } else {
      rxBuf[1] = b;
      rxIndex = 0;
      processPacket(rxBuf[0], rxBuf[1]);
    }
  }
}
