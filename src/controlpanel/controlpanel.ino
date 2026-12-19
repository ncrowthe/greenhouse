/**
 * Sketch_14.1_Lvgl_Picture.ino
 * Connects to Wi-Fi, downloads the sensor readings from a REST API
 * (see DATA_URL in rest_data.h) and shows the latest air temperature using LVGL.
 * Tap the screen to reload it.
 */

#define FNK0104N_3P5_320x480_ST77922 1

#include "display.h"
#include "temperature_ui.h"
#include "rest_data.h"

// Wi-Fi credentials: change these to match your network
const char *WIFI_SSID     = "VM7763450";
const char *WIFI_PASSWORD = "udWrTpeejf86gugx";

Display screen;  // Create an instance of the Display class

void setup() {
  Serial.begin(115200);  // Initialize serial communication at 115200 baud rate


  Serial.println("Init screen");

  /*** Initialize the screen ***/
  screen.init();


  Serial.println("WIFI");
  /* Connect to Wi-Fi so the readings can be fetched from the REST API */
  data_wifi_connect(WIFI_SSID, WIFI_PASSWORD);

  setup_scr_temperature(&guider_temperature_ui);  // Also downloads and shows the latest reading from DATA_URL
  lv_scr_load(guider_temperature_ui.screen);

  Serial.println("Setup done");
}

void loop() {
  screen.routine();  // Let the GUI do its work
  delay(5);
}
