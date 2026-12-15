#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <stdbool.h>

#include "lvgl.h"

/* Make the two dashboard screens and show the main screen.
 * Call this function one time, after display_init(). */
void dashboard_create(void);

/* Move the needles to the most recent vehicle data and update the GPS status.
 * dt_s is the time since the last call, in seconds.
 * Call this function one time per frame, from the UI task only. */
void dashboard_update(float dt_s);

/* Stop (true) or start (false) all movement on the dashboard: the needles and the GPS spinner.
 * While the dashboard is stopped, LVGL draws nothing on it. Call this from the UI task only. */
void dashboard_set_paused(bool paused);

/* Call cb when the user touches and holds a dashboard screen. */
void dashboard_on_long_press(lv_event_cb_t cb);

#endif /* DASHBOARD_H */
