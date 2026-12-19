#include "rest_data.h"
#include <WiFi.h>
#include <HTTPClient.h>

#define HTTP_TIMEOUT_MS 15000
#define ID_MAX_LEN      32

bool data_wifi_connect(const char *ssid, const char *password) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }
  Serial.println("WiFi connection failed");
  return false;
}

// Read airTemperature (and _id) from the last object of the "Docs" array (the latest reading).
// The last object is the text from the last '{' to the following '}'
// (Docs entries are flat objects, so there are no nested braces).
static bool parse_last_doc_temperature(const char *json, float *temperature, char *id_out) {
  const char *docs = strstr(json, "\"Docs\"");
  if (!docs) {
    Serial.println("[parse] \"Docs\" not found in response");
    return false;
  }
  Serial.println("[parse] Found \"Docs\"");

  const char *obj_start = strrchr(json, '{');
  if (!obj_start || obj_start < docs) {
    Serial.println("[parse] No object found in Docs");
    return false;
  }
  const char *obj_end = strchr(obj_start, '}');
  if (!obj_end) {
    Serial.println("[parse] Last Docs object has no closing brace");
    return false;
  }
  size_t obj_len = obj_end - obj_start;
  Serial.printf("[parse] Last Docs object is %u bytes\n", (unsigned)obj_len);

  // Work on a NUL terminated copy of just the last object
  String obj = String(obj_start).substring(0, obj_len);
  Serial.print("[parse] Last Docs object: ");
  Serial.println(obj);

  int key = obj.indexOf("\"airTemperature\"");
  if (key < 0) {
    Serial.println("[parse] \"airTemperature\" not found in last Docs object");
    return false;
  }
  int colon = obj.indexOf(':', key);
  if (colon < 0) {
    Serial.println("[parse] No ':' after \"airTemperature\"");
    return false;
  }
  String value = obj.substring(colon + 1);
  value.trim();
  Serial.printf("[parse] airTemperature raw text: '%s'\n", value.c_str());
  *temperature = value.toFloat();  // Stops at the first ',' or other non-numeric character
  Serial.printf("[parse] airTemperature = %.2f\n", *temperature);

  // Optional timestamp
  id_out[0] = '\0';
  int id_key = obj.indexOf("\"_id\"");
  if (id_key >= 0) {
    int q1 = obj.indexOf('"', id_key + 5);
    int q2 = q1 >= 0 ? obj.indexOf('"', q1 + 1) : -1;
    if (q2 > q1 && (q2 - q1 - 1) < ID_MAX_LEN) {
      String id = obj.substring(q1 + 1, q2);
      strcpy(id_out, id.c_str());
    }
  }
  Serial.printf("[parse] _id = '%s'\n", id_out);
  return true;
}

static String zone = "zone2";  // Zone requested from the REST API (changed with data_set_zone)

void data_set_zone(const char *new_zone) {
  zone = new_zone;
  Serial.printf("[fetch] Zone set to %s\n", zone.c_str());
}

const char *data_get_zone() {
  return zone.c_str();
}

bool data_set_light(const char *light_zone, const char *state) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[light] WiFi not connected");
    return false;
  }

  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  String lightURL = String(LIGHT_URL) + light_zone;
  Serial.printf("[light] POST %s\n", lightURL.c_str());
  if (!http.begin(lightURL)) {
    Serial.println("[light] HTTP begin failed");
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  String payload = String("{\"lightState\": \"") + state + "\"}";
  Serial.printf("[light] Payload: %s\n", payload.c_str());
  int code = http.POST(payload);
  Serial.printf("[light] HTTP status: %d\n", code);
  http.end();
  if (code < 200 || code >= 300) {
    Serial.printf("[light] HTTP POST failed: %s\n", code < 0 ? HTTPClient::errorToString(code).c_str() : "unexpected status");
    return false;
  }
  return true;
}

// Download DATA_URL + zone into body. Returns true on HTTP 200.
static bool http_get_body(String *body) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[fetch] WiFi not connected");
    return false;
  }

  HTTPClient http;
  http.useHTTP10(true);  // Avoid chunked transfer encoding so the body is the raw JSON
  http.setTimeout(HTTP_TIMEOUT_MS);
  String zoneURL = String(DATA_URL) + zone;
  Serial.printf("[fetch] GET %s\n", zoneURL.c_str());
  if (!http.begin(zoneURL)) {
    Serial.println("[fetch] HTTP begin failed");
    return false;
  }
  int code = http.GET();
  Serial.printf("[fetch] HTTP status: %d\n", code);
  if (code != HTTP_CODE_OK) {
    Serial.printf("[fetch] HTTP GET failed: %s\n", HTTPClient::errorToString(code).c_str());
    http.end();
    return false;
  }
  *body = http.getString();
  http.end();
  Serial.printf("[fetch] Received %u bytes\n", (unsigned)body->length());
  Serial.print("[fetch] Body (first 300 chars): ");
  Serial.println(body->substring(0, 300));
  return true;
}

