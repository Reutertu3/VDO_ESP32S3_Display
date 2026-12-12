#ifndef DASHBOARD_H
#define DASHBOARD_H

/* Make the two dashboard screens and show the main screen.
 * Call this function one time, after display_init(). */
void dashboard_create(void);

/* Move the needles to the most recent vehicle data and update the GPS status.
 * dt_s is the time since the last call, in seconds.
 * Call this function one time per frame, from the UI task only. */
void dashboard_update(float dt_s);

#endif /* DASHBOARD_H */
