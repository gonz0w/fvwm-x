#ifndef FVWMFORM_FORM_ACCESSIBILITY_UI_H
#define FVWMFORM_FORM_ACCESSIBILITY_UI_H

#include "libs/module_accessibility.h"
#include <X11/Xlib.h>

union _item;
/* These hooks run only on Form's existing UI thread. */
void form_accessibility_ui_initialize(const char *name);
void form_accessibility_ui_finish(void);
/* Revoke queued assistive actions before an unmap/withdraw request is sent. */
void form_accessibility_ui_hide(void);
void form_accessibility_ui_event(const XEvent *event);
bool form_accessibility_ui_xerror(const XErrorEvent *event);
void form_accessibility_ui_service(void);
int form_accessibility_ui_fd(void);
short form_accessibility_ui_events(void);
int form_accessibility_ui_timeout(void);
bool form_accessibility_control(union _item *item,
	enum form_accessibility_operation operation, int argument);
/* Shared native focus/watch/redraw path; this never activates a row. */
bool form_list_accessibility_selection(union _item *item,
	enum form_accessibility_operation operation, int index);

#endif
