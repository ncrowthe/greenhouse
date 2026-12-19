#ifndef __REST_DATA_H
#define __REST_DATA_H

#include "Arduino.h"

// Date and time parsed from the "_id" of a reading ("YYYY-MM-DDTHH:MM:SS"). month == 0 means unknown.
typedef struct {
  int8_t month;
  int8_t day;
  int8_t hour;
  int8_t minute;
} reading_time_t;

// REST API returning {"Docs":[{"_id":"<timestamp>","airTemperature":9.02, ...}, ...]}
#define DATA_URL "http://192.168.0.207:3000/docs?id="   // The zone name ("zone1" / "zone2") is appended

// REST endpoint that switches the light of a zone. It receives a POST with the JSON payload
// {"lightstate": "AUTO" | "ON" | "OFF"}. The zone name ("zone1" / "zone2") is appended, like DATA_URL.
#define LIGHT_URL "http://192.168.0.207:3000/light?id="

// POST {"lightstate": "<state>"} to LIGHT_URL + zone. zone is "zone1" or "zone2", state is "AUTO", "ON" or "OFF".
// Returns true on an HTTP 2xx response.
bool data_set_light(const char *zone, const char *state);

// Select the zone that is requested by the following fetches ("zone1" or "zone2"). The default is "zone2".
void data_set_zone(const char *zone);
const char *data_get_zone();

// Connect to Wi-Fi (blocks until connected or timeout). Returns true on success.
bool data_wifi_connect(const char *ssid, const char *password);

// Download DATA_URL and extract every airTemperature, humidity, lux and leafTemperature in "Docs" (oldest first)
// into temps / hums / lux / leaf. Entries without a value get NAN. At most max_values are kept (the latest ones);
// *count receives how many were stored. times receives the date/time parsed from the "_id" of each entry.
// If timestamp is not NULL it receives the "_id" of the latest entry. Returns true if at least one entry was read.
bool data_fetch_readings(float *temps, float *hums, float *lux, float *leaf, reading_time_t *times, size_t max_values, size_t *count, String *timestamp = NULL);

// Download DATA_URL and extract the airTemperature of the last (latest) entry in "Docs".
// If timestamp is not NULL it receives the "_id" of that entry. Returns true on success.
bool data_fetch_latest_temperature(float *temperature, String *timestamp = NULL);

#endif
