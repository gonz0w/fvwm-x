/* -*-c-*- */
/*
 * This file  is  partly derived from   FvwmForm.c, this is  the original
 * copyright:
 *
 * FvwmForm is original work of Thomas Zuwei Feng.
 *
 * Copyright Feb 1995, Thomas Zuwei Feng.  No guarantees or warantees are
 * provided or implied in any way whatsoever.  Use this program at your own
 * risk.  Permission to use, modify, and redistribute this program is hereby
 * given, provided that this copyright is kept intact.
 *
 * And the same goes for me, Dan Espen, March 10, 1999.
 */

/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see: <http://www.gnu.org/licenses/>
 */

/*  Modification History */

/*  Changed on 03/19/99 by DanEspen (dje): */
/*  - paste tab as space if there is one input field. */

/*  Changed on 03/10/99 by DanEspen (dje): */
/*  - Make button 2 paste work. */

/*  Changed on 02/27/99 by DanEspen (dje): */
/*  - Add logic to allow international characters, bug id 179 */
/*  - Split into separate file. */

#include "config.h"
#include "libs/fvwmlib.h"
#include "libs/Colorset.h"
#include "libs/FEvent.h"
#include "libs/FProperty.h"
#include "libs/fvwmsignal.h"
#include "libs/log.h"
#include "libs/Module.h"

#include <stdio.h>
#include <ctype.h>
#if defined(HAVE_CODESET) && HAVE_CODESET
#include <langinfo.h>
#endif

#include "FvwmForm.h"
#include "form_graphics_eval.h"
#include "file_transfer_form.h"
#include "form_input.h"
#include "form_accessibility_ui.h"
#include "libs/flocale_font_types.h"
#include "libs/font_text.h"
#include "libs/text_grapheme.h"
/* The frame owns one context; pending composition belongs to one input field.
 * The fixed commit bound also limits work performed by one X key event. */
#define FORM_INPUT_COMMIT_MAX 4096
static XIM form_input_method;
static XIC form_input_context;
static Item *form_input_context_owner;
static Bool form_input_context_focused;
static Bool form_input_context_local;
static Bool form_input_context_used;
static Bool form_input_context_mapped;

static void form_input_method_destroyed(XIM input_method, XPointer client,
	XPointer call)
{
	/* Xlib retires its contexts with the input method. Later events use the
	 * legacy lookup until this Form exits. */
	(void)input_method;
	(void)client;
	(void)call;
	form_input_context = NULL;
	form_input_method = NULL;
	form_input_context_owner = NULL;
	form_input_context_focused = False;
	form_input_context_local = False;
	form_input_context_used = False;
	form_input_context_mapped = False;
}

void form_input_method_reset(void)
{
	char *pending;

	if (form_input_context == NULL)
		return;
	/* No event has been offered before startup or since the earlier reset.
	 * In particular startup must not wait on focus/transport negotiation. */
	if (form_input_context_used)
	{
		form_input_context_used = False;
		pending = Xutf8ResetIC(form_input_context);
		if (pending != NULL)
			XFree(pending);
	}
	form_input_context_owner = CF.cur_input;
}

static void form_input_method_unfocus(void)
{
	form_input_method_reset();
	if (form_input_context != NULL && form_input_context_focused)
	{
		form_input_context_focused = False;
		XUnsetICFocus(form_input_context);
	}
}

/* Release input ownership before our unmap request changes server focus.
 * Later pointer-focus notifications cannot reactivate a withdrawn frame. */
void form_input_method_withdraw(void)
{
	CF.keyboard_focus = False;
	form_input_context_mapped = False;
	form_input_method_unfocus();
}

/* The caller has cancelled the old field before changing CF.cur_input.
 * Publish the new logical owner before any protocol/commit event is filtered. */
void form_input_method_rebind(void)
{
	form_input_context_owner = CF.cur_input;
	/* Restart also chooses its first native owner directly. Keep a first
	 * Choice outside text composition, without a second synchronous reset. */
	if (CF.cur_choice != NULL && form_input_context != NULL &&
	    form_input_context_focused)
	{
		form_input_context_focused = False;
		XUnsetICFocus(form_input_context);
	}
	else if (CF.cur_input != NULL && form_input_context != NULL &&
	    form_input_context_mapped && CF.keyboard_focus &&
	    !form_input_context_focused)
	{
		XSetICFocus(form_input_context);
		form_input_context_focused = True;
	}
}

static void form_input_method_close(void)
{
	if (form_input_context != NULL)
	{
		/* Context destruction discards composition; do not synchronously
		 * reset while protocol events can still await filtering. */
		if (form_input_context_focused)
			XUnsetICFocus(form_input_context);
		XDestroyIC(form_input_context);
		form_input_context = NULL;
	}
	if (form_input_method != NULL)
	{
		XCloseIM(form_input_method);
		form_input_method = NULL;
	}
	form_input_context_owner = NULL;
	form_input_context_focused = False;
	form_input_context_local = False;
	form_input_context_used = False;
	form_input_context_mapped = False;
}

