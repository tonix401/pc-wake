// Presses a PC's power button for 0.5 s over Wi-Fi, through an optocoupler on one GPIO.
//
//   GET  /nonce  -> one-time challenge (32 hex chars, valid for 10 s)
//   POST /wake   -> header X-Auth: hex(HMAC-SHA256(WAKE_SECRET, nonce)), then the pin pulses
//   POST /check  -> same X-Auth check as /wake, but only answers "ok" (or 403): tests the secret without pressing
//   GET  /health -> JSON with die temperature, uptime, heap and Wi-Fi signal (no auth, nothing secret)
//
// The secret never crosses the network and a nonce works once, so a captured request is useless.

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <mbedtls/md.h>
#include "secrets.h"
#include "display.h"

#ifndef PIN_PWR
#define PIN_PWR 2  // not verified against the board's header: check before wiring
#endif

constexpr uint32_t PULSE_MS = 500;
constexpr uint32_t NONCE_TTL_MS = 10000;
constexpr uint32_t MIN_AUTH_GAP_MS = 1000;
constexpr uint8_t MAX_FAILS = 5;
constexpr uint32_t LOCKOUT_MS = 60000;
constexpr uint32_t WIFI_RETRY_MS = 15000;
constexpr uint32_t TEMP_REFRESH_MS = 5000;

WebServer server(80);

char nonce[33];
uint32_t nonceAt = 0;
bool nonceValid = false;
uint32_t lastAuthAt = 0;
uint8_t fails = 0;
uint32_t lockedUntil = 0;
uint32_t lastWifiTry = 0;
uint32_t lastTempAt = 0;

static void hex(const uint8_t *in, size_t n, char *out) {
  static const char d[] = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) {
    out[2 * i] = d[in[i] >> 4];
    out[2 * i + 1] = d[in[i] & 15];
  }
  out[2 * n] = 0;
}

static void hmacHex(const char *key, const char *msg, char out[65]) {
  uint8_t mac[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                  (const uint8_t *)key, strlen(key),
                  (const uint8_t *)msg, strlen(msg), mac);
  hex(mac, sizeof mac, out);
}

static bool sameBytes(const char *a, const char *b, size_t n) {
  uint8_t diff = 0;
  for (size_t i = 0; i < n; i++) diff |= a[i] ^ b[i];
  return diff == 0;
}

static void showTemp() {
  char t[8];
  snprintf(t, sizeof t, "%.1fC", temperatureRead());
  lcdText(40, 146, 4, t, LCD_WHITE, LCD_BLACK, 6);
}

static void handleHealth() {
  char body[160];
  snprintf(body, sizeof body,
           "{\"temp_c\":%.1f,\"uptime_s\":%lu,\"free_heap\":%lu,\"min_free_heap\":%lu,\"wifi_rssi\":%d,\"locked\":%s}",
           temperatureRead(), (unsigned long)(millis() / 1000), (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getMinFreeHeap(), WiFi.RSSI(), millis() < lockedUntil ? "true" : "false");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

static void handleNonce() {
  uint8_t raw[16];
  esp_fill_random(raw, sizeof raw);
  hex(raw, sizeof raw, nonce);
  nonceAt = millis();
  nonceValid = true;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", nonce);
}

// Checks X-Auth against the pending nonce, with the rate limit and lockout. On failure it has already replied.
static bool authorized() {
  uint32_t now = millis();
  if (now < lockedUntil) {
    server.send(429, "text/plain", "locked");
    return false;
  }
  if (lastAuthAt && now - lastAuthAt < MIN_AUTH_GAP_MS) {
    server.send(429, "text/plain", "slow down");
    return false;
  }
  lastAuthAt = now;

  // A nonce is single use whatever the outcome.
  bool fresh = nonceValid && now - nonceAt < NONCE_TTL_MS;
  nonceValid = false;

  String got = server.header("X-Auth");
  char want[65];
  hmacHex(WAKE_SECRET, nonce, want);
  bool ok = fresh && got.length() == 64 && sameBytes(got.c_str(), want, 64);

  if (!ok) {
    if (++fails >= MAX_FAILS) {
      lockedUntil = now + LOCKOUT_MS;
      fails = 0;
    }
    server.send(403, "text/plain", "denied");
    return false;
  }
  fails = 0;
  return true;
}

static void handleCheck() {
  if (authorized()) server.send(200, "text/plain", "ok");
}

static void handleWake() {
  if (!authorized()) return;
  uint32_t start = millis();
  digitalWrite(PIN_PWR, HIGH);
  lcdFill(LCD_RED);
  delay(PULSE_MS);
  digitalWrite(PIN_PWR, LOW);
  lcdFill(LCD_BLACK);
  showTemp();
  server.send(200, "text/plain", "pressed");
  Serial.printf("pressed after %lu ms\n", (unsigned long)(millis() - start));
}

void setup() {
  // Level first, then direction, so the pin never goes high at boot.
  digitalWrite(PIN_PWR, LOW);
  pinMode(PIN_PWR, OUTPUT);

  lcdInit();

  Serial.begin(115200);
  delay(1500);
  Serial.printf("pc-wake, sketch built %s %s, pin %d\n", __DATE__, __TIME__, PIN_PWR);

  WiFi.mode(WIFI_STA);
#ifdef STATIC_IP
  WiFi.config(IPAddress(STATIC_IP), IPAddress(GATEWAY), IPAddress(SUBNET), IPAddress(DNS_IP));
#endif
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED && millis() < 20000) delay(250);
  Serial.printf("wifi %s, ip %s\n", WiFi.status() == WL_CONNECTED ? "up" : "down",
                WiFi.localIP().toString().c_str());

  MDNS.begin("pc-wake");

  static const char *headers[] = {"X-Auth"};
  server.collectHeaders(headers, 1);
  server.on("/nonce", HTTP_GET, handleNonce);
  server.on("/health", HTTP_GET, handleHealth);
  server.on("/check", HTTP_POST, handleCheck);
  server.on("/wake", HTTP_POST, handleWake);
  server.begin();
  showTemp();
  Serial.printf("free heap %u, max block %u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  server.handleClient();
  if (millis() - lastTempAt > TEMP_REFRESH_MS) {
    lastTempAt = millis();
    showTemp();
  }
  if (WiFi.status() != WL_CONNECTED && millis() - lastWifiTry > WIFI_RETRY_MS) {
    lastWifiTry = millis();
    WiFi.reconnect();
  }
  delay(2);
}
