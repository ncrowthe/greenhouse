#include "temperature_ui.h"
#include "rest_data.h"

lvgl_temperature_ui guider_temperature_ui;  //temperature ui structure

#define REFRESH_INTERVAL_MS (10UL * 60UL * 1000UL)  // Reload the chart data every 10 minutes

#define CHART_MAX_POINTS 100   // Show at most the latest 100 readings
#define CHART_SCALE      10    // The chart stores integers, so values are kept in tenths of a unit

#define COLOR_TEMP 0x00C0FF    // Temperature line / axis (blue)
#define COLOR_HUM  0xFF9020    // Humidity line / axis (orange)
#define COLOR_LUX  0x40E060    // Lux line (green)
#define COLOR_LEAF 0xE060E0    // Leaf temperature line (magenta)

#define LEGEND_Y    266        // Top of the legend row (Leaf Temperature / Lux) under the chart
#define BTN_W       105        // Bottom button row: 4 buttons spread over the 480 px wide screen
#define BTN_H       30
#define BTN_GAP     10
#define BTN_MARGIN  15

static reading_time_t reading_times[CHART_MAX_POINTS];  // Date/time (from "_id") of each plotted reading

//Write the Y axis tick labels: primary Y = temperature, secondary Y = humidity
//(the X axis labels are separate lv_label objects, see x_axis_set_hours)
static void chart_tick_label_cb(lv_event_t *e) {
  lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
  if (!lv_obj_draw_part_check_type(dsc, &lv_chart_class, LV_CHART_DRAW_PART_TICK_LABEL) || !dsc->text) return;

#if LV_VERSION_CHECK(8, 3, 0)
  const size_t len = dsc->text_length;
#else
  const size_t len = sizeof(dsc->text);
#endif
  if (dsc->id == LV_CHART_AXIS_PRIMARY_Y) {
    snprintf(dsc->text, len, "%.1f", (float)dsc->value / CHART_SCALE);
  } else if (dsc->id == LV_CHART_AXIS_SECONDARY_Y) {
    snprintf(dsc->text, len, "%.0f", (float)dsc->value / CHART_SCALE);
  }
}

//Set the X axis labels: the hour of the day (24h, HH) of readings spread evenly from the oldest to the latest
static void x_axis_set_hours(lvgl_temperature_ui *ui, size_t count) {
  for (int k = 0; k < X_LABEL_COUNT; k++) {
    char text[8] = "--";
    if (count > 0) {
      const reading_time_t *t = &reading_times[k * (count - 1) / (X_LABEL_COUNT - 1)];
      if (t->month != 0) snprintf(text, sizeof(text), "%02d", t->hour);
    }
    lv_label_set_text(ui->x_labels[k], text);
  }
}

//Min / max of the values that are not NAN. Returns false if there are none.
static bool value_range(const float *values, size_t count, float *vmin, float *vmax) {
  bool found = false;
  for (size_t i = 0; i < count; i++) {
    if (isnan(values[i])) continue;
    if (!found || values[i] < *vmin) *vmin = values[i];
    if (!found || values[i] > *vmax) *vmax = values[i];
    found = true;
  }
  return found;
}

//Fill one chart series (missing readings are left out) and set the Y range of its axis, padded by `pad` units
static void chart_fill_series(lv_obj_t *chart, lv_chart_series_t *series, lv_chart_axis_t axis,
                              const float *values, size_t count, float vmin, float vmax, float pad, bool has_data) {
  lv_chart_set_all_value(chart, series, LV_CHART_POINT_NONE);
  if (!has_data) return;
  lv_chart_set_range(chart, axis, (lv_coord_t)floorf((vmin - pad) * CHART_SCALE),
                                  (lv_coord_t)ceilf((vmax + pad) * CHART_SCALE));
  for (size_t i = 0; i < count; i++) {
    lv_chart_set_next_value(chart, series,
                            isnan(values[i]) ? LV_CHART_POINT_NONE : (lv_coord_t)lroundf(values[i] * CHART_SCALE));
  }
}

