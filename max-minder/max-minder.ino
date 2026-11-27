// Max Minder - single-button daily reminder (ESP8266 / Wemos D1 Mini, USB powered)
//
// The button lights (steady) at the reminder time and stays lit until pressed,
// overnight included. If the next reminder time arrives and it still has not
// been pressed, a dose was missed and it double-flashes until pressed.
// While connecting to WiFi or in WiFi setup mode it blinks slowly and evenly.
// The first press clears the reminder (saved). After that, presses just toggle
// the light as a button/LED test; they do not change the reminder.
// The last press time is stored in flash, so a power blip changes nothing.
// Hold the button 10 seconds (or hold it while plugging in) for WiFi setup.

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <WiFiManager.h>
#include <LittleFS.h>
#include <time.h>
#include <Ticker.h>

// ---- Wiring: change these two if your button is on different pins ----
const int BUTTON_PIN = D5;   // switch to GND, internal pullup
const int LED_PIN    = D2;   // button LED+ (LED- to GND)

const char* HOSTNAME   = "max-minder";     // http://max-minder.local
const char* SETUP_SSID = "Minder-Setup";

const unsigned long LONG_PRESS_MS = 10000;       // hold this long for WiFi setup
const unsigned long DEBOUNCE_MS   = 50;

// Timezones with automatic daylight saving (POSIX TZ strings)
struct Zone { const char* label; const char* tz; };
const Zone ZONES[] = {
  { "US Eastern",        "EST5EDT,M3.2.0,M11.1.0" },
  { "US Central",        "CST6CDT,M3.2.0,M11.1.0" },
  { "US Mountain",       "MST7MDT,M3.2.0,M11.1.0" },
  { "Arizona (no DST)",  "MST7" },
  { "US Pacific",        "PST8PDT,M3.2.0,M11.1.0" },
  { "Alaska",            "AKST9AKDT,M3.2.0,M11.1.0" },
  { "Hawaii",            "HST10" },
  { "UTC",               "UTC0" },
};
const int ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]);

// Settings (saved in /config.txt)
int remHour = 7;
int remMinute = 0;
int zoneIndex = 0;

// State (saved in /state.txt): when the reminder was last cleared (epoch seconds).
// 0 means "never saved yet"; it is initialised once the clock is set.
time_t lastAck = 0;

// Declared up here so the Arduino IDE's auto-generated prototypes can see it.
enum Light { LIGHT_OFF, LIGHT_DUE, LIGHT_MISSED };

ESP8266WebServer server(80);

// Slow even blink while connecting / in WiFi setup (the main loop is not running then).
Ticker wifiBlink;
void toggleLed() { digitalWrite(LED_PIN, !digitalRead(LED_PIN)); }
void wifiBlinkStart() { wifiBlink.attach_ms(500, toggleLed); }
void wifiBlinkStop()  { wifiBlink.detach(); digitalWrite(LED_PIN, LOW); }

// Button debounce state
bool lastReading = HIGH;
bool stableState = HIGH;
unsigned long lastChangeMs = 0;
unsigned long pressStartMs = 0;
bool longPressFired = false;

// ---------------------------------------------------------------- storage

void saveSettings() {
  File f = LittleFS.open("/config.txt", "w");
  if (!f) return;
  f.println(remHour);
  f.println(remMinute);
  f.println(zoneIndex);
  f.close();
}

void loadSettings() {
  File f = LittleFS.open("/config.txt", "r");
  if (!f) return;
  // Read each line into a variable first: constrain() is a macro that evaluates
  // its first argument more than once, which would read extra lines.
  int h = f.readStringUntil('\n').toInt();
  int m = f.readStringUntil('\n').toInt();
  int z = f.readStringUntil('\n').toInt();
  remHour   = constrain(h, 0, 23);
  remMinute = constrain(m, 0, 59);
  zoneIndex = constrain(z, 0, ZONE_COUNT - 1);
  f.close();
}

void saveState() {
  File f = LittleFS.open("/state.txt", "w");
  if (!f) return;
  f.println((long)lastAck);
  f.close();
}