long form_input_method_initialize(void)
{
	static XIMCallback destroyed = {NULL, form_input_method_destroyed};
	XIMStyles *styles = NULL;
	XIMStyle supported = XIMPreeditNothing | XIMStatusNothing;
	long filter = 0;
	Bool found = False;
#if defined(HAVE_CODESET) && HAVE_CODESET
	const char *codeset = nl_langinfo(CODESET);

	if (codeset == NULL || (strcasecmp(codeset, "UTF-8") != 0 &&
	    strcasecmp(codeset, "UTF8") != 0))
		return 0;
#else
	return 0;
#endif
	if (CF.first_input == NULL || !XSupportsLocale())
		return 0;
	form_input_method = XOpenIM(dpy, NULL, NULL, NULL);
	if (form_input_method == NULL)
		return 0;
	form_input_context_local = form_input_local_compose(
		XSetLocaleModifiers(NULL));
	if (XSetIMValues(form_input_method, XNDestroyCallback, &destroyed,
	    NULL) != NULL)
	{
		form_input_method_close();
		return 0;
	}
	if (XGetIMValues(form_input_method, XNQueryInputStyle, &styles,
	    NULL) == NULL && styles != NULL)
	{
		for (unsigned short i = 0; i < styles->count_styles; i++)
			if (styles->supported_styles[i] == supported)
				found = True;
	}
	if (styles != NULL)
		XFree(styles);
	if (found)
		form_input_context = XCreateIC(form_input_method,
			XNInputStyle, supported, XNClientWindow, CF.frame,
			XNFocusWindow, CF.frame, NULL);
	if (form_input_context == NULL || XGetICValues(form_input_context,
	    XNFilterEvents, &filter, NULL) != NULL ||
	    atexit(form_input_method_close) != 0)
	{
		form_input_method_close();
		return 0;
	}
	/* Acquire focus only after the frame is mapped and receives FocusIn. */
	form_input_context_focused = False;
	form_input_context_mapped = False;
	form_input_context_owner = CF.cur_input;
	return filter;
}

/* External/unknown methods own filtering before any synchronous reset, including
 * the acknowledgement of forwarded keys. Explicit local Compose retains its
 * first-key cancel-and-act policy for navigation and configured shortcuts. */
static Bool form_input_method_event(XEvent *event)
{
	/* Preserve lifecycle reset/focus ordering and service provider protocol
	 * messages. Choices do not own text composition: their native activation
	 * keys must not be offered to the input method. */
	if (CF.cur_choice != NULL &&
	    (event->type == KeyPress || event->type == KeyRelease))
		return False;
	Bool filtered_first = !form_input_context_local &&
		(event->type == KeyPress || event->type == KeyRelease ||
		 event->type == ClientMessage);

	if (event->xany.window == CF.frame && event->type == MapNotify)
		form_input_context_mapped = True;
	if (form_input_context == NULL)
		return False;
	if (filtered_first)
	{
		form_input_context_used = True;
		if (XFilterEvent(event, None))
			return True;
		/* Provider loss can retire the context from inside filtering. */
		if (form_input_context == NULL)
			return False;
	}
	if (form_input_context_owner != CF.cur_input)
		form_input_method_reset();
	if (event->type == ButtonPress)
		form_input_method_reset();
	if (event->xany.window == CF.frame)
	{
		if (event->type == UnmapNotify || event->type == DestroyNotify)
			form_input_method_withdraw();
		else if (event->type == FocusOut)
			form_input_method_unfocus();
		else if (event->type == FocusIn && form_input_context_mapped &&
		    CF.cur_choice == NULL && !form_input_context_focused)
		{
			XSetICFocus(form_input_context);
			form_input_context_focused = True;
		}
		else if (event->type == KeyPress)
		{
			KeySym key = XLookupKeysym(&event->xkey, 0);

			if ((event->xkey.state & (ControlMask | Mod1Mask)) ||
			    key == XK_Tab || key == XK_ISO_Left_Tab ||
			    key == XK_Return || key == XK_KP_Enter ||
			    key == XK_Escape || key == XK_BackSpace ||
			    key == XK_Delete || key == XK_Begin ||
			    key == XK_End || key == XK_Page_Up ||
			    key == XK_Page_Down ||
			    (key >= XK_Home && key <= XK_Down) ||
			    (key >= XK_F1 && key <= XK_F35))
				form_input_method_reset();
		}
	}
	if (filtered_first)
		return False;
	form_input_context_used = True;
	return XFilterEvent(event, None);
}

static int form_input_key(XKeyEvent *event, unsigned char *text,
	int capacity, KeySym *key)
{
	Status status = XLookupNone;
	int bytes;

	*key = NoSymbol;
	if (form_input_context == NULL || CF.cur_choice != NULL)
		return XLookupString(event, (char *)text, capacity, key, NULL);
	bytes = Xutf8LookupString(form_input_context, event, (char *)text,
		capacity, key, &status);
	switch (status)
	{
	case XBufferOverflow:
		fvwm_debug(__func__, "Input-method commit exceeds the byte limit");
		form_input_method_reset();
		return -1;
	case XLookupNone:
		return -1;
	case XLookupKeySym:
		return 0;
	case XLookupChars:
		*key = NoSymbol;
		break;
	case XLookupBoth:
		break;
	default:
		return -1;
	}
	if (bytes < 0 || bytes > capacity)
		return -1;
	for (int offset = 0; offset < bytes;)
	{
		uint32_t scalar;
		size_t count = font_text_utf8(text + offset, bytes - offset,
			&scalar);

		if ((count == 1 && scalar == 0xfffd) || scalar == 0 ||
		    (bytes > 1 && (scalar < 0x20 ||
		     (scalar >= 0x7f && scalar <= 0x9f))))
		{
			fvwm_debug(__func__, "Ignoring invalid input-method commit");
			return -1;
		}
		offset += count;
	}
	return bytes;
}

/* Coalesce adjacent events without searching an arbitrarily large X queue. */
static Bool form_take_next_event(Window window, int type, XEvent *event)
{
  XEvent next;

  if (!FEventsQueued(dpy, QueuedAlready))
    return False;
  FPeekEvent(dpy, &next);
  if (next.type != type || next.xany.window != window)
    return False;
  FNextEvent(dpy, event);
  return True;
}

