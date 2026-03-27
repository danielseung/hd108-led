// HD108 LED Controller — WiFi + OTA + Web GUI
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoOTA.h>

#define SDI_PIN 8
#define CKI_PIN 44
#define NUM_LEDS 144

const char* ssid = "HAL";
const char* password = "helloworld";

WebServer server(80);

// LED state
uint8_t mode = 1;         // 0=off, 1=solid, 2=wave, 3=rainbow, 4=noise, 5=breathe
uint16_t colorR = 65535;
uint16_t colorG = 65535;
uint16_t colorB = 65535;
uint8_t brightness = 31;
uint8_t speed_val = 3;
bool power = true;

// --- HD108 SPI ---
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

void sendLED(uint8_t br, uint16_t r, uint16_t g, uint16_t b) {
  // Per-channel brightness: zero current on channels with no color
  // Bit order: [1][cl_red:5][cl_green:5][cl_blue:5]
  uint8_t cr = r > 0 ? br : 0;
  uint8_t cg = g > 0 ? br : 0;
  uint8_t cb = b > 0 ? br : 0;
  uint16_t header = 0x8000
    | ((cr & 0x1F) << 10)
    | ((cg & 0x1F) << 5)
    | (cb & 0x1F);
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

// --- Web page ---
const char HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>HD108 LED</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{background:#111;color:#eee;font-family:-apple-system,system-ui,sans-serif;
  padding:20px;max-width:420px;margin:0 auto}
h1{font-size:18px;font-weight:400;margin-bottom:24px;color:#888;letter-spacing:2px}
.card{background:#1a1a1a;border-radius:12px;padding:20px;margin-bottom:16px}
.row{display:flex;align-items:center;justify-content:space-between;margin-bottom:16px}
.row:last-child{margin-bottom:0}
label{font-size:13px;color:#999;text-transform:uppercase;letter-spacing:1px}
input[type=range]{-webkit-appearance:none;width:100%;height:4px;border-radius:2px;
  background:#333;outline:none;margin-top:8px}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:20px;height:20px;
  border-radius:50%;background:#fff;cursor:pointer}
input[type=color]{-webkit-appearance:none;border:none;width:60px;height:40px;
  border-radius:8px;cursor:pointer;background:transparent}
input[type=color]::-webkit-color-swatch-wrapper{padding:0}
input[type=color]::-webkit-color-swatch{border:2px solid #333;border-radius:8px}
.modes{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.mode{background:#222;border:2px solid #333;border-radius:8px;padding:12px 0;
  text-align:center;font-size:12px;color:#999;cursor:pointer;transition:all .15s}
.mode.active{border-color:#fff;color:#fff;background:#2a2a2a}
.mode:hover{border-color:#666}
.power{width:100%;padding:14px;border-radius:10px;border:none;font-size:14px;
  font-weight:600;cursor:pointer;letter-spacing:1px;transition:all .15s}
.power.on{background:#fff;color:#111}
.power.off{background:#333;color:#666}
.val{font-size:13px;color:#fff;min-width:30px;text-align:right}
</style>
</head>
<body>
<h1>HD108 LED CONTROL</h1>

<div class="card">
  <button class="power on" id="pwr" onclick="togglePower()">ON</button>
</div>

<div class="card">
  <label>Color</label>
  <div class="row" style="margin-top:12px">
    <input type="color" id="clr" value="#ffffff" oninput="sendColor(this.value)">
    <div style="display:flex;gap:8px">
      <div style="width:28px;height:28px;border-radius:50%;background:#ff0000;cursor:pointer;border:2px solid #333" onclick="setColor('#ff0000')"></div>
      <div style="width:28px;height:28px;border-radius:50%;background:#00ff00;cursor:pointer;border:2px solid #333" onclick="setColor('#00ff00')"></div>
      <div style="width:28px;height:28px;border-radius:50%;background:#0000ff;cursor:pointer;border:2px solid #333" onclick="setColor('#0000ff')"></div>
      <div style="width:28px;height:28px;border-radius:50%;background:#ff8800;cursor:pointer;border:2px solid #333" onclick="setColor('#ff8800')"></div>
      <div style="width:28px;height:28px;border-radius:50%;background:#ffffff;cursor:pointer;border:2px solid #333" onclick="setColor('#ffffff')"></div>
    </div>
  </div>
</div>

<div class="card">
  <div class="row"><label>Brightness</label><span class="val" id="brv">31</span></div>
  <input type="range" id="br" min="1" max="31" value="31" oninput="sendVal()">
  <div class="row" style="margin-top:16px"><label>Speed</label><span class="val" id="spv">3</span></div>
  <input type="range" id="sp" min="1" max="15" value="3" oninput="sendVal()">
</div>

<div class="card">
  <label>Animation</label>
  <div class="modes" style="margin-top:12px">
    <div class="mode active" data-m="1" onclick="setMode(1)">Solid</div>
    <div class="mode" data-m="2" onclick="setMode(2)">Wave</div>
    <div class="mode" data-m="3" onclick="setMode(3)">Rainbow</div>
    <div class="mode" data-m="4" onclick="setMode(4)">Noise</div>
    <div class="mode" data-m="5" onclick="setMode(5)">Breathe</div>
    <div class="mode" data-m="6" onclick="setMode(6)">Chase</div>
  </div>
</div>

<script>
let t;
function send(p){
  clearTimeout(t);
  t=setTimeout(()=>fetch('/api/set?'+p),30);
}
function togglePower(){
  let b=document.getElementById('pwr');
  let on=b.classList.contains('on');
  b.className='power '+(on?'off':'on');
  b.textContent=on?'OFF':'ON';
  send('power='+(on?0:1));
}
function sendColor(c){
  document.getElementById('clr').value=c;
  let r=parseInt(c.substr(1,2),16),g=parseInt(c.substr(3,2),16),b=parseInt(c.substr(5,2),16);
  send('r='+r+'&g='+g+'&b='+b);
}
function setColor(c){sendColor(c)}
function sendVal(){
  let br=document.getElementById('br').value;
  let sp=document.getElementById('sp').value;
  document.getElementById('brv').textContent=br;
  document.getElementById('spv').textContent=sp;
  send('brightness='+br+'&speed='+sp);
}
function setMode(m){
  document.querySelectorAll('.mode').forEach(e=>e.classList.remove('active'));
  document.querySelector('[data-m="'+m+'"]').classList.add('active');
  send('mode='+m);
}
</script>
</body>
</html>
)rawliteral";

// --- API handler ---
void handleSet() {
  if (server.hasArg("power")) power = server.arg("power").toInt();
  if (server.hasArg("r")) colorR = server.arg("r").toInt() * 257;  // 8-bit to 16-bit
  if (server.hasArg("g")) colorG = server.arg("g").toInt() * 257;
  if (server.hasArg("b")) colorB = server.arg("b").toInt() * 257;
  if (server.hasArg("brightness")) brightness = server.arg("brightness").toInt();
  if (server.hasArg("speed")) speed_val = server.arg("speed").toInt();
  if (server.hasArg("mode")) mode = server.arg("mode").toInt();
  server.send(200, "text/plain", "ok");
}

// --- WiFi connect ---
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  int n = WiFi.scanNetworks();
  int bestIdx = -1, bestRSSI = -999;
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i) == "HAL" && WiFi.RSSI(i) > bestRSSI) {
      bestRSSI = WiFi.RSSI(i);
      bestIdx = i;
    }
  }
  if (bestIdx >= 0)
    WiFi.begin(ssid, password, WiFi.channel(bestIdx), WiFi.BSSID(bestIdx));
  else
    WiFi.begin(ssid, password);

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

  connectWiFi();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

    ArduinoOTA.setHostname("xiao-led");
    ArduinoOTA.begin();

    server.on("/", []() { server.send(200, "text/html", HTML); });
    server.on("/api/set", handleSet);
    server.begin();
    Serial.println("Web server ready");
  }
}

void loop() {
  server.handleClient();
  ArduinoOTA.handle();

  static uint16_t t = 0;

  startFrame();

  if (!power) {
    for (int i = 0; i < NUM_LEDS; i++) sendLED(0, 0, 0, 0);
  }
  else if (mode == 1) {
    // Solid
    for (int i = 0; i < NUM_LEDS; i++) sendLED(brightness, colorR, colorG, colorB);
  }
  else if (mode == 2) {
    // Wave
    for (int i = 0; i < NUM_LEDS; i++) {
      uint8_t raw = sin8((uint8_t)(i * 2 - t));
      uint32_t x = raw;
      uint32_t x2 = x * x;
      uint32_t eased = (3 * x2 - ((2 * x2 * x) >> 8)) >> 8;
      if (eased > 255) eased = 255;
      uint32_t crushed = (eased * eased) >> 8;
      sendLED(brightness,
        (uint16_t)((uint32_t)colorR * crushed >> 8),
        (uint16_t)((uint32_t)colorG * crushed >> 8),
        (uint16_t)((uint32_t)colorB * crushed >> 8));
    }
  }
  else if (mode == 3) {
    // Rainbow
    for (int i = 0; i < NUM_LEDS; i++) {
      uint8_t hue = (uint8_t)(i * 2 + t);
      uint8_t region = hue / 43;
      uint8_t rem = (hue - region * 43) * 6;
      uint16_t r, g, b;
      switch (region) {
        case 0: r=65535; g=(uint16_t)rem<<8; b=0; break;
        case 1: r=(uint16_t)(255-rem)<<8; g=65535; b=0; break;
        case 2: r=0; g=65535; b=(uint16_t)rem<<8; break;
        case 3: r=0; g=(uint16_t)(255-rem)<<8; b=65535; break;
        case 4: r=(uint16_t)rem<<8; g=0; b=65535; break;
        default: r=65535; g=0; b=(uint16_t)(255-rem)<<8; break;
      }
      sendLED(brightness, r, g, b);
    }
  }
  else if (mode == 4) {
    // Noise
    for (int i = 0; i < NUM_LEDS; i++) {
      uint16_t v = i * 137 + t * 251;
      v = (v << 3) ^ (v >> 5);
      v = v * 73 + 197;
      uint8_t val = (uint8_t)((v ^ (v >> 8)) & 0xFF);
      sendLED(brightness,
        (uint16_t)((uint32_t)colorR * val >> 8),
        (uint16_t)((uint32_t)colorG * val >> 8),
        (uint16_t)((uint32_t)colorB * val >> 8));
    }
  }
  else if (mode == 5) {
    // Breathe
    uint8_t breath = sin8((uint8_t)(t / 2));
    uint32_t b32 = (uint32_t)breath * breath >> 8;
    for (int i = 0; i < NUM_LEDS; i++) {
      sendLED(brightness,
        (uint16_t)((uint32_t)colorR * b32 >> 8),
        (uint16_t)((uint32_t)colorG * b32 >> 8),
        (uint16_t)((uint32_t)colorB * b32 >> 8));
    }
  }
  else if (mode == 6) {
    // Chase
    for (int i = 0; i < NUM_LEDS; i++) {
      bool on = ((i + t) % 12) < 4;
      if (on) sendLED(brightness, colorR, colorG, colorB);
      else sendLED(0, 0, 0, 0);
    }
  }

  endFrame();
  t += speed_val;
  yield();
}