void loadState() {
  File f = LittleFS.open("/state.txt", "r");
  if (!f) return;
  lastAck = (time_t)f.readStringUntil('\n').toInt();
  f.close();
  if (lastAck < 1600000000) lastAck = 0;   // older firmware stored a YYYYMMDD day here
}

// ---------------------------------------------------------------- time

bool timeValid() {
  return time(nullptr) > 1600000000;   // NTP has answered
}

void applyTimezone() {
  configTime(ZONES[zoneIndex].tz, "pool.ntp.org", "time.nist.gov");
}

String formatTime(int h, int m) {
  const char* period = (h < 12) ? "AM" : "PM";
  int h12 = h % 12;
  if (h12 == 0) h12 = 12;
  char buf[12];
  snprintf(buf, sizeof(buf), "%d:%02d %s", h12, m, period);
  return String(buf);
}

// ---------------------------------------------------------------- reminder logic

// The reminder time on the day that is `daysBack` days before today.
// Built with mktime so DST changes are handled.
time_t reminderOn(int daysBack) {
  time_t now = time(nullptr);
  struct tm t = *localtime(&now);
  t.tm_mday -= daysBack;
  t.tm_hour = remHour;
  t.tm_min = remMinute;
  t.tm_sec = 0;
  t.tm_isdst = -1;
  return mktime(&t);
}

// Most recent reminder time that has already passed (today's, or yesterday's).
time_t lastReminder() {
  time_t r = reminderOn(0);
  return (r <= time(nullptr)) ? r : reminderOn(1);
}

// The reminder time before that one.
time_t reminderBefore(time_t r) {
  return (r == reminderOn(0)) ? reminderOn(1) : reminderOn(2);
}

// First time the clock is set with no saved state: start as "cleared now", so a
// fresh install stays dark until the next reminder time.
void initStateIfNeeded() {
  if (lastAck == 0 && timeValid()) {
    lastAck = time(nullptr);
    saveState();
  }
}

Light currentLight() {
  if (!timeValid() || lastAck == 0) return LIGHT_OFF;
  time_t r = lastReminder();
  if (lastAck >= r) return LIGHT_OFF;                    // cleared since the last reminder
  if (lastAck < reminderBefore(r)) return LIGHT_MISSED;  // a whole reminder went by uncleared
  return LIGHT_DUE;
}

void markCleared() {
  if (!timeValid()) return;
  lastAck = time(nullptr);
  saveState();
}

// Test light: toggled by presses while nothing is due. RAM only, never saved.
bool testOn = false;
unsigned long testOnSince = 0;
const unsigned long TEST_LIGHT_MS = 60000;   // a forgotten test light turns itself off

// A press while a reminder is showing clears it. Any other press only toggles
// the test light.
void togglePress() {
  if (currentLight() != LIGHT_OFF) {
    markCleared();
    testOn = false;
  } else {
    testOn = !testOn;
    testOnSince = millis();
  }
}

// ---------------------------------------------------------------- web

void handleRoot() {
  String status;
  String now = "not set yet (waiting for network time)";
  if (timeValid()) {
    time_t tt = time(nullptr);
    struct tm* t = localtime(&tt);
    now = formatTime(t->tm_hour, t->tm_min);
    Light l = currentLight();
    int mins = (int)((time(nullptr) - lastReminder()) / 60);
    if (l == LIGHT_OFF) status = "DONE (cleared since the last reminder)";
    else if (l == LIGHT_DUE) status = "WAITING (" + String(mins) + " min)";
    else status = "MISSED - not cleared since the previous reminder";
  } else {
    status = "unknown";
  }

  char timeValue[6];
  snprintf(timeValue, sizeof(timeValue), "%02d:%02d", remHour, remMinute);

  String html = "<!DOCTYPE html><html><head>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<title>Max Minder</title><style>";
  html += "body{font-family:Arial,sans-serif;max-width:400px;margin:20px auto;padding:0 10px}";
  html += ".box{background:#f0f0f0;padding:15px;border-radius:8px;margin-bottom:20px}";
  html += ".box p{margin:5px 0}";
  html += "label{display:block;margin-top:10px;font-weight:bold}";
  html += "input,select{padding:8px;width:100%;box-sizing:border-box;margin-top:5px}";
  html += "button{background:#4CAF50;color:#fff;padding:12px;border:none;width:100%;margin-top:15px;border-radius:4px}";
  html += "</style></head><body><h1>Max Minder</h1>";

  html += "<div class='box'>";
  html += "<p><strong>Current time:</strong> " + now + "</p>";
  html += "<p><strong>Reminder:</strong> " + formatTime(remHour, remMinute) + "</p>";
  html += "<p><strong>Status:</strong> " + status + "</p>";
  html += "</div>";

  html += "<form class='box' method='POST' action='/save'>";
  html += "<label>Reminder time</label>";
  html += "<input type='time' name='time' value='" + String(timeValue) + "'>";
  html += "<label>Timezone</label><select name='zone'>";
  for (int i = 0; i < ZONE_COUNT; i++) {
    html += "<option value='" + String(i) + "'";
    if (i == zoneIndex) html += " selected";
    html += ">" + String(ZONES[i].label) + "</option>";
  }
  html += "</select><button type='submit'>Save Settings</button></form>";

  html += "</body></html>";

  server.send(200, "text/html", html);
}