//Fill the lux series. LVGL charts only have two Y axes, so lux is scaled into the range of the secondary
//(humidity) axis, lo..hi in units of that axis. The real lux range is shown in the legend label instead.
static void chart_fill_lux_series(lv_obj_t *chart, lv_chart_series_t *series, const float *values, size_t count,
                                  float lmin, float lmax, float lo, float hi, bool has_data) {
  lv_chart_set_all_value(chart, series, LV_CHART_POINT_NONE);
  if (!has_data) return;
  float span = lmax > lmin ? lmax - lmin : 1.0f;
  for (size_t i = 0; i < count; i++) {
    lv_coord_t v = LV_CHART_POINT_NONE;
    if (!isnan(values[i])) v = (lv_coord_t)lroundf((lo + (values[i] - lmin) / span * (hi - lo)) * CHART_SCALE);
    lv_chart_set_next_value(chart, series, v);
  }
}

//Fetch all readings from the REST API and plot temperature, humidity, lux and leaf temperature as four line series
static void temperature_refresh_from_rest() {
  lvgl_temperature_ui *ui = &guider_temperature_ui;
  static float temps[CHART_MAX_POINTS];
  static float hums[CHART_MAX_POINTS];
  static float luxes[CHART_MAX_POINTS];
  static float leaves[CHART_MAX_POINTS];
  size_t count = 0;
  String timestamp;
  if (data_fetch_readings(temps, hums, luxes, leaves, reading_times, CHART_MAX_POINTS, &count, &timestamp)) {
    x_axis_set_hours(ui, count);
    float tmin = 0, tmax = 0, hmin = 0, hmax = 0, lmin = 0, lmax = 0, fmin = 0, fmax = 0;
    bool has_t = value_range(temps, count, &tmin, &tmax);
    bool has_h = value_range(hums, count, &hmin, &hmax);
    bool has_l = value_range(luxes, count, &lmin, &lmax);
    bool has_f = value_range(leaves, count, &fmin, &fmax);

    // Air and leaf temperature share the primary axis, so it spans both ranges
    float pmin = tmin, pmax = tmax;
    if (has_f && (!has_t || fmin < pmin)) pmin = fmin;
    if (has_f && (!has_t || fmax > pmax)) pmax = fmax;

    // Chart: one point per reading; temperature range padded by 1 degree, humidity by 2 %
    lv_chart_set_point_count(ui->chart, count);
    chart_fill_series(ui->chart, ui->series, LV_CHART_AXIS_PRIMARY_Y, temps, count, pmin, pmax, 1.0f, has_t);
    chart_fill_series(ui->chart, ui->series_leaf, LV_CHART_AXIS_PRIMARY_Y, leaves, count, pmin, pmax, 1.0f, has_f);
    chart_fill_series(ui->chart, ui->series_hum, LV_CHART_AXIS_SECONDARY_Y, hums, count, hmin, hmax, 2.0f, has_h);
    // Lux shares the secondary axis; without humidity data the axis falls back to 0..100
    float lo = has_h ? hmin - 2.0f : 0.0f, hi = has_h ? hmax + 2.0f : 100.0f;
    if (!has_h) lv_chart_set_range(ui->chart, LV_CHART_AXIS_SECONDARY_Y, (lv_coord_t)(lo * CHART_SCALE), (lv_coord_t)(hi * CHART_SCALE));
    chart_fill_lux_series(ui->chart, ui->series_lux, luxes, count, lmin, lmax, lo, hi, has_l);
    lv_chart_refresh(ui->chart);

    // LVGL's built-in printf has no float support (LV_SPRINTF_USE_FLOAT), so format with the standard snprintf
    char text[96];
    Serial.printf("[ui] Showing %u readings, latest %.1f C / %.1f %% (%s)\n",
                  (unsigned)count, temps[count - 1], hums[count - 1], timestamp.c_str());
    lv_label_set_text(ui->timestamp, timestamp.c_str());

    if (has_l) snprintf(text, sizeof(text), "Lux %.0f..%.0f (scaled)", lmin, lmax);
    else snprintf(text, sizeof(text), "Lux (no data)");
    lv_label_set_text(ui->lux_title, text);
  } else {
    Serial.println("Failed to load temperature from REST API.");
    lv_label_set_text(ui->timestamp, "No data");
    x_axis_set_hours(ui, 0);
    lv_label_set_text(ui->lux_title, "Lux");
  }
  lv_obj_align(ui->timestamp, LV_ALIGN_TOP_MID, 0, 6);
  lv_obj_align(ui->lux_title, LV_ALIGN_TOP_RIGHT, -10, LEGEND_Y);
}