static Bool form_x_batch_available(unsigned int serviced,
    const struct timespec *started)
{
  struct timespec now;

  if (isTerminated || serviced >= FORM_X_EVENT_BUDGET)
    return False;
  if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
    fvwm_debug(__func__, "Unable to read X service clock");
    fvwmSetTerminate(0);
    return False;
  }
  return form_x_service_available(serviced, started, &now);
}

static void process_regular_char_input(unsigned char *buf, int num, size_t size);
static int process_tabtypes(unsigned char * buf);
static void process_history(int direction);
static void process_paste_request (XEvent *event, Item *item);
static void ToggleChoice (Item *item);
static void ResizeFrame (void);

/* Runtime press ownership is independent of cur_button, the parse cursor. */
static Item *form_armed_button;
static unsigned int form_armed_button_number;

void
form_button_cancel(Bool retiring)
{
	Item *item = form_armed_button;

	form_armed_button = NULL;
	form_armed_button_number = 0;
	if (item == NULL)
		return;
	if (!retiring)
	{
		RedrawItem(item, 0, NULL);
		if (CF.grab_server && CF.server_grabbed)
		{
			/* Keep the modal Form's existing pointer/focus behavior. */
			XGrabPointer(dpy, CF.frame, True, 0, GrabModeAsync,
				GrabModeAsync, None, None, CurrentTime);
		}
		else
			XUngrabPointer(dpy, CurrentTime);
	}
	else
	{
		/* The frame is already unmapped or destroyed: no window access. */
		XUngrabPointer(dpy, CurrentTime);
	}
	XFlush(dpy);
}

/* Keyboard activations use the same first-defined button and command path. */
static Bool form_activate_button_key(int keypress)
{
	for (Item *item = root_item_ptr; item != NULL; item = item->header.next)
	{
		if (item->type == I_BUTTON && item->button.keypress == keypress)
		{
			RedrawItem(item, 1, NULL);
			usleep(MICRO_S_FOR_10MS);
			RedrawItem(item, 0, NULL);
			DoCommand(item);
			return True;
		}
	}
	return False;
}

/* Reconcile before mutation, including destinations reached during a paste. */
static void form_sync_input_cursor(void)
{
	if (CF.cur_input != NULL)
		form_input_cursor(CF.cur_input->input.n,
			CF.cur_input->input.n, &CF.rel_cursor,
			&CF.cur_input->input.left, &CF.abs_cursor);
}

/* Assistive carets remain scalar offsets. Native movement leaves an interior
 * offset at its enclosing boundary; either deletion removes the whole cluster. */
static void form_grapheme_move(bool forward)
{
	text_grapheme_positions positions;

	if (text_grapheme_locate(CF.cur_input->input.value,
		CF.cur_input->input.size, CF.rel_cursor, &positions) !=
		TEXT_GRAPHEME_OK)
	{
		fvwm_debug(__func__, "Cannot segment current UTF-8 input");
		return;
	}
	CF.rel_cursor = (int)(forward ? positions.next.scalar :
		positions.previous.scalar);
}

static void form_grapheme_delete(bool backward)
{
	text_grapheme_positions positions;
	text_grapheme_point first, last;
	Item *item = CF.cur_input;

	if (text_grapheme_locate(item->input.value, item->input.size,
		CF.rel_cursor, &positions) != TEXT_GRAPHEME_OK)
	{
		fvwm_debug(__func__, "Cannot segment current UTF-8 input");
		return;
	}
	if (positions.floor.scalar != positions.ceiling.scalar)
	{
		first = positions.floor;
		last = positions.ceiling;
	}
	else
	{
		first = backward ? positions.previous : positions.floor;
		last = backward ? positions.ceiling : positions.next;
	}
	memmove(item->input.value + first.byte, item->input.value + last.byte,
		(size_t)item->input.size - last.byte + 1);
	item->input.size -= (int)(last.byte - first.byte);
	item->input.n -= (int)(last.scalar - first.scalar);
	CF.rel_cursor = (int)first.scalar;
	/* Removing a separator can join its neighbors, e.g. two regional
	 * indicators. Native editing must leave the caret outside that result. */
	if (text_grapheme_locate(item->input.value, item->input.size,
		CF.rel_cursor, &positions) == TEXT_GRAPHEME_OK)
		CF.rel_cursor = (int)positions.ceiling.scalar;
}

/* One logical owner keeps native and assistive focus transitions identical.
 * Startup-owned Items remain alive until process teardown; no XID is retained. */
static bool form_focus_control_with_reset(Item *item, bool pointer)
{
	Item *old = CF.cur_choice != NULL ? CF.cur_choice :
		(CF.cur_list != NULL ? CF.cur_list : CF.cur_input);

	if (item == NULL || (item->type != I_INPUT && item->type != I_LIST &&
	    item->type != I_CHOICE))
		return false;
	if (!pointer)
		form_input_method_reset();
	CF.cur_input = item->type == I_INPUT ? item : NULL;
	CF.cur_list = item->type == I_LIST ? item : NULL;
	CF.cur_choice = item->type == I_CHOICE ? item : NULL;
	form_input_method_rebind();
	CF.rel_cursor = CF.abs_cursor = 0;
	if (CF.cur_input != NULL && !pointer)
		CF.cur_input->input.left = 0;
	/* A pointer hit must use the already painted input viewport. Redrawing
	 * that target here would reflow it around the temporary cursor zero. */
	if (!pointer || item->type != I_INPUT || old != item)
		RedrawItem(old, 1, NULL);
	if (!pointer || item->type != I_INPUT)
		RedrawItem(item, 0, NULL);
	return true;
}

bool form_focus_control(Item *item)
{
	return form_focus_control_with_reset(item, false);
}