void redirectHome() {
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "OK");
}

void handleSave() {
  if (server.hasArg("time")) {
    String v = server.arg("time");          // "HH:MM"
    int colon = v.indexOf(':');
    if (colon > 0) {
      remHour   = constrain(v.substring(0, colon).toInt(), 0, 23);
      remMinute = constrain(v.substring(colon + 1).toInt(), 0, 59);
    }
  }
  if (server.hasArg("zone")) {
    zoneIndex = constrain(server.arg("zone").toInt(), 0, ZONE_COUNT - 1);
    applyTimezone();
  }
  saveSettings();                            // does not touch the cleared state
  redirectHome();
}

// ---------------------------------------------------------------- wifi setup

void startConfigPortal() {
  wifiBlinkStart();
  WiFiManager wifiManager;
  wifiManager.setConfigPortalTimeout(180);
  wifiManager.startConfigPortal(SETUP_SSID);
  wifiBlinkStop();
  ESP.restart();
}

// ---------------------------------------------------------------- button

void handleButton() {
  bool reading = digitalRead(BUTTON_PIN);
  unsigned long nowMs = millis();

  if (reading != lastReading) {
    lastReading = reading;
    lastChangeMs = nowMs;
  }

  if (nowMs - lastChangeMs > DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) {                // pressed: react immediately
      pressStartMs = nowMs;
      longPressFired = false;
      togglePress();
    }
  }

  if (stableState == LOW && !longPressFired && nowMs - pressStartMs > LONG_PRESS_MS) {
    longPressFired = true;
    startConfigPortal();
  }
}

// ---------------------------------------------------------------- setup / loop

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  if (!LittleFS.begin()) Serial.println("LittleFS mount failed");
  loadSettings();
  loadState();

  // Button held while plugging in: WiFi setup
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(100);
    if (digitalRead(BUTTON_PIN) == LOW) startConfigPortal();
  }

  WiFi.hostname(HOSTNAME);
  WiFiManager wifiManager;
  wifiManager.setConfigPortalTimeout(180);
  wifiBlinkStart();                          // slow blink while connecting / in setup
  if (!wifiManager.autoConnect(SETUP_SSID)) ESP.restart();
  wifiBlinkStop();

  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  MDNS.begin(HOSTNAME);
  applyTimezone();                           // NTP syncs in the background; no blocking wait

  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
}

void loop() {
  server.handleClient();
  MDNS.update();
  handleButton();

  initStateIfNeeded();

  bool on = false;
  switch (currentLight()) {
    case LIGHT_OFF:
      if (testOn && millis() - testOnSince > TEST_LIGHT_MS) testOn = false;
      on = testOn;
      break;
    case LIGHT_DUE:    on = true; break;                     // steady
    case LIGHT_MISSED: {                                      // flash-flash ... pause
      unsigned long ph = millis() % 1600;
      on = (ph < 150) || (ph >= 300 && ph < 450);
      break;
    }
  }
  digitalWrite(LED_PIN, on);

  delay(10);
}
