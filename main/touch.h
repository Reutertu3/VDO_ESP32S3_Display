#ifndef TOUCH_H
#define TOUCH_H

/* Start the GT911 touch controller and its poll task on IO_TASK_CORE.
 * Then connect it to LVGL as a pointer input device.
 * Call this function after display_init(). */
void touch_init(void);

#endif /* TOUCH_H */