static void form_focus_input(Item *item)
{
	(void)form_focus_control(item);
}

/* read an X event */
void ReadXServer (void)
{
  static XEvent event;
  int keypress, cn, ln;
  Item *item;
  KeySym ks;
  char *sp, *dp;
  static unsigned char buf[FORM_INPUT_COMMIT_MAX + 1];         /* unsigned for international */
  static int n;
  unsigned int serviced = 0;
  struct timespec started;

  if (clock_gettime(CLOCK_MONOTONIC, &started) < 0) {
    fvwm_debug(__func__, "Unable to start X service clock");
    fvwmSetTerminate(0);
    return;
  }
  while (form_x_batch_available(serviced, &started) &&
      FEventsQueued(dpy, QueuedAfterReading)) {
    FNextEvent(dpy, &event);
    serviced++;
    form_accessibility_ui_event(&event);
    if (event.xany.window == CF.frame) {
      if (event.type == FocusIn || event.type == FocusOut) {
        CF.keyboard_focus = event.type == FocusIn;
        RedrawItem(CF.cur_choice, 0, NULL);
      } else if (event.type == UnmapNotify || event.type == DestroyNotify) {
        CF.keyboard_focus = False;
        if (event.type == DestroyNotify)
          CF.cur_choice = NULL;
      }
    }
    if (form_input_method_event(&event))
      continue;
    form_eval_event(&event);
    if (event.xany.window == CF.frame &&
        (event.type == UnmapNotify || event.type == DestroyNotify))
      form_button_cancel(True);
    if (form_transfer_event(&event))
      continue;
    if (event.xany.window == CF.frame) {
      switch (event.type) {
      case ClientMessage:
      {
	      if(event.xclient.format == 32 &&
		 event.xclient.data.l[0] == wm_del_win)
	      {
		      /* Only an accepted window close runs this literal hook. */
		      if (CF.close_command != NULL)
			      SendText(Channel, CF.close_command, ref);
		      exit(0);
	      }
      }
      break;
      case ConfigureNotify:             /* has window be reconfigured */
      {
	      XEvent tmpe;

	      fev_sanitise_configure_notify(&event.xconfigure);
      while (form_x_batch_available(serviced, &started) &&
          form_take_next_event(CF.frame, ConfigureNotify, &tmpe))
	      {
		      serviced++;
		      fev_sanitise_configure_notify(&tmpe.xconfigure);
		      if (CF.viewport != NULL)
		      {
			      event.xconfigure.width = tmpe.xconfigure.width;
			      event.xconfigure.height = tmpe.xconfigure.height;
		      }
		      if (!tmpe.xconfigure.send_event)
			      continue;
		      event.xconfigure.x = tmpe.xconfigure.x;
		      event.xconfigure.y = tmpe.xconfigure.y;
		      event.xconfigure.send_event = True;
	      }
	      if (CF.max_width != event.xconfigure.width ||
		  CF.total_height != event.xconfigure.height)
	      {
		      /* adjust yourself... do noting */
		      CF.max_width = event.xconfigure.width;
		      CF.total_height = event.xconfigure.height;
		      form_scale_retry();
		      if (!form_scale_holds_view())
			      form_viewport_resize(event.xconfigure.width,
				      event.xconfigure.height);
		      ResizeFrame();
		      UpdateRootTransapency(False, True);
		      if (!CSET_IS_TRANSPARENT(colorset))
		      {
			  RedrawFrame(NULL);
		      }
	      }
	      else
	      {
		      form_scale_retry();
		      if (event.xconfigure.send_event)
			      UpdateRootTransapency(False, True);
	      }
      }
      break;
#if 0
      case SelectionClear:
	 selection_clear ();
	break;
      case SelectionNotify:
	selection_paste ();
	break;
      case SelectionRequest:
	 selection_send ();
	break;
#endif
      case Expose:
      {
	      int ex = event.xexpose.x;
	      int ey = event.xexpose.y;
	      int ex2 = event.xexpose.x + event.xexpose.width;
	      int ey2 = event.xexpose.y + event.xexpose.height;
	      while (form_x_batch_available(serviced, &started) &&
	          form_take_next_event(CF.frame, Expose, &event))
	      {
		      serviced++;
		      ex = min(ex, event.xexpose.x);
		      ey = min(ey, event.xexpose.y);
		      ex2 = max(ex2, event.xexpose.x + event.xexpose.width);
		      ey2 = max(ey2 , event.xexpose.y + event.xexpose.height);
	      }
	      event.xexpose.x = ex;
	      event.xexpose.y = ey;
	      event.xexpose.width = ex2 - ex;
	      event.xexpose.height = ey2 - ey;
	      RedrawFrame(&event);
	      if (CF.grab_server && !CF.server_grabbed)
	      {
		      if (GrabSuccess ==
			  XGrabPointer(dpy, CF.frame, True, 0,
				       GrabModeAsync, GrabModeAsync,
				       None, None, CurrentTime))
			      CF.server_grabbed = 1;
	      }
      }
      break;
      case VisibilityNotify:
	if (CF.server_grabbed &&
	    event.xvisibility.state != VisibilityUnobscured)
	{
	  /* raise our window to the top */
	  XRaiseWindow(dpy, CF.frame);
	  XSync(dpy, 0);
	}
	break;
      case KeyPress:  /* we do text input here */
	n = form_input_key(&event.xkey, buf, sizeof(buf) - 1, &ks);
	if (n < 0)
	  break;
	/* Only configured Alt shortcuts preempt collection or input editing. */
	if ((event.xkey.state & Mod1Mask) &&
	    !(event.xkey.state & (ControlMask | Mod4Mask)))
	{
		int alt_key = form_button_alt_code(ks);

		if (alt_key >= 0 && form_activate_button_key(alt_key))
			goto no_redraw;
	}
	if (form_list_key(ks, event.xkey.state))
	  break;
	if (n >= sizeof(buf)/sizeof(char)) {
	    myfprintf((stderr, "Got too many chars:\n"));
	    n = sizeof(buf)/sizeof(char)-1;
	}
	buf[n] = '\0';
	myfprintf((stderr, "Keypress [%s]\n", buf));
	keypress = buf[0];
	if (n == 0) {  /* not a regular key, translate it into one */
	  switch (ks) {
	  case XK_Tab:
	    buf[0] = '\t';
	    break;
	  case XK_ISO_Left_Tab:
	    buf[0] = '\020';  /* reverse traversal even without text bytes */
	    break;
	  case XK_Home:
	  case XK_Begin:
	    buf[0] = '\001';  /* ^A */
	    break;
	  case XK_End:
	    buf[0] = '\005';  /* ^E */
	    break;
	  case XK_Left:
	    buf[0] = '\002';  /* ^B */
	    break;
	  case XK_Right:
	    buf[0] = '\006';  /* ^F */
	    break;
	  case XK_Up:
	    buf[0] = '\020';            /* ^P */
	    break;
	  case XK_Down:
	    buf[0] = '\016';  /* ^N */
	    break;
	  default:
	    if (ks >= XK_F1 && ks <= XK_F35) {
	      buf[0] = '\0';
	      keypress = 257 + ks - XK_F1;
	    } else
	      goto no_redraw;  /* no action for this event */
	  }
	}
	switch (ks) {                   /* regular key, may need adjustment */
	case XK_Tab:
	  if (event.xkey.state & ShiftMask) { /* shifted key */
	    buf[0] = '\020';          /* chg shift tab to ^P */
	  }
	  break;
	case XK_ISO_Left_Tab:
	  buf[0] = '\020';
	  break;
	case '>':
	  if (CF.cur_input && (event.xkey.state & Mod1Mask)) { /* Meta > */
	    process_history(1);
	    goto redraw_newcursor;
	  }
	  break;
	case '<':
	  if (CF.cur_input && (event.xkey.state & Mod1Mask)) { /* Meta < */
	    process_history(-1);
	    goto redraw_newcursor;
	  }
	  break;
	}
	if (CF.cur_choice != NULL) {
	  /* Existing configured button keys keep their first-defined authority. */
	  if (form_activate_button_key(keypress))
	    goto no_redraw;
	  if (ks == XK_space && !(event.xkey.state &
	      (ControlMask | Mod1Mask | Mod4Mask)))
	    ToggleChoice(CF.cur_choice);
	  goto no_redraw;
	}
	if (!CF.cur_input) {  /* no text input fields */
	  if (form_activate_button_key(keypress))
	    goto no_redraw;
	  break;
	} else if (CF.cur_input == CF.cur_input->input.next_input) {
	  /* 1 ip field */
	  switch (buf[0]) {
	  case '\020':                  /* ^P previous field */
	    process_history(-1);
	    goto redraw_newcursor;
	    break;
	  case '\016':                  /* ^N  next field */
	    process_history(1);
	    goto redraw_newcursor;
	    break;
	  } /* end switch */
	} /* end one input field */
	form_sync_input_cursor();
	switch (buf[0]) {
	case '\001':  /* ^A */
	  CF.rel_cursor = 0;
	  CF.abs_cursor = 0;
	  CF.cur_input->input.left = 0;
	  goto redraw_newcursor;
	  break;
	case '\005':  /* ^E */
	  CF.rel_cursor = CF.cur_input->input.n;
	  goto redraw_newcursor;
	  break;
	case '\002':  /* ^B */
	  if (form_input_graphemes()) {
	    form_grapheme_move(false);
	    goto redraw_newcursor;
	  }
	  if (CF.rel_cursor > 0)
	    CF.rel_cursor--;
	  goto redraw_newcursor;
	  break;
	case '\006':  /* ^F */
	  if (form_input_graphemes()) {
	    form_grapheme_move(true);
	    goto redraw_newcursor;
	  }
	  if (CF.rel_cursor < CF.cur_input->input.n)
	    CF.rel_cursor++;
	  goto redraw_newcursor;
	  break;
	case '\010':  /* ^H */
	  if (CF.cur_input->input.read_only)
	    goto no_redraw;
	  if (form_input_graphemes()) {
	    form_grapheme_delete(true);
	    goto redraw_newcursor;
	  }
	  if (CF.rel_cursor > 0) {
	    cn = CF.rel_cursor - 1;
	    dp = find_nth_UTF8_char(CF.cur_input->input.value, NULL, &cn, NULL);
	    cn = 1;
	    sp = find_nth_UTF8_char(dp, NULL, &cn, NULL);
	    CF.cur_input->input.size -= (int)(sp - dp);
	    for (; *dp = *sp, *sp != '\0'; dp++, sp++);
	    CF.cur_input->input.n--;
	    CF.rel_cursor--;
	  }
	  goto redraw_newcursor;
	  break;
	case '\177':  /* DEL */
	case '\004':  /* ^D */
	  if (CF.cur_input->input.read_only)
	    goto no_redraw;
	  if (form_input_graphemes()) {
	    form_grapheme_delete(false);
	    goto redraw_newcursor;
	  }
	  if (CF.rel_cursor < CF.cur_input->input.n) {
	    cn = CF.rel_cursor;
	    dp = find_nth_UTF8_char(CF.cur_input->input.value, NULL, &cn, NULL);
	    cn = 1;
	    sp = find_nth_UTF8_char(dp, NULL, &cn, NULL);
	    CF.cur_input->input.size -= (int)(sp - dp);
	    for (; *dp = *sp, *sp != '\0'; dp++, sp++);
	    CF.cur_input->input.n--;
	    goto redraw_newcursor;
	  }
	  break;
	case '\013':  /* ^K */
	  if (CF.cur_input->input.read_only)
	    goto no_redraw;
	  if (CF.rel_cursor >= CF.cur_input->input.n)
	    goto redraw_newcursor;
	  if (form_input_graphemes()) {
	    text_grapheme_positions positions;
	    if (text_grapheme_locate(CF.cur_input->input.value,
	        CF.cur_input->input.size, CF.rel_cursor, &positions) !=
	        TEXT_GRAPHEME_OK)
	      goto no_redraw;
	    CF.rel_cursor = (int)positions.floor.scalar;
	  }
	  cn = CF.rel_cursor;
	  dp = find_nth_UTF8_char(CF.cur_input->input.value, NULL, &cn, NULL);
	  *dp = '\0';
	  CF.cur_input->input.n = cn;
	  CF.cur_input->input.size = (int)(dp - CF.cur_input->input.value);
	  goto redraw_newcursor;
	case '\025':  /* ^U */
	  if (CF.cur_input->input.read_only)
	    goto no_redraw;
	  CF.cur_input->input.value[0] = '\0';
	  CF.cur_input->input.size = 0;
	  CF.cur_input->input.n = CF.cur_input->input.left = 0;
	  CF.rel_cursor = CF.abs_cursor = 0;
	  goto redraw_newcursor;
	case '\020':                    /* ^P previous field */
	  form_focus_input(CF.cur_input->input.prev_input);
	  goto redraw;
	  break;
	case '\t':
	case '\n':
	case '\015':
	case '\016':  /* LINEFEED, TAB, RETURN, ^N, jump to the next field */
	  switch (process_tabtypes(&buf[0])) {
	    case 0: goto no_redraw;break;
	    case 1: goto redraw;break;
	  }
	  break;
	default:
	  cn = -1;
	  dp = find_nth_UTF8_char((char*)&buf[0], NULL, &cn, &ln);
	  if (ln > 0 && cn >=0) {  /* valid UTF-8 chars */
	    process_regular_char_input(&buf[0], cn+1, dp - (char*)buf + ln); /* insert into input field */
	    goto redraw_newcursor;
	  }
	  /* unrecognized key press, check for buttons */
	  if (form_activate_button_key(keypress))
	    goto no_redraw;
	  break;
	}
      redraw_newcursor:
      redraw:
	form_sync_input_cursor();
	RedrawItem(CF.cur_input, 0, NULL);
      no_redraw:
	break;  /* end of case KeyPress */
      }  /* end of switch (event.type) */
      continue;
    }  /* end of if (event.xany.window == CF.frame) */
    for (item = root_item_ptr; item != 0;
	 item = item->header.next) {    /* all items */
      if (event.xany.window == item->header.win) {
	switch (event.type) {
	case Expose:
	{
		int ex = event.xexpose.x;
		int ey = event.xexpose.y;
		int ex2 = event.xexpose.x + event.xexpose.width;
		int ey2 = event.xexpose.y + event.xexpose.height;
		while (form_x_batch_available(serviced, &started) &&
		    form_take_next_event(item->header.win, Expose, &event))
		{
			serviced++;
			ex = min(ex, event.xexpose.x);
			ey = min(ey, event.xexpose.y);
			ex2 = max(ex2, event.xexpose.x + event.xexpose.width);
			ey2 = max(ey2 , event.xexpose.y + event.xexpose.height);
		}
		event.xexpose.x = ex;
		event.xexpose.y = ey;
		event.xexpose.width = ex2 - ex;
		event.xexpose.height = ey2 - ey;
		RedrawItem(item, 0, &event);
	}
	break;
	case ButtonPress:
	  if (item->type == I_LIST)
	    form_list_click(item, &event.xbutton);
	  if (item->type == I_INPUT) {
	    /* ButtonPress cancelled composition before IM filtering. */
	    (void)form_focus_control_with_reset(item, true);
	    form_input_click(item, event.xbutton.x);
	    form_sync_input_cursor();
	    if (event.xbutton.button == Button2) { /* if paste request */
	      process_paste_request (&event, item);
	    }
	    RedrawItem(CF.cur_input, 0, NULL);
	  }
	  if (item->type == I_CHOICE) {
	    (void)form_focus_control_with_reset(item, true);
	    ToggleChoice(item);
	  }
	  if (item->type == I_BUTTON) {
	    if (!CF.activate_on_press && form_armed_button != NULL)
	      break;
	    RedrawItem(item, 1, NULL);    /* push button in */
	    if (CF.activate_on_press) {
	      usleep(MICRO_S_FOR_10MS);   /* make sure its visible */
	      RedrawItem(item, 0, NULL);  /* pop button out */
	      DoCommand(item);            /* execute the button command */
	    } else {
	      int grab_status;

	      form_armed_button = item;
	      form_armed_button_number = event.xbutton.button;
	      grab_status = XGrabPointer(dpy, item->header.win,
			   False,         /* owner of events */
			   ButtonReleaseMask, /* events to report */
			   GrabModeAsync, /* keyboard mode */
			   GrabModeAsync, /* pointer mode */
			   None,          /* confine to */
			   /* I sort of like this, the hand points in
			      the other direction and the color is
			      reversed. I don't know what other GUIs do,
			      Java doesn't do anything, neither does anything
			      else I can find...dje */
			   CF.pointer[button_in_pointer],   /* cursor */
			   CurrentTime);
	      if (grab_status != GrabSuccess) {
		form_armed_button = NULL;
		form_armed_button_number = 0;
		RedrawItem(item, 0, NULL);
	      }
	    } /* end activate on press */
	  }
	  break;
	case ButtonRelease:
	  if (item->type == I_BUTTON && !CF.activate_on_press &&
	      item == form_armed_button &&
	      event.xbutton.button == form_armed_button_number) {
	    Bool inside = event.xbutton.x >= 0 &&
	      event.xbutton.x < item->header.size_x &&
	      event.xbutton.y >= 0 &&
	      event.xbutton.y < item->header.size_y;

	    form_button_cancel(False);
	    if (inside)
	      DoCommand(item);
	  }
	  break;
	}
      }
    }  /* end of for (i = 0) */
  }  /* while loop */
}

