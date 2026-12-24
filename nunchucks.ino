// 8x Wii Nunchuck reader for Adafruit KB2040 (RP2040)
// Nunchucks connect through a TCA9548A / PCA9548A mux on the STEMMA QT port.
// Nunchuck i goes on mux channel i (0-7). Mux address 0x70 (default).

#include <Wire.h>

#define NUNCHUCK_ADDR 0x52
#define MUX_ADDR      0x70
#define NUM_NUNCHUCKS 8
#define RETRY_MS      2000   // how often to retry init on a missing nunchuck

struct Nunchuck {
  uint8_t  channel;
  uint8_t  buf[6];
  bool     ok = false;
  uint8_t  failCount = 0;
  uint32_t lastInit = 0;
};

struct NunchuckState {
  uint8_t  joyX, joyY;
  uint16_t accX, accY, accZ;   // 10-bit values (0-1023)
  bool     z, c;
};

Nunchuck pads[NUM_NUNCHUCKS];

// ---------- Mux ----------

void muxSelect(uint8_t ch) {
  Wire.beginTransmission(MUX_ADDR);
  Wire.write((uint8_t)(1 << ch));
  Wire.endTransmission();
}

// ---------- Nunchuck ----------

void initNunchuck(Nunchuck &n) {
  muxSelect(n.channel);

  // Standard unencrypted initialization sequence
  Wire.beginTransmission(NUNCHUCK_ADDR);
  Wire.write((uint8_t)0xF0);
  Wire.write((uint8_t)0x55);
  Wire.endTransmission();
  delay(10);

  Wire.beginTransmission(NUNCHUCK_ADDR);
  Wire.write((uint8_t)0xFB);
  Wire.write((uint8_t)0x00);
  Wire.endTransmission();
  delay(10);

  n.lastInit = millis();
}

bool readNunchuck(Nunchuck &n) {
  muxSelect(n.channel);

  Wire.beginTransmission(NUNCHUCK_ADDR);
  Wire.write((uint8_t)0x00);                 // request data from register 0x00
  if (Wire.endTransmission() != 0) return false;

  delay(2);                                  // give the nunchuck time to prepare data
  if (Wire.requestFrom((uint8_t)NUNCHUCK_ADDR, (size_t)6) != 6) return false;

  for (int i = 0; i < 6; i++) n.buf[i] = Wire.read();
  return true;
}

void update(Nunchuck &n) {
  n.ok = readNunchuck(n);
  if (n.ok) {
    n.failCount = 0;
  } else {
    if (n.failCount < 255) n.failCount++;
    // Retry init only occasionally so a missing unit doesn't stall the loop
    if (n.failCount >= 5 && millis() - n.lastInit > RETRY_MS) {
      initNunchuck(n);
    }
  }
}

NunchuckState decode(const uint8_t *b) {
  NunchuckState s;
  s.joyX = b[0];
  s.joyY = b[1];
  s.accX = ((uint16_t)b[2] << 2) | ((b[5] >> 2) & 0x03);
  s.accY = ((uint16_t)b[3] << 2) | ((b[5] >> 4) & 0x03);
  s.accZ = ((uint16_t)b[4] << 2) | ((b[5] >> 6) & 0x03);
  s.z = !(b[5] & 0x01);          // buttons are active low
  s.c = !((b[5] >> 1) & 0x01);
  return s;
}

// ---------- Arduino ----------

void setup() {
  Serial.begin(115200);

  // I2C0 on the KB2040 STEMMA QT port (GPIO 12 = SDA, GPIO 13 = SCL)
  Wire.setSDA(12);
  Wire.setSCL(13);
  Wire.begin();
  Wire.setClock(100000);   // 100 kHz is safest for nunchucks

  for (uint8_t i = 0; i < NUM_NUNCHUCKS; i++) {
    pads[i].channel = i;
    initNunchuck(pads[i]);
  }
}

void loop() {
  for (uint8_t i = 0; i < NUM_NUNCHUCKS; i++) update(pads[i]);

  for (uint8_t i = 0; i < NUM_NUNCHUCKS; i++) {
    const Nunchuck &n = pads[i];
    if (n.ok) {
      NunchuckState s = decode(n.buf);
      Serial.printf("%d,%d,%d,%d,%d,%d,%d,%d\n",
                    i, s.joyX, s.joyY, s.accX, s.accY, s.accZ, s.z, s.c);
    } else {
      Serial.printf("%d,-\n", i);
    }
  }
  Serial.println();

  delay(10);
}
