#ifndef BUTTONS_ACCESSIBILITY_H
#define BUTTONS_ACCESSIBILITY_H

void buttons_accessibility_initialize(void);
void buttons_accessibility_finish(void);
void buttons_accessibility_hide(void);
void buttons_accessibility_event(const XEvent *event);
Bool buttons_accessibility_xerror(const XErrorEvent *event);
/* Snapshot publication only; never dispatches assistive requests. */
void buttons_accessibility_refresh(void);
void buttons_accessibility_service(void);
int buttons_accessibility_fd(void);
short buttons_accessibility_events(void);
int buttons_accessibility_timeout(void);

#endif
