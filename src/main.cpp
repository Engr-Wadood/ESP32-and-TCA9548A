/*
  test_tca_bh1750_rtc.ino
  ESP32 + TCA9548A test program for:
    - 3 x BH1750 (on TCA channels 0,1,2)
    - 1 x DS3231 RTC (on TCA channel 3)
  I2C pins: SDA = 21, SCL = 22
*/

#include <Arduino.h>
#include <Wire.h>
#include <BH1750.h>
#include <RTClib.h>

#define SDA_PIN 21
#define SCL_PIN 22
#define TCA_ADDR 0x70

// TCA channels (change to match your wiring)
const uint8_t TCA_CH_BH1 = 0;
const uint8_t TCA_CH_BH2 = 1;
const uint8_t TCA_CH_BH3 = 2;
const uint8_t TCA_CH_RTC = 3;

BH1750 bh1;
BH1750 bh2;
BH1750 bh3;
RTC_DS3231 rtc;

// select a channel on the TCA9548A
void tcaSelect(uint8_t ch) {
  if (ch > 7) return;
  Wire.beginTransmission(TCA_ADDR);
  Wire.write(1 << ch);
  Wire.endTransmission();
  delay(3); // let the mux settle
}

// disable all channels (disconnect)
void tcaDisable() {
  Wire.beginTransmission(TCA_ADDR);
  Wire.write(0x00);
  Wire.endTransmission();
  delay(2);
}

// simple full scan of addresses on currently-selected TCA channel
void scanI2COnCurrentChannel() {
  bool foundAny = false;
  for (uint8_t addr = 1; addr < 127; ++addr) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      Serial.printf("   - Device ACK at 0x%02X\n", addr);
      foundAny = true;
    }
  }
  if (!foundAny) Serial.println("   (no ACKs on this channel)");
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== ESP32 TCA9548A test: 3x BH1750 + 1x DS3231 ===");

  // Init I2C on the chosen pins
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000); // safe speed
  delay(10);

  // 1) Scan every TCA channel to see what's behind each
  Serial.println("Scanning TCA channels (0..7) for I2C ACKs:");
  for (uint8_t ch = 0; ch <= 7; ++ch) {
    Serial.printf(" TCA channel %u:\n", ch);
    tcaSelect(ch);
    scanI2COnCurrentChannel();
    delay(5);
  }
  tcaDisable();
  Serial.println("Scan complete.");
  Serial.println();

  // 2) Try to initialize BH1750 sensors on channels 0,1,2
  Serial.println("Initializing BH1750s on channels 0,1,2 ...");

  tcaSelect(TCA_CH_BH1);
  bool ok1 = bh1.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
  Serial.printf(" BH1750 ch%u init: %s\n", TCA_CH_BH1, ok1 ? "OK" : "FAILED");

  tcaSelect(TCA_CH_BH2);
  bool ok2 = bh2.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
  Serial.printf(" BH1750 ch%u init: %s\n", TCA_CH_BH2, ok2 ? "OK" : "FAILED");

  tcaSelect(TCA_CH_BH3);
  bool ok3 = bh3.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
  Serial.printf(" BH1750 ch%u init: %s\n", TCA_CH_BH3, ok3 ? "OK" : "FAILED");

  tcaDisable();
  Serial.println();

  // 3) Try to initialize the RTC on its channel
  Serial.printf("Initializing RTC on TCA channel %u ...\n", TCA_CH_RTC);
  tcaSelect(TCA_CH_RTC);
  if (rtc.begin()) {
    Serial.println(" RTC detected (rtc.begin() succeeded).");
    if (rtc.lostPower()) {
      Serial.println(" RTC reports lost power (clock may be invalid).");
    }
  } else {
    Serial.println(" RTC not detected on configured channel.");
  }
  tcaDisable();

  Serial.println();
  Serial.println("Setup finished. Entering loop -> reading sensors & RTC every 2s.");
  Serial.println("--------------------------------------------------------------");
}

void loop() {
  float luxVals[3] = { NAN, NAN, NAN };
  bool valid[3] = { false, false, false };

  // Read BH1750 on channel 0
  tcaSelect(TCA_CH_BH1);
  // allow device to produce a measurement when using continuous mode
  delay(60);
  float v;
  v = bh1.readLightLevel();
  if (!isnan(v) && v >= 0.0 && v < 200000.0) {
    luxVals[0] = v; valid[0] = true;
    Serial.printf("[ch%u] BH1750: %.2f lux\n", TCA_CH_BH1, v);
  } else {
    Serial.printf("[ch%u] BH1750: READ FAIL (raw=%.2f)\n", TCA_CH_BH1, v);
  }

  // Read BH1750 on channel 1
  tcaSelect(TCA_CH_BH2);
  delay(60);
  v = bh2.readLightLevel();
  if (!isnan(v) && v >= 0.0 && v < 200000.0) {
    luxVals[1] = v; valid[1] = true;
    Serial.printf("[ch%u] BH1750: %.2f lux\n", TCA_CH_BH2, v);
  } else {
    Serial.printf("[ch%u] BH1750: READ FAIL (raw=%.2f)\n", TCA_CH_BH2, v);
  }

  // Read BH1750 on channel 2
  tcaSelect(TCA_CH_BH3);
  delay(60);
  v = bh3.readLightLevel();
  if (!isnan(v) && v >= 0.0 && v < 200000.0) {
    luxVals[2] = v; valid[2] = true;
    Serial.printf("[ch%u] BH1750: %.2f lux\n", TCA_CH_BH3, v);
  } else {
    Serial.printf("[ch%u] BH1750: READ FAIL (raw=%.2f)\n", TCA_CH_BH3, v);
  }

  // disable channels after BH reads
  tcaDisable();

  // Aggregate valid readings
  float sum = 0.0; int cnt = 0;
  for (int i = 0; i < 3; ++i) {
    if (valid[i]) { sum += luxVals[i]; ++cnt; }
  }
  if (cnt > 0) {
    Serial.printf("Aggregated lux = %.2f (from %d sensor(s))\n", sum / cnt, cnt);
  } else {
    Serial.println("Aggregated lux = (no valid sensors)");
  }

  // Read RTC time behind TCA channel
  tcaSelect(TCA_CH_RTC);
  if (rtc.begin()) {
    DateTime now = rtc.now();
    if (now.unixtime() > 1600000000UL) { // sanity check (after Sep 2020)
      char buf[64];
      snprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u:%02u",
               now.year(), now.month(), now.day(),
               now.hour(), now.minute(), now.second());
      Serial.printf("RTC: %s\n", buf);
    } else {
      Serial.println("RTC: time read but appears invalid (check battery or set time).");
    }
  } else {
    Serial.println("RTC: READ FAIL or not present on configured TCA channel.");
  }
  tcaDisable();

  Serial.println("--------------------------------------------------------------");
  delay(2000); // repeat interval
}