/* Each input field has a history, depending on the passed
   direction, get the desired history item into the input field.
   After "Restart" the yank point is one entry beyond the last
   inserted item.
   Normal yanks, going backward, go down the array decrementing
   yank count before extracting.
   Forward yanks increment before extracting. */
static void process_history(int direction) {
  int count;
  if (!CF.cur_input                     /* no input fields */
      || CF.cur_input->input.read_only
      || !CF.cur_input->input.value_history_ptr) { /* or no history */
    return;                             /* bail out */
  }
  if (!form_history_position(CF.cur_input->input.value_history_ptr, VH_SIZE,
      CF.cur_input->input.value_history_yankat, direction, &count)) {
    return;
  }
  if (!form_set_input_value(CF.cur_input,
      CF.cur_input->input.value_history_ptr[count])) {
    return;
  }
  CF.cur_input->input.value_history_yankat = count; /* new yank point */
  CF.rel_cursor = 0;
  CF.abs_cursor = 0;
  CF.cur_input->input.left = 0;
  return;
}

/* Note that tab, return, linefeed, ^n, all do the same thing
   except when it comes to matching a command button hotkey.

   Return 1 to redraw, 0 for no redraw */
static int process_tabtypes(unsigned char * buf) {
  Item *item;
  /* Note: the input field ring used with ^P above
	     could probably make this a lot simpler. dje 12/20/98 */
	  /* Code tracks cursor. */
  item = root_item_ptr;         /* init item ptr */
  if (CF.cur_input != 0) {          /* if in text */
    item = CF.cur_input->header.next; /* move to next item */
  }
  for ( ; item != 0;
	item = item->header.next) {/* find next input item */
    if (item->type == I_INPUT) {
      form_focus_input(item);
      return (1);                       /* cause redraw */
    }
  }
  /* end of all text input fields, check for buttons */
  if (form_activate_button_key(buf[0]))
    return (0);                         /* cause no_redraw */
  /* goto the first text input field */
  for (item = root_item_ptr; item != 0;
       item = item->header.next) {/* all items */
    if (item->type == I_INPUT) {
      form_focus_input(item);
      return (1);                       /* goto redraw */
    }
  }
  return (-1);
}

