// HD108 — WiFi + OTA + white wave animation
#include <WiFi.h>
#include <ArduinoOTA.h>

#define SDI_PIN 8
#define CKI_PIN 44
#define NUM_LEDS 144

const char* ssid = "HAL";
const char* password = "helloworld";

void spiWrite(uint8_t b) {
  for (int bit = 7; bit >= 0; bit--) {
    digitalWrite(SDI_PIN, (b >> bit) & 1);
    digitalWrite(CKI_PIN, HIGH);
    digitalWrite(CKI_PIN, LOW);
  }
}

void startFrame() {
  for (int i = 0; i < 16; i++) spiWrite(0x00);
}

void endFrame() {
  for (int i = 0; i < (NUM_LEDS / 2) + 1; i++) spiWrite(0x00);
}

void sendLED(uint8_t brightness, uint16_t r, uint16_t g, uint16_t b) {
  uint16_t header = 0x8000
    | ((brightness & 0x1F) << 10)
    | ((brightness & 0x1F) << 5)
    | (brightness & 0x1F);
  spiWrite(header >> 8);
  spiWrite(header & 0xFF);
  spiWrite(r >> 8);
  spiWrite(r & 0xFF);
  spiWrite(g >> 8);
  spiWrite(g & 0xFF);
  spiWrite(b >> 8);
  spiWrite(b & 0xFF);
}

uint8_t sin8(uint8_t x) {
  static const uint8_t s[] = {
    128,131,134,137,140,143,146,149,152,155,158,162,165,167,170,173,
    176,179,182,185,188,190,193,196,198,201,203,206,208,211,213,215,
    218,220,222,224,226,228,230,232,234,235,237,239,240,241,243,244,
    245,246,248,249,250,250,251,252,253,253,254,254,254,255,255,255,
    255,255,255,255,254,254,254,253,253,252,251,250,250,249,248,246,
    245,244,243,241,240,239,237,235,234,232,230,228,226,224,222,220,
    218,215,213,211,208,206,203,201,198,196,193,190,188,185,182,179,
    176,173,170,167,165,162,158,155,152,149,146,143,140,137,134,131,
    128,124,121,118,115,112,109,106,103,100,97,93,90,88,85,82,
    79,76,73,70,67,65,62,59,57,54,52,49,47,44,42,40,
    37,35,33,31,29,27,25,23,21,20,18,16,15,14,12,11,
    10,9,7,6,5,5,4,3,2,2,1,1,1,0,0,0,
    0,0,0,0,1,1,1,2,2,3,4,5,5,6,7,9,
    10,11,12,14,15,16,18,20,21,23,25,27,29,31,33,35,
    37,40,42,44,47,49,52,54,57,59,62,65,67,70,73,76,
    79,82,85,88,90,93,97,100,103,106,109,112,115,118,121,124
  };
  return s[x];
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  // Scan for strongest HAL
  int n = WiFi.scanNetworks();
  int bestIdx = -1;
  int bestRSSI = -999;
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i) == "HAL" && WiFi.RSSI(i) > bestRSSI) {
      bestRSSI = WiFi.RSSI(i);
      bestIdx = i;
    }
  }

  if (bestIdx >= 0) {
    WiFi.begin(ssid, password, WiFi.channel(bestIdx), WiFi.BSSID(bestIdx));
  } else {
    WiFi.begin(ssid, password);
  }

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    attempts++;
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(SDI_PIN, OUTPUT);
  pinMode(CKI_PIN, OUTPUT);
  digitalWrite(SDI_PIN, LOW);
  digitalWrite(CKI_PIN, LOW);

  // Connect WiFi — wait before starting animation
  connectWiFi();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi connected. IP: ");
    Serial.println(WiFi.localIP());

    ArduinoOTA.setHostname("xiao-led");
    ArduinoOTA.begin();
    Serial.println("OTA ready");
  } else {
    Serial.println("WiFi failed — running without OTA");
  }
}

void loop() {
  // Handle OTA updates
  if (WiFi.status() == WL_CONNECTED) {
    ArduinoOTA.handle();
  }

  static uint16_t t = 0;

  startFrame();
  for (int i = 0; i < NUM_LEDS; i++) {
    uint8_t raw = sin8((uint8_t)(i * 2 - t));
    uint32_t x = raw;
    uint32_t x2 = x * x;
    uint32_t eased = (3 * x2 - ((2 * x2 * x) >> 8)) >> 8;
    if (eased > 255) eased = 255;
    uint32_t crushed = (eased * eased) >> 8;
    uint16_t val = (uint16_t)crushed << 8;
    sendLED(31, val, val, val);
  }
  endFrame();

  t += 1;
  yield();  // let WiFi/OTA process
}