//LVGL timer: periodic reload from the REST API
static void temperature_timer_cb(lv_timer_t *timer) {
  Serial.println("Refresh interval elapsed, reloading.");
  temperature_refresh_from_rest();
}

//Tap the screen: reload the reading from the REST API
static void temperature_event_handler(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    Serial.println("Screen tapped, reloading.");
    temperature_refresh_from_rest();
  }
}

static const char *const ZONE_NAMES[ZONE_BUTTON_COUNT] = {"zone1", "zone2"};

//Highlight the button of the zone that is currently shown
static void zone_buttons_update(lvgl_temperature_ui *ui) {
  for (int k = 0; k < ZONE_BUTTON_COUNT; k++) {
    if (strcmp(ZONE_NAMES[k], data_get_zone()) == 0) lv_obj_add_state(ui->zone_btn[k], LV_STATE_CHECKED);
    else lv_obj_clear_state(ui->zone_btn[k], LV_STATE_CHECKED);
  }
}

//Zone1 / Zone2 button pressed: select the zone in rest_data and reload the chart
static void zone_button_handler(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
  const char *zone = (const char *)lv_event_get_user_data(e);
  Serial.printf("Button %s pressed, reloading.\n", zone);
  data_set_zone(zone);
  zone_buttons_update(&guider_temperature_ui);
  temperature_refresh_from_rest();
}

//Light buttons: one per zone, each with three states. Each press sends the next state (AUTO -> ON -> OFF -> AUTO)
//to LIGHT_URL + that zone
static const char *const LIGHT_STATES[] = {"AUTO", "ON", "OFF"};
#define LIGHT_STATE_COUNT 3
static int light_state[ZONE_BUTTON_COUNT] = {0, 0};  // Index of the state last sent per zone (assumed to start in AUTO)

static void light_button_update(lvgl_temperature_ui *ui, int k) {
  char text[24];
  snprintf(text, sizeof(text), "L%d: %s", k + 1, LIGHT_STATES[light_state[k]]);
  lv_label_set_text(ui->light_label[k], text);
  lv_obj_center(ui->light_label[k]);
  if (light_state[k] == 1) lv_obj_add_state(ui->light_btn[k], LV_STATE_CHECKED);  // ON is highlighted
  else lv_obj_clear_state(ui->light_btn[k], LV_STATE_CHECKED);
}

static void light_button_handler(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
  int k = (int)(intptr_t)lv_event_get_user_data(e);  // Zone index of the pressed button
  int next = (light_state[k] + 1) % LIGHT_STATE_COUNT;
  Serial.printf("Light button of %s pressed, sending %s.\n", ZONE_NAMES[k], LIGHT_STATES[next]);
  if (data_set_light(ZONE_NAMES[k], LIGHT_STATES[next])) light_state[k] = next;  // Keep the old state if the request failed
  else Serial.println("Failed to set the light state.");
  light_button_update(&guider_temperature_ui, k);
}