static void process_regular_char_input(unsigned char *buf, int num, size_t len) {
  char *sp, *dp, *ep;
  int n, capacity, bytes, characters, insertion_cursor;
  /* Recheck the current destination, including fields reached during paste. */
  if (CF.cur_input == NULL || CF.cur_input->input.read_only)
    return;
  form_sync_input_cursor();
  insertion_cursor = CF.rel_cursor;
  if (form_input_graphemes()) {
    text_grapheme_positions positions;
    if (text_grapheme_locate(CF.cur_input->input.value,
        CF.cur_input->input.size, insertion_cursor, &positions) !=
        TEXT_GRAPHEME_OK) {
      fvwm_debug(__func__, "Cannot segment current UTF-8 input");
      return;
    }
    /* A native insertion after an assistive interior caret follows the whole
     * enclosing cluster. It never inserts between that cluster's scalars. */
    insertion_cursor = (int)positions.ceiling.scalar;
  }
  /* size is the space actually used
     buf is the size of the buffer in bytes
     width is the size of the field on the screen */
  if (!form_input_growth(CF.cur_input->input.buf, CF.cur_input->input.size,
      CF.cur_input->input.n, len, num, &capacity, &bytes, &characters)) {
    fvwm_debug(__func__, "Input insertion is not representable");
    return;
  }
  if (capacity != CF.cur_input->input.buf) {
    CF.cur_input->input.value =
      fxrealloc(CF.cur_input->input.value, capacity,
		      sizeof(char));
    CF.cur_input->input.buf = capacity;
  }
  CF.cur_input->input.size = bytes;
  CF.cur_input->input.n = characters;
  dp = CF.cur_input->input.value + CF.cur_input->input.size;
  sp = dp - len; n = insertion_cursor;
  ep = find_nth_UTF8_char(CF.cur_input->input.value, NULL, &n, NULL);
  for (; *dp = *sp, sp != ep; sp--, dp--);
  sp = (char*) buf + len - 1; dp--;
  for (; *dp = *sp, dp != ep; sp--, dp--);
  CF.rel_cursor = insertion_cursor + num;
  if (form_input_graphemes()) {
    text_grapheme_positions positions;
    /* Insertion can join adjacent clusters. Land beyond the complete result. */
    if (text_grapheme_locate(CF.cur_input->input.value,
        CF.cur_input->input.size, CF.rel_cursor, &positions) ==
        TEXT_GRAPHEME_OK)
      CF.rel_cursor = (int)positions.ceiling.scalar;
  }
  form_sync_input_cursor();
}
/* Read one complete bounded cut buffer before changing any input fields. */
static void process_paste_request (XEvent *event, Item *item) {
  unsigned char *data = NULL;
  size_t bytes = 0;
  FPropertyLimits limits = {0, FPROPERTY_TEXT_MAX_BYTES, 8};
  char *c;
  int num, len;

  if (item->input.read_only)
    return;
  FPropertyResult result = FPropertyRead(dpy, DefaultRootWindow(dpy),
      XA_CUT_BUFFER0, XA_STRING, limits, &data, &bytes);
  if (result != FPROPERTY_OK) {
    if (result != FPROPERTY_MISSING)
      fvwm_debug(__func__, "Ignoring invalid cut-buffer text");
    return;
  }
  c = (char*)data;
  while (num = 0, c = find_nth_UTF8_char(c, (char*)data + bytes, &num, &len), len > 0) {
    /* each multibyte character */
    switch (c[0]) {
    case '\t':                        /* TAB */
	if (CF.cur_input == CF.cur_input->input.next_input) { /* 1 ip field */
	  process_regular_char_input((unsigned char *)" ", 1, 1); /* paste space */
	} else {
	  process_tabtypes((unsigned char *)c);          /* jump to the next field */
	}
	break;
    case '\015':                      /* RETURN */
    case '\016':                      /* ^N */
	process_tabtypes((unsigned char *)c);            /* jump to the next field */
	break;
    case '\n':
	/* change \n to \r for pasting */
	process_tabtypes((unsigned char *)"\r");
	break;
    default:
	if (form_input_graphemes()) {
	  int characters;
	  size_t length = form_input_paste_prefix(c,
	      (size_t)((char *)data + bytes - c), &characters);

	  /* Keep an ordinary paste run contiguous. Snapping after each scalar
	   * would move later bytes beyond a cluster joined by an earlier one. */
	  if (length == 0)
	    goto paste_done;
	  process_regular_char_input((unsigned char *)c, characters, length);
	  c += length;
	  continue;
	}
	process_regular_char_input((unsigned char *)c, 1, len);
	break;
    } /* end switch on char type */
    c += len;
  } /* end each char */
paste_done:
  free(data);
}

