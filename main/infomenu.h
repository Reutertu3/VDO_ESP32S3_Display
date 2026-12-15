#ifndef INFOMENU_H
#define INFOMENU_H

/* Connect the information menu to the dashboard screens: a touch hold opens it.
 * Call this function one time, after dashboard_create() and touch_init(). */
void infomenu_init(void);

/* Open the information menu. Call this from the UI task only. */
void infomenu_open(void);

#endif /* INFOMENU_H */
