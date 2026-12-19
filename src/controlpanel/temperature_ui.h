#ifndef __TEMPERATURE_UI_H
#define __TEMPERATURE_UI_H

#include "lvgl.h"
#include "Arduino.h"

#define X_LABEL_COUNT 5   //Number of labels (and major tick marks) on the X axis
#define ZONE_BUTTON_COUNT 2   //Number of zones (Zone1 / Zone2)

typedef struct lvgl_temperature
{
	lv_obj_t *screen;
	lv_obj_t *timestamp;
	lv_obj_t *chart;
	lv_obj_t *x_labels[X_LABEL_COUNT];   //X axis labels: hour of the day (HH)
	lv_obj_t *zone_btn;                      //Single button that toggles between Zone1 and Zone2 (bottom of the screen)
	lv_obj_t *zone_label;                    //Text of the zone button (name of the zone currently shown)
	lv_obj_t *light_btn;                        //Light button of the selected zone: cycles AUTO -> ON -> OFF and posts it to LIGHT_URL
	lv_obj_t *light_label;                      //Text of the light button ("L1: <state>")
	lv_obj_t *lux_title;              //lux legend with its value range
	lv_chart_series_t *series;       //airTemperature (primary Y axis)
	lv_chart_series_t *series_hum;    //humidity (secondary Y axis)
	lv_chart_series_t *series_lux;    //lux (secondary Y axis, scaled to the humidity axis range)
	lv_chart_series_t *series_leaf;   //leafTemperature (primary Y axis, shared with airTemperature)
}lvgl_temperature_ui;

extern lvgl_temperature_ui guider_temperature_ui;    //temperature ui structure

void setup_scr_temperature(lvgl_temperature_ui *ui); //Build the temperature screen (shows the latest reading from the REST API)

#endif