static void ToggleChoice (Item *item)
{
  int i;
  Item *sel = item->choice.sel;

  if (sel->selection.key == IS_SINGLE) {
    if (!item->choice.on) {
      for (i = 0; i < sel->selection.n; i++) {
	if (sel->selection.choices[i]->choice.on) {
	  sel->selection.choices[i]->choice.on = 0;
	  RedrawItem(sel->selection.choices[i], 0, NULL);
	}
      }
      item->choice.on = 1;
      form_eval_choice_begin(item);
      RedrawItem(item, 0, NULL);
    }
  } else {  /* IS_MULTIPLE */
    item->choice.on = !item->choice.on;
    form_eval_choice_begin(item);
    RedrawItem(item, 0, NULL);
  }
}

static void ResizeFrame (void) {
#if 0
  /* unfinished dje. */
  /* If you ever finish this, please make sure to check the return code of
   * XGetGeometry below. dv */
  Window root;
  XEvent dummy;
  int x, y;
  unsigned int border, depth, width, height;
  /* get anything queued */
  while (FCheckTypedWindowEvent(dpy, CF.frame, ConfigureNotify, &dummy))
    ;
  XGetGeometry(dpy, CF.frame, &root, &x, &y, &width, &height, &border, &depth);
  if (width != CF.max_width) {
    if (CF.last_error != 0) {           /* if form has message area */
      fprintf(stderr, "Frame was %d, is %d\n",CF.max_width,width);
      /* RedrawText sets x = item->header.pos_x + TEXT_SPC;
	 MassageConfig does :
	   line->size_x += (line->n + 1) * ITEM_HSPC; =(10)=
	   if (line->size_x > CF.max_width)
	     CF.max_width = line->size_x;
	   (70 + 1) * 10 = 700??
      */
      int delta;
      int curr_x;
      delta = width - CF.max_width;     /* new width - curr width */
      curr_x = CF.last_error->header.pos_x + TEXT_SPC;
      curr_end = curr_x + CF.last_error->size_x;

    }
  }
#endif
}