//Build the temperature screen: black background with the timestamp and the temperature chart
void setup_scr_temperature(lvgl_temperature_ui *ui){
  ui->screen = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(ui->screen, lv_color_hex(0x000000), LV_PART_MAIN);
  lv_obj_set_style_border_width(ui->screen, 0, LV_PART_MAIN);
  lv_obj_clear_flag(ui->screen, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(ui->screen, temperature_event_handler, LV_EVENT_CLICKED, NULL);

  ui->timestamp = lv_label_create(ui->screen);
  lv_obj_set_style_text_color(ui->timestamp, lv_color_hex(0x888888), LV_PART_MAIN);

  // Line chart (see LVGL "chart" widget, LV_CHART_TYPE_LINE) with the airTemperature and humidity history
  // The tick labels are drawn outside the chart area, so the chart is smaller than the free space
  ui->chart = lv_chart_create(ui->screen);
  lv_obj_set_size(ui->chart, 370, 210);
  lv_obj_align(ui->chart, LV_ALIGN_TOP_LEFT, 55, 30);
  lv_obj_clear_flag(ui->chart, LV_OBJ_FLAG_CLICKABLE);  // Let taps reach the screen so they reload the data
  lv_chart_set_type(ui->chart, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(ui->chart, 3, 3);
  // Axis ticks with labels: major length, minor length, major count, minor count, labels on, space reserved for labels
  lv_chart_set_axis_tick(ui->chart, LV_CHART_AXIS_PRIMARY_Y, 6, 3, 5, 2, true, 45);
  lv_chart_set_axis_tick(ui->chart, LV_CHART_AXIS_SECONDARY_Y, 6, 3, 5, 2, true, 40);
  lv_chart_set_axis_tick(ui->chart, LV_CHART_AXIS_PRIMARY_X, 6, 0, X_LABEL_COUNT, 0, false, 0);  // Tick marks only, labels are added below
  lv_obj_add_event_cb(ui->chart, chart_tick_label_cb, LV_EVENT_DRAW_PART_BEGIN, NULL);
  lv_obj_set_style_text_color(ui->chart, lv_color_hex(0xAAAAAA), LV_PART_TICKS);
  lv_obj_set_style_line_color(ui->chart, lv_color_hex(0x888888), LV_PART_TICKS);
  lv_obj_set_style_bg_color(ui->chart, lv_color_hex(0x101010), LV_PART_MAIN);
  lv_obj_set_style_border_color(ui->chart, lv_color_hex(0x444444), LV_PART_MAIN);
  lv_obj_set_style_line_color(ui->chart, lv_color_hex(0x333333), LV_PART_MAIN);  // Division lines
  lv_obj_set_style_size(ui->chart, 0, LV_PART_INDICATOR);                         // No point markers
  lv_obj_set_style_line_width(ui->chart, 2, LV_PART_ITEMS);
  ui->series = lv_chart_add_series(ui->chart, lv_color_hex(COLOR_TEMP), LV_CHART_AXIS_PRIMARY_Y);
  ui->series_hum = lv_chart_add_series(ui->chart, lv_color_hex(COLOR_HUM), LV_CHART_AXIS_SECONDARY_Y);
  ui->series_lux = lv_chart_add_series(ui->chart, lv_color_hex(COLOR_LUX), LV_CHART_AXIS_SECONDARY_Y);
  ui->series_leaf = lv_chart_add_series(ui->chart, lv_color_hex(COLOR_LEAF), LV_CHART_AXIS_PRIMARY_Y);

  // Axis titles (colored like their series)
  lv_obj_t *y_title = lv_label_create(ui->screen);
  lv_label_set_text(y_title, "Temperature (C)");
  lv_obj_set_style_text_color(y_title, lv_color_hex(COLOR_TEMP), LV_PART_MAIN);
  lv_obj_align(y_title, LV_ALIGN_TOP_LEFT, 10, 6);

  lv_obj_t *y2_title = lv_label_create(ui->screen);
  lv_label_set_text(y2_title, "Humidity (%)");
  lv_obj_set_style_text_color(y2_title, lv_color_hex(COLOR_HUM), LV_PART_MAIN);
  lv_obj_align(y2_title, LV_ALIGN_TOP_RIGHT, -10, 6);

  lv_obj_t *x_title = lv_label_create(ui->screen);
  lv_label_set_text(x_title, "Leaf Temperature");
  lv_obj_set_style_text_color(x_title, lv_color_hex(COLOR_LEAF), LV_PART_MAIN);
  lv_obj_align(x_title, LV_ALIGN_TOP_LEFT, 60, LEGEND_Y);

  ui->lux_title = lv_label_create(ui->screen);
  lv_obj_set_style_text_color(ui->lux_title, lv_color_hex(COLOR_LUX), LV_PART_MAIN);

  // X axis labels (hour of the day), centered under the major tick marks of the chart
  lv_obj_update_layout(ui->screen);
  lv_area_t area;
  lv_obj_get_content_coords(ui->chart, &area);
  lv_area_t outer;
  lv_obj_get_coords(ui->chart, &outer);
  for (int k = 0; k < X_LABEL_COUNT; k++) {
    ui->x_labels[k] = lv_label_create(ui->screen);
    lv_obj_set_style_text_color(ui->x_labels[k], lv_color_hex(0xAAAAAA), LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->x_labels[k], LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_width(ui->x_labels[k], 30);
    lv_label_set_text(ui->x_labels[k], "--");
    int cx = area.x1 + (area.x2 - area.x1) * k / (X_LABEL_COUNT - 1);
    lv_obj_set_pos(ui->x_labels[k], cx - 15, outer.y2 + 4);
  }

  // Bottom row: Zone1, Zone2, L1, L2 buttons spread evenly over the full screen width (below the legend row)
  static const char *const ZONE_TEXT[ZONE_BUTTON_COUNT] = {"Zone1", "Zone2"};
  for (int k = 0; k < ZONE_BUTTON_COUNT; k++) {
    ui->zone_btn[k] = lv_btn_create(ui->screen);
    lv_obj_set_size(ui->zone_btn[k], BTN_W, BTN_H);
    lv_obj_align(ui->zone_btn[k], LV_ALIGN_BOTTOM_LEFT, BTN_MARGIN + k * (BTN_W + BTN_GAP), -4);
    lv_obj_set_style_bg_color(ui->zone_btn[k], lv_color_hex(0x303030), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->zone_btn[k], lv_color_hex(0x2080D0), LV_PART_MAIN | LV_STATE_CHECKED);  // Selected zone
    lv_obj_add_event_cb(ui->zone_btn[k], zone_button_handler, LV_EVENT_CLICKED, (void *)ZONE_NAMES[k]);
    lv_obj_t *btn_label = lv_label_create(ui->zone_btn[k]);
    lv_label_set_text(btn_label, ZONE_TEXT[k]);
    lv_obj_center(btn_label);
  }
  zone_buttons_update(ui);

  // Light buttons (one per zone) next to the zone buttons
  for (int k = 0; k < ZONE_BUTTON_COUNT; k++) {
    ui->light_btn[k] = lv_btn_create(ui->screen);
    lv_obj_set_size(ui->light_btn[k], BTN_W, BTN_H);
    lv_obj_align(ui->light_btn[k], LV_ALIGN_BOTTOM_LEFT, BTN_MARGIN + (ZONE_BUTTON_COUNT + k) * (BTN_W + BTN_GAP), -4);
    lv_obj_set_style_bg_color(ui->light_btn[k], lv_color_hex(0x303030), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->light_btn[k], lv_color_hex(0xD0A020), LV_PART_MAIN | LV_STATE_CHECKED);  // Light ON
    lv_obj_add_event_cb(ui->light_btn[k], light_button_handler, LV_EVENT_CLICKED, (void *)(intptr_t)k);
    ui->light_label[k] = lv_label_create(ui->light_btn[k]);
    light_button_update(ui, k);
  }

  temperature_refresh_from_rest();
  lv_timer_create(temperature_timer_cb, REFRESH_INTERVAL_MS, NULL);  // Then reload every 10 minutes
}