// Read the number after "key" inside [start, end). The key is matched as plain text, so a
// partial key such as "umidity\"" matches "humidity", "airHumidity", ... Returns NAN if not found.
static float read_number_in(const char *start, const char *end, const char *key) {
  size_t key_len = strlen(key);
  for (const char *k = start; k + key_len < end; k++) {
    if (strncmp(k, key, key_len) != 0) continue;
    const char *colon = k + key_len;
    while (colon < end && *colon != ':') colon++;
    if (colon >= end) return NAN;
    const char *num = colon + 1;
    while (num < end && *num == ' ') num++;
    if (num >= end || (*num != '-' && (*num < '0' || *num > '9'))) return NAN;  // e.g. null
    return strtof(num, NULL);
  }
  return NAN;
}

// Date and time from "_id":"YYYY-MM-DDTHH:MM:SS" inside [start, end). Month 0 means not found / invalid.
static reading_time_t read_time_in(const char *start, const char *end) {
  reading_time_t result = {0, 0, 0, 0};
  const char *key = "\"_id\"";
  size_t key_len = strlen(key);
  for (const char *k = start; k + key_len < end; k++) {
    if (strncmp(k, key, key_len) != 0) continue;
    const char *q = k + key_len;
    while (q < end && *q != '"') q++;  // opening quote of the value
    int month, day, hour, minute;
    if (q < end && sscanf(q + 1, "%*d-%d-%dT%d:%d", &month, &day, &hour, &minute) == 4 &&
        month >= 1 && month <= 12 && day >= 1 && day <= 31 && hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59) {
      result.month = (int8_t)month;
      result.day = (int8_t)day;
      result.hour = (int8_t)hour;
      result.minute = (int8_t)minute;
    }
    break;
  }
  return result;
}

// Parse the flat object starting at '{' : fills the readings (NAN when missing, time.month 0 when missing) and
// returns the position of its closing '}' (NULL if there is none).
static const char *parse_doc(const char *start, float *temperature, float *humidity, float *lux, float *leaf, reading_time_t *time) {
  const char *end = strchr(start, '}');
  if (!end) return NULL;
  *time = read_time_in(start, end);
  *temperature = read_number_in(start, end, "\"airTemperature\"");
  *humidity    = read_number_in(start, end, "umidity\"");
  *lux         = read_number_in(start, end, "ux\"");  // matches "lux", "Lux", "airLux", ...
  *leaf        = read_number_in(start, end, "\"leafTemperature\"");
  return end;
}

// Read airTemperature, humidity, lux and leafTemperature of every object in "Docs" and keep the last max_values
// of them (oldest first). Entries missing a value get NAN, so the arrays stay aligned with each other.
static size_t parse_all_readings(const char *json, float *temps, float *hums, float *lux, float *leaf, reading_time_t *times, size_t max_values) {
  const char *docs = strstr(json, "\"Docs\"");
  if (!docs) return 0;
  float t, h, l, lf;
  reading_time_t tm;

  // Pass 1: count the entries so only the latest max_values are stored
  size_t total = 0;
  for (const char *p = strchr(docs, '{'); p; ) {
    const char *end = parse_doc(p, &t, &h, &l, &lf, &tm);
    if (!end) break;
    if (!isnan(t) || !isnan(h) || !isnan(l) || !isnan(lf)) total++;
    p = strchr(end, '{');
  }
  size_t skip = total > max_values ? total - max_values : 0;

  // Pass 2: store the values
  size_t index = 0, count = 0, hum_count = 0, lux_count = 0, leaf_count = 0;
  for (const char *p = strchr(docs, '{'); p; ) {
    const char *end = parse_doc(p, &t, &h, &l, &lf, &tm);
    if (!end) break;
    if (!isnan(t) || !isnan(h) || !isnan(l) || !isnan(lf)) {
      if (index++ >= skip) {
        temps[count] = t;
        hums[count] = h;
        lux[count] = l;
        leaf[count] = lf;
        times[count] = tm;
        if (!isnan(h)) hum_count++;
        if (!isnan(l)) lux_count++;
        if (!isnan(lf)) leaf_count++;
        count++;
      }
    }
    p = strchr(end, '{');
  }
  Serial.printf("[parse] Found %u readings, kept %u (%u with humidity, %u with lux, %u with leaf temperature)\n",
                (unsigned)total, (unsigned)count, (unsigned)hum_count, (unsigned)lux_count, (unsigned)leaf_count);
  return count;
}

bool data_fetch_readings(float *temps, float *hums, float *lux, float *leaf, reading_time_t *times, size_t max_values, size_t *count, String *timestamp) {
  Serial.println("[fetch] Starting history fetch");
  String body;
  if (!http_get_body(&body)) return false;

  *count = parse_all_readings(body.c_str(), temps, hums, lux, leaf, times, max_values);
  if (*count == 0) {
    Serial.println("[fetch] No airTemperature/humidity values in response");
    return false;
  }
  if (timestamp) {
    float latest;
    char id[ID_MAX_LEN] = "";
    parse_last_doc_temperature(body.c_str(), &latest, id);
    *timestamp = id;
  }
  return true;
}

bool data_fetch_latest_temperature(float *temperature, String *timestamp) {
  Serial.println("[fetch] Starting temperature fetch");
  String body;
  if (!http_get_body(&body)) return false;

  char id[ID_MAX_LEN] = "";
  if (!parse_last_doc_temperature(body.c_str(), temperature, id)) {
    Serial.println("[fetch] Could not read airTemperature from response");
    return false;
  }
  if (timestamp) *timestamp = id;
  Serial.printf("[fetch] Done: %.2f (at '%s')\n", *temperature, id);
  return true;
}