/* Assistive actions resolve a current startup-owned item on the UI thread and
 * use the same mutation/command path as native input. No synthetic X events. */
bool form_accessibility_control(Item *item,
	enum form_accessibility_operation operation, int argument)
{
	if (item == NULL)
		return false;
	if (item->type == I_LIST && (operation == FORM_A11Y_SELECT ||
	    operation == FORM_A11Y_DESELECT || operation == FORM_A11Y_SELECT_ALL ||
	    operation == FORM_A11Y_CLEAR_SELECTION ||
	    operation == FORM_A11Y_ROW_FOCUS))
		return form_list_accessibility_selection(item, operation, argument);
	if (operation == FORM_A11Y_ACTIVATE)
	{
		if (item->type == I_BUTTON && !item->button.command_refused)
		{
			DoCommand(item);
			return true;
		}
		if (item->type == I_CHOICE)
		{
			ToggleChoice(item);
			return true;
		}
		return false;
	}
	if (item->type != I_INPUT && item->type != I_LIST &&
	    item->type != I_CHOICE)
		return false;
	if (operation == FORM_A11Y_CARET &&
	    (item->type != I_INPUT || argument < 0 || argument > item->input.n))
		return false;
	if (operation != FORM_A11Y_FOCUS && operation != FORM_A11Y_CARET)
		return false;
	if (!form_focus_control(item))
		return false;
	if (operation == FORM_A11Y_CARET)
	{
		CF.rel_cursor = argument;
		form_sync_input_cursor();
	}
	XSetInputFocus(dpy, CF.frame, RevertToParent, CurrentTime);
	RedrawItem(item, 0, NULL);
	return true;
}
