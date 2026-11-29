/* -*-c-*- */

/* This module, and the entire NoClutter program, and the concept for
 * interfacing this module to the Window Manager, are all original work
 * by Robert Nation and Nobutaka Suzuki <nobuta-s@is.aist-nara.ac.jp>
 *
 * Copyright 1994, Robert Nation and Nobutaka Suzuki.
 * No guarantees or warantees or anything
 * are provided or implied in any way whatsoever. Use this program at your
 * own risk. Permission to use this program for any purpose is given,
 * as long as the copyright is kept intact. */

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

#include "config.h"

#include <stdio.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/wait.h>
#include "libs/ftime.h"

#include <unistd.h>
#include <ctype.h>

#include "libs/fvwm_x11.h"
#include "libs/fvwmlib.h"
#include "libs/FShape.h"
#include "libs/FEvent.h"
#include "libs/FGettext.h"
#include "libs/Module.h"
#include "libs/module_packet_reader.h"
#include "libs/module_x_service.h"
#include "libs/Colorset.h"
#include "libs/ColorUtils.h"
#include "libs/PictureUtils.h"
#include "libs/fvwmsignal.h"
#include "libs/flocale_font_types.h"
#include "libs/Parse.h"
#include "libs/FRenderInit.h"
#include "libs/Graphics.h"
#include "libs/System.h"
#include "libs/Target.h"
#include "libs/XError.h"
#include "libs/log.h"
#include "libs/module_monitor.h"

#include "FvwmIdent.h"
#include "libs/monitor_types.h"
static RETSIGTYPE TerminateHandler(int);

static ModuleArgs *module;
static int fd[2];
static module_packet_reader ident_packet_reader;

static Display *dpy;                    /* which display are we talking to */
static Window Root;
static GC gc;

static FlocaleFont *Ffont;
static FlocaleWinString *FwinString;

static int screen;
static int x_fd;

static char *yes = "Yes";
static char *no = "No";
static char *mname;

/* default colorset to use, set to -1 when explicitly setting colors */
static int colorset = 0;

static char *BackColor;
static char *ForeColor;
static char *font_string = NULL;

static Pixel fore_pix;
static Pixel back_pix;
static Bool fore_pix_owned, back_pix_owned;
static Window main_win;
static Bool UsePixmapDrawing = False; /* if True draw everything in a pixmap
				       * and set the window background. Use
				       * this with Xft */
static int main_width;
static int main_height;

static EventMask mw_events =
  ExposureMask | ButtonPressMask | KeyPressMask |
  ButtonReleaseMask | KeyReleaseMask | StructureNotifyMask;

static Atom wm_del_win;

static struct target_struct target;
static int found=0;

static int ListSize=0;

static struct Item* itemlistRoot = NULL;
static int max_col1, max_col2;
static char id[15], desktop[21], swidth[12], sheight[12], borderw[21];
static char geometry[30], mymin_aspect[24], max_aspect[24], layer[21];
static char ewmh_init_state[512];

/* FIXME: default layer should be received from fvwm */
#define default_layer DEFAULT_DEFAULT_LAYER
static int minimal_layer = default_layer;
static int my_layer = default_layer;

/* List columns and drawing strings borrow the target/configuration storage.
 * Retire them before their font, colors and backing strings are replaced. */
static void ident_popup_release(void)
{
	if (main_win != None)
	{
		XDestroyWindow(dpy, main_win);
		main_win = None;
	}
	DestroyList();
	if (FwinString != NULL)
	{
		FwinString->str = NULL;
		FwinString->gc = NULL;
	}
	if (gc != NULL)
	{
		XFreeGC(dpy, gc);
		gc = NULL;
	}
	if (Ffont != NULL)
	{
		FlocaleUnloadFont(dpy, Ffont);
		Ffont = NULL;
	}
	if (fore_pix_owned)
		PictureFreeColors(dpy, Pcmap, &fore_pix, 1, 0, True);
	if (back_pix_owned)
		PictureFreeColors(dpy, Pcmap, &back_pix, 1, 0, True);
	fore_pix_owned = back_pix_owned = False;
}

static void ident_resources_release(void)
{
	ident_popup_release();
	free(target.monitor);
	target.monitor = NULL;
	free(font_string);
	font_string = NULL;
	free(ForeColor);
	ForeColor = NULL;
	free(BackColor);
	BackColor = NULL;
	free(FwinString);
	FwinString = NULL;
	free(mname);
	mname = NULL;
}

/*
 *
 *  Procedure:
 *      main - start of module
 *
 */
int main(int argc, char **argv)
{
	char *display_name = NULL;
	char *tline;

	FlocaleInit(LC_CTYPE, "", "", "FvwmIdent");

	module = ParseModuleArgs(argc,argv,0); /* no alias */
	if (module == NULL)
	{
		fvwm_debug("FvwmIdent",
			   "FvwmIdent Version %s should only be executed"
			   " by fvwm!\n", VERSION);
		exit(1);
	}

	atexit(ident_resources_release);
	xasprintf(&mname, "*%s", module->name);
	FGettextInit("fvwm3", LOCALEDIR, module->name);
	/* Rows borrow immutable catalog strings for the module lifetime. */
	yes = (char *)_("Yes");
	no = (char *)_("No");

	{
		struct sigaction  sigact;

		sigemptyset(&sigact.sa_mask);
		sigaddset(&sigact.sa_mask, SIGPIPE);
		sigaddset(&sigact.sa_mask, SIGTERM);
		sigaddset(&sigact.sa_mask, SIGQUIT);
		sigaddset(&sigact.sa_mask, SIGINT);
		sigaddset(&sigact.sa_mask, SIGHUP);
# ifdef SA_INTERRUPT
		sigact.sa_flags = SA_INTERRUPT;
# else
		sigact.sa_flags = 0;
# endif
		sigact.sa_handler = TerminateHandler;

		sigaction(SIGPIPE, &sigact, NULL);
		sigaction(SIGTERM, &sigact, NULL);
		sigaction(SIGQUIT, &sigact, NULL);
		sigaction(SIGINT,  &sigact, NULL);
		sigaction(SIGHUP,  &sigact, NULL);
	}

	fd[0] = module->to_fvwm;
	fd[1] = module->from_fvwm;

	/* Open the Display */
	if (!(dpy = XOpenDisplay(display_name)))
	{
		fvwm_debug(module->name, "%s: can't open display %s",
			   __func__,
			   XDisplayName(display_name));
		exit (1);
	}
	x_fd = XConnectionNumber(dpy);
	screen= DefaultScreen(dpy);
	Root = RootWindow(dpy, screen);
	XSetErrorHandler(ErrorHandler);

	flib_init_graphics(dpy);
	FlocaleAllocateWinString(&FwinString);

	SetMessageMask(fd, M_CONFIGURE_WINDOW | M_WINDOW_NAME | M_ICON_NAME
		       | M_RES_CLASS | M_RES_NAME | M_END_WINDOWLIST |
		       M_CONFIG_INFO | M_END_CONFIG_INFO | M_SENDCONFIG);
	SetMessageMask(fd, MX_PROPERTY_CHANGE);
	/* scan config file for set-up parameters */
	/* Colors and fonts */

	InitGetConfigLine(fd, mname);
	GetConfigLine(fd,&tline);

	while (tline != (char *)0)
	{
		if (strlen(tline) <= 1)
		{
			GetConfigLine(fd, &tline);
			continue;
		}
		if (strncasecmp(tline, mname, module->namelen+1) == 0)
		{
			tline += (module->namelen +1);
			if (strncasecmp(tline, "Font", 4) == 0)
			{
				free(font_string);
				CopyStringWithQuotes(&font_string, &tline[4]);
			}
			else if (strncasecmp(tline, "Fore", 4) == 0)
			{
				free(ForeColor);
				CopyString(&ForeColor, &tline[4]);
				colorset = -1;
			}
			else if (strncasecmp(tline, "Back", 4) == 0)
			{
				free(BackColor);
				CopyString(&BackColor, &tline[4]);
				colorset = -1;
			}
			else if (strncasecmp(tline, "Colorset", 8) == 0)
			{
				int requested;
				if (ParseColorsetId(&tline[8], NULL, &requested) &&
				    (requested < 0 || AllocColorset(requested)))
				{
					colorset = requested;
				}
			}
			else if (strncasecmp(tline, "MinimalLayer", 12) == 0)
			{
				char *layer_str = PeekToken(&tline[12], NULL);
				if (layer_str == NULL)
				{
					minimal_layer = default_layer;
				}
				else if (sscanf(
					layer_str, "%d", &minimal_layer) != 1)
				{
					if (strncasecmp(
						layer_str, "none", 4) == 0)
					{
						minimal_layer = -1;
					}
					else
					{
						minimal_layer = default_layer;
					}
				}
			}
		}
		else if (strncasecmp(tline, "Colorset", 8) == 0)
		{
			LoadColorset(&tline[8]);
		}
		else if (strncasecmp(tline, "LoggingFD", 9) == 0) {
			int fdl = -1;
			if (!module_parse_decimal_integers(tline + 9,
			    &fdl, 1))
			{
				fvwm_debug(__func__,
				    "Refusing invalid logging descriptor");
			}
			else if (!log_adopt_inherited_fd(fdl))
			{
				fvwm_debug(__func__,
				    "Unable to adopt logging descriptor %d",
				    fdl);
			}
		}
		GetConfigLine(fd, &tline);
	}

	if(module->window == 0)
	{
		fvwmlib_get_target_window(
			dpy, screen, module->name, &(module->window), True);
	}

	/* Configuration and interactive target selection precede runtime reads. */
	if (!module_packet_reader_init(&ident_packet_reader, fd[1]))
	{
		fvwm_debug(__func__, "cannot initialize runtime packet reader");
		return 1;
	}

	/* Create a list of all windows */
	/* Request a list of all windows,
	 * wait for ConfigureWindow packets */
	SendText(fd, "Send_WindowList", 0);

	/* tell fvwm we're running */
	SendFinishedStartupNotification(fd);
	if (module->window == Root)
	{
		exit(0);
	}

	Loop(fd);
	return 0;
}

/*
 *
 * Read the entire window list from fvwm
 *
 */
static Bool ident_packet_is_valid(const FvwmPacket *packet)
{
	size_t body_size = FvwmPacketBodySize_byte(*packet);

	switch (packet->type)
	{
	case M_CONFIGURE_WINDOW:
		return body_size >= sizeof(ConfigWinPacket);
	case M_WINDOW_NAME:
	case M_ICON_NAME:
	case M_RES_CLASS:
	case M_RES_NAME:
	case M_CONFIG_INFO:
		return module_packet_body_has_text(packet->body,
		    FvwmPacketBodySize(*packet), 3);
	case MX_PROPERTY_CHANGE:
		return body_size >= 3 * sizeof(unsigned long);
	default:
		return True;
	}
}

void Loop(int *fd)
{
	while (!isTerminated)
	{
		struct pollfd ready = {fd[1], POLLIN, 0};
		FvwmPacket *packet;
		module_packet_read_status status;
		int result = fvwmPoll(&ready, 1, -1);

		if (result < 0 && errno == EINTR)
		{
			continue;
		}
		if (result < 0 || (ready.revents & (POLLERR | POLLNVAL)))
		{
			fvwm_debug(__func__, "runtime readiness failed");
			return;
		}
		if (!(ready.revents & (POLLIN | POLLHUP)))
		{
			continue;
		}
		status = module_packet_reader_read(&ident_packet_reader, &packet);
		if (status == MODULE_PACKET_READ_MORE)
		{
			continue;
		}
		if (status != MODULE_PACKET_READ_READY)
		{
			if (status == MODULE_PACKET_READ_ERROR)
			{
				fvwm_debug(__func__, "runtime packet read failed");
			}
			return;
		}
		if (!ident_packet_is_valid(packet))
		{
			fvwm_debug(__func__, "discarding incomplete packet body\n");
			continue;
		}
		process_message(packet->type, packet->body);
	}
}


/*
 *
 * Process window list messages
 *
 */
void process_message(unsigned long type,unsigned long *body)
{
	switch(type)
	{
		/* should turn off this packet but it comes after config_list
		 * so have to accept at least one */
	case M_CONFIGURE_WINDOW:
		list_configure(body);
		break;
	case M_WINDOW_NAME:
		list_window_name(body);
		break;
	case M_ICON_NAME:
		list_icon_name(body);
		break;
	case M_RES_CLASS:
		list_class(body);
		break;
	case M_RES_NAME:
		list_res_name(body);
		break;
	case M_END_WINDOWLIST:
		list_end();
		break;
	default:
		break;
	}
}

/*
 *
 *  Procedure:
 *      SIGPIPE handler - SIGPIPE means fvwm is dying
 *
 */
static RETSIGTYPE
TerminateHandler(int sig)
{
	fvwmSetTerminate(sig);
	SIGNAL_RETURN;
}

/*
 *
 * Got window configuration info - if its our window, save data
 *
 */
void list_configure(unsigned long *body)
{
	struct ConfigWinPacket  *cfgpacket = (void *) body;

	if (
		(module->window == cfgpacket->frame)||
		(module->window == cfgpacket->w) ||
		((cfgpacket->icon_w != 0)&&
		 (module->window == cfgpacket->icon_w)) ||
		((cfgpacket->icon_pixmap_w)&&
		 (module->window == cfgpacket->icon_pixmap_w)))
	{
		module->window = cfgpacket->frame;
		target.id = cfgpacket->w;

		target.monitor_id = cfgpacket->monitor_id;
		free(target.monitor);
		target.monitor = fxstrdup(
			monitor_by_output((int)target.monitor_id)->si->name);
		target.frame = cfgpacket->frame;
		target.frame_x = cfgpacket->frame_x;
		target.frame_y = cfgpacket->frame_y;
		target.frame_w = cfgpacket->frame_width;
		target.frame_h = cfgpacket->frame_height;
		target.desktop = cfgpacket->desk;
		target.layer = cfgpacket->layer;
		memcpy(&target.flags,
		       &(cfgpacket->flags), sizeof(cfgpacket->flags));
		target.title_h = cfgpacket->title_height;
		target.title_dir = GET_TITLE_DIR(cfgpacket);
		target.border_w = cfgpacket->border_width;
		target.base_w = cfgpacket->hints_base_width;
		target.base_h = cfgpacket->hints_base_height;
		target.width_inc = cfgpacket->orig_hints_width_inc;
		target.height_inc = cfgpacket->orig_hints_height_inc;
		target.gravity = cfgpacket->hints_win_gravity;
		target.ewmh_hint_layer = cfgpacket->ewmh_hint_layer;
		target.ewmh_hint_desktop = cfgpacket->ewmh_hint_desktop;
		target.ewmh_window_type = cfgpacket->ewmh_window_type;
		found = 1;

		my_layer = (int)target.layer;
		if (my_layer < minimal_layer)
		{
			my_layer = minimal_layer;
		}
	}
}

/*
 *
 * Capture  Window name info
 *
 */
void list_window_name(unsigned long *body)
{
	if (
		(module->window == (Window)body[1])||
		(module->window == (Window)body[0]))
	{
		strncpy(target.name,(char *)&body[3],255);
	}
}

/*
 *
 * Capture  Window Icon name info
 *
 */
void list_icon_name(unsigned long *body)
{
	if (
		(module->window == (Window)body[1])||
		(module->window == (Window)body[0]))
	{
		strncpy(target.icon_name,(char *)&body[3],255);
	}
}


/*
 *
 * Capture  Window class name info
 *
 */
void list_class(unsigned long *body)
{
	if (
		(module->window == (Window)body[1])||
		(module->window == (Window)body[0]))
	{
		strncpy(target.class,(char *)&body[3],255);
	}
}


/*
 *
 * Capture  Window resource info
 *
 */
void list_res_name(unsigned long *body)
{
	if ((module->window == (Window)body[1])||
	    (module->window == (Window)body[0]))
	{
		strncpy(target.res,(char *)&body[3],255);
	}
}

void list_property_change(unsigned long *body)
{
	if (body[0] == MX_PROPERTY_CHANGE_BACKGROUND && body[2] == 0 &&
	    CSET_IS_TRANSPARENT_PR(colorset))
	{
		if (UsePixmapDrawing)
		{
			PixmapDrawWindow(
				main_width, main_height);
		}
		else
		{
			UpdateBackgroundTransparency(
				dpy, main_win, main_width,
				main_height,
				GetColorset((colorset)), Pdepth,
				gc, True);
		}
	}
}

void list_config_info(unsigned long *body)
{
	char *tline, *token;

	tline = (char*)&body[3];
	tline = GetNextToken(tline, &token);
	if (StrEquals(token, "Colorset") && colorset >= 0 &&
	    LoadColorset(tline) == colorset)
	{
		if (FftSupport)
		{
			UsePixmapDrawing = True;
		}
		/* track all colorset changes & update display if necessary */
		/* ask for movement events iff transparent */
		if (CSET_IS_TRANSPARENT(colorset))
		{

			mw_events |= StructureNotifyMask;
			if (CSET_IS_TRANSPARENT_PR_PURE(colorset))
			{
				UsePixmapDrawing = False;
			}
		}
		else
		{
			mw_events &= ~(StructureNotifyMask);
		}
		if (UsePixmapDrawing)
		{
#if 0
			mw_events &= ~(ExposureMask);
#endif
		}
		else
		{
			mw_events |= ExposureMask;
		}
		XSelectInput(dpy, main_win, mw_events);
		XSetForeground(dpy, gc, GetColorset(colorset)->fg);
		if (UsePixmapDrawing)
		{
			PixmapDrawWindow(main_width, main_height);
		}
		else
		{
			SetWindowBackground(
				dpy, main_win, main_width, main_height,
				GetColorset(colorset), Pdepth, gc, True);
		}
	}
	free(token);
}

/*
 *
 * Process X Events
 *
 */
static Bool ident_x_batch_available(unsigned int serviced,
	const struct timespec *started)
{
	struct timespec now;

	if (isTerminated || serviced >= MODULE_X_EVENT_BUDGET)
	{
		return False;
	}
	if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
	{
		fvwm_debug(__func__, "Unable to read X service clock");
		fvwmSetTerminate(0);
		return False;
	}
	return module_x_service_available(serviced, started, &now);
}

/* Adjacent coalescing retains input order and never scans the whole queue. */
static Bool ident_take_next_event(Window window, int type, XEvent *event)
{
	XEvent next;

	if (!FEventsQueued(dpy, QueuedAlready))
	{
		return False;
	}
	FPeekEvent(dpy, &next);
	if (next.type != type || next.xany.window != window)
	{
		return False;
	}
	FNextEvent(dpy, event);
	return True;
}

int ProcessXEvent(int x, int y)
{
	XEvent Event,event;
	static int is_key_pressed = 0;
	static int is_button_pressed = 0;
	char buf[32];
	unsigned int serviced = 0;
	struct timespec started;

	if (clock_gettime(CLOCK_MONOTONIC, &started) < 0)
	{
		fvwm_debug(__func__, "Unable to start X service clock");
		fvwmSetTerminate(0);
		return 0;
	}
	while (ident_x_batch_available(serviced, &started) && FPending(dpy))
	{
		FNextEvent(dpy,&Event);
		serviced++;
		switch(Event.type)
		{
		case Expose:
		{
			int ex = Event.xexpose.x;
			int ey = Event.xexpose.y;
			int ex2 = ex + Event.xexpose.width;
			int ey2 = ey + Event.xexpose.height;

			while (ident_x_batch_available(serviced, &started) &&
			    ident_take_next_event(Event.xany.window, Expose, &Event))
			{
				serviced++;
				ex = min(ex, Event.xexpose.x);
				ey = min(ey, Event.xexpose.y);
				ex2 = max(
					ex2,
					Event.xexpose.x + Event.xexpose.width);
				ey2=max(ey2,
					Event.xexpose.y + Event.xexpose.height);
			}
			if (FftSupport)
			{
				XClearArea(
					dpy, main_win,
					ex, ey, ex2-ex, ey2-ey, False);
			}
			DrawItems(main_win, ex, ey, ex2-ex, ey2-ey);
			break;
		}
		case KeyPress:
			is_key_pressed = 1;
			break;
		case ButtonPress:
			is_button_pressed = Event.xbutton.button;
			break;
		case KeyRelease:
			if (is_key_pressed)
			{
				exit(0);
			}
			break;
		case ButtonRelease:
			if (is_button_pressed)
			{
				if (is_button_pressed == 2 &&
				    Event.xbutton.button == 2)
				{
					/* select a new window when
					 * button 2 is pressed */
					SetMessageMask(
						fd, M_CONFIGURE_WINDOW   |
						M_WINDOW_NAME    |
						M_ICON_NAME      |
						M_RES_CLASS      |
						M_RES_NAME       |
						M_END_WINDOWLIST |
						M_CONFIG_INFO    |
						M_END_CONFIG_INFO|
						M_SENDCONFIG);
					SendText(fd, "Send_WindowList", 0);
					ident_popup_release();
					fvwmlib_get_target_window(
						dpy, screen, module->name,
						 &(module->window), True);
					found = 0;
					return 1;
				}
				else
				{
					exit(0);
				}
			}
			break;
		case ClientMessage:
			if (Event.xclient.format==32 &&
			    Event.xclient.data.l[0]==wm_del_win)
			{
				exit(0);
			}
			break;
		case ReparentNotify:
			if (minimal_layer >= 0)
			{
				snprintf(buf, sizeof(buf), "Layer 0 %d", my_layer);
				SendText(fd, buf, main_win);
			}
			SendText(fd, "Raise", main_win);
			break;
		case ConfigureNotify:
			fev_sanitise_configure_notify(&Event.xconfigure);
                       /* this only happens with transparent windows,
			* slurp up as many events as possible before
			* redrawing to reduce flickering */
			while (ident_x_batch_available(serviced, &started) &&
			    ident_take_next_event(Event.xany.window,
				ConfigureNotify, &event))
			{
				serviced++;
				fev_sanitise_configure_notify(
					&event.xconfigure);
				if (!event.xconfigure.send_event)
					continue;
				Event.xconfigure.x = event.xconfigure.x;
				Event.xconfigure.y = event.xconfigure.y;
				Event.xconfigure.send_event = True;
			}
			/* Only refresh if moved */
			if ((Event.xconfigure.send_event ||
			     CSET_IS_TRANSPARENT_PR_PURE(colorset)) &&
			    (x != Event.xconfigure.x ||
			     y != Event.xconfigure.y))
			{
				static Bool is_initial_cn = True;
				Bool do_eat_expose = False;

				x = Event.xconfigure.x;
				y = Event.xconfigure.y;
				/* flush any expose events */
				if (UsePixmapDrawing)
				{
					PixmapDrawWindow(
						main_width, main_height);
					do_eat_expose = True;
				}
				else if (colorset == -1)
				{
					do_eat_expose = True;
				}
				else if (UpdateBackgroundTransparency(
					dpy, main_win, main_width,
					main_height,
					GetColorset((colorset)), Pdepth,
					gc, True) == True)
				{
					do_eat_expose = True;
				}
				if (do_eat_expose == True &&
				    is_initial_cn == False)
				{
					while (ident_x_batch_available(serviced, &started) &&
					    ident_take_next_event(main_win, Expose, &Event))
					{
						serviced++;
					}
				}
				is_initial_cn = False;
			}
			break;
		}
	}
	XFlush (dpy);

	return 0;
}

/*
 *
 * End of window list, open an x window and display data in it
 *
 */
void list_end(void)
{
	XSizeHints mysizehints;
	XGCValues gcv;
	unsigned long gcm;
	int lmax,height;
	int x,y;
	XSetWindowAttributes attributes;

	if(!found)
	{
		exit(0);
	}

	/* tell fvwm to only send config messages */
	SetMessageMask(fd, M_CONFIG_INFO | M_SENDCONFIG);

	if ((Ffont = FlocaleLoadFont(dpy, font_string, module->name)) == NULL)
	{
		fvwm_debug(module->name, "%s: cannot load font, exiting\n",
			   __func__);
		exit(1);
	}

	/* chose the rendering methode */
	if (FftSupport)
	{
		UsePixmapDrawing = True;
	}
	/* make window infomation list */
	MakeList();

	/* size and create the window */
	lmax = max_col1 + max_col2 + 15;

	height = ListSize * (Ffont->height);

	mysizehints.flags=
		USSize|USPosition|PWinGravity|PResizeInc|PBaseSize|PMinSize|
		PMaxSize;
	main_width = mysizehints.width = lmax + 10;
	main_height = mysizehints.height = height + 10;
	mysizehints.width_inc = 1;
	mysizehints.height_inc = 1;
	mysizehints.base_height = mysizehints.height;
	mysizehints.base_width = mysizehints.width;
	mysizehints.min_height = mysizehints.height;
	mysizehints.min_width = mysizehints.width;
	mysizehints.max_height = mysizehints.height;
	mysizehints.max_width = mysizehints.width;
	mysizehints.win_gravity = NorthWestGravity;
	{
		int sx;
		int sy;
		int sw;
		int sh;
		Window JunkW;
		int JunkC;
		unsigned int JunkM;
		fscreen_scr_arg fscr;

		FQueryPointer(
			dpy, Root, &JunkW, &JunkW, &x, &y, &JunkC, &JunkC,
			&JunkM);

		fscr.xypos.x = x;
		fscr.xypos.y = y;
		FScreenGetScrRect(&fscr, FSCREEN_XYPOS, &sx, &sy, &sw, &sh);
		if (y + height + 100 > sy + sh)
		{
			y = sy + sh - height - 10;
			mysizehints.win_gravity = SouthWestGravity;
		}
		if (x + lmax + 100 > sx + sw)
		{
			x = sx + sw - lmax - 10;
			if (mysizehints.win_gravity == SouthWestGravity)
				mysizehints.win_gravity = SouthEastGravity;
			else
				mysizehints.win_gravity = NorthEastGravity;
		}
	}

	if (Pdepth < 2)
	{
		back_pix_owned = fvwmlib_get_color("white", &back_pix);
		fore_pix_owned = fvwmlib_get_color("black", &fore_pix);
	}
	else
	{
		if (colorset < 0)
		{
			back_pix_owned = fvwmlib_get_color(
				BackColor ? BackColor : "white", &back_pix);
			fore_pix_owned = fvwmlib_get_color(
				ForeColor ? ForeColor : "black", &fore_pix);
		}
		else
		{
			back_pix = GetColorset(colorset)->bg;
			fore_pix = GetColorset(colorset)->fg;
		}
	}

	attributes.colormap = Pcmap;
	attributes.border_pixel = 0;
	attributes.background_pixel = back_pix;
	main_win = XCreateWindow(
		dpy, Root, x, y, mysizehints.width, mysizehints.height, 0,
		Pdepth, InputOutput, Pvisual, CWColormap | CWBackPixel |
		CWBorderPixel, &attributes);
	wm_del_win = XInternAtom(dpy,"WM_DELETE_WINDOW",False);
	XSetWMProtocols(dpy,main_win,&wm_del_win,1);

	/* hack to prevent mapping on wrong screen with StartsOnScreen */
	FScreenMangleScreenIntoUSPosHints(FSCREEN_XYPOS, &mysizehints);
	XSetWMNormalHints(dpy,main_win,&mysizehints);
	/* have to ask for configure events when transparent */
	if (CSET_IS_TRANSPARENT(colorset))
	{
		mw_events |= StructureNotifyMask;
		if (CSET_IS_TRANSPARENT_PR_PURE(colorset))
		{
			UsePixmapDrawing = 0;
		}
	}
	if (!UsePixmapDrawing)
	{
		mw_events |= ExposureMask;
	}

	XSelectInput(dpy, main_win, mw_events);
	change_window_name(module->name);

	gcm = GCForeground;
	gcv.foreground = fore_pix;
	if (Ffont->font != NULL)
	{
		gcm |= GCFont;
		gcv.font = Ffont->font->fid;
	}
	gc = fvwmlib_XCreateGC(dpy, main_win, gcm, &gcv);
	if (UsePixmapDrawing)
	{
		PixmapDrawWindow(main_width, main_height);
	}
	else if (colorset >= 0)
	{
		SetWindowBackground(
			dpy, main_win, main_width, main_height,
			GetColorset((colorset)), Pdepth, gc, True);
	}
	XMapWindow(dpy,main_win);

	/* Window is created. Display it until the user clicks or deletes it.
	 * also grok any dynamic config changes */
	while (!isTerminated)
	{
		FvwmPacket* packet;
		struct pollfd ready[2] = {
			{ .fd = fd[1], .events = POLLIN },
			{ .fd = x_fd, .events = POLLIN }
		};
		int status;

		/* Service one bounded X batch before dynamic configuration. */
		if (ProcessXEvent(x,y) == 1)
		{
			return;
		}

		/* wait for X-event or config line */
		status = fvwmPoll(ready, 2, FPending(dpy) ? 0 : -1);
		if (status < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			fvwm_debug(__func__, "readiness wait failed\n");
			fvwmSetTerminate(0);
			return;
		}
		if ((ready[0].revents & (POLLERR | POLLNVAL)) ||
		    (ready[1].revents & (POLLERR | POLLHUP | POLLNVAL)))
		{
			fvwmSetTerminate(0);
			return;
		}

		/* parse any dynamic config lines */
		if (ready[0].revents & (POLLIN | POLLHUP))
		{
			module_packet_read_status packet_status =
				module_packet_reader_read(&ident_packet_reader, &packet);

			if (packet_status == MODULE_PACKET_READ_MORE)
			{
				continue;
			}
			if (packet_status != MODULE_PACKET_READ_READY)
			{
				if (packet_status == MODULE_PACKET_READ_ERROR)
				{
					fvwm_debug(__func__, "runtime packet read failed");
				}
				fvwmSetTerminate(0);
				return;
			}
			if (!ident_packet_is_valid(packet))
			{
				fvwm_debug(__func__,
				    "discarding incomplete packet body\n");
				continue;
			}
			if (packet->type == MX_PROPERTY_CHANGE)
			{
				list_property_change(packet->body);
			}
			if (packet->type == M_CONFIG_INFO)
			{
				list_config_info(packet->body);
			}
		}
	}
}

/*
 *
 * Draw the items
 *
 */
void DrawItems(Drawable d, int x, int y, int w, int h)
{
	int fontheight,i=0;
	struct Item *cur = itemlistRoot;
	Region region = 0;

	fontheight = Ffont->height;
	FwinString->win = d;
	FwinString->gc = gc;
	FwinString->flags.has_clip_region = False;
	if (w > 0)
	{
		XRectangle r;

		r.x = x;
		r.y = y;
		r.width = w;
		r.height = h;

		region = XCreateRegion();
		XUnionRectWithRegion(&r, region, region);
		XSetRegion(dpy, gc, region);
		FwinString->flags.has_clip_region = True;
		FwinString->clip_region = region;
	}

	if (colorset >= 0)
	{
		FwinString->colorset = GetColorset(colorset);
		FwinString->flags.has_colorset = True;
	}
	while(cur != NULL) /* may be optimised */
	{
		/* first column */
		FwinString->str = cur->col1;
		FwinString->x = 5;
		FwinString->y = 5 + Ffont->ascent + i * fontheight;
		FlocaleDrawString(dpy, Ffont, FwinString, 0);

		/* second column */
		FwinString->str = cur->col2;
		FwinString->x = 10 + max_col1;
		FlocaleDrawString(dpy, Ffont, FwinString, 0);

		++i;
		cur = cur->next;
	}
	if (FwinString->flags.has_clip_region)
	{
		XDestroyRegion(region);
		XSetClipMask(dpy, gc, None);
	}
	XFlush (dpy);
}

void PixmapDrawWindow(int w, int h)
{
	Pixmap pix;
	XGCValues gcv;
	unsigned long gcm;

	if (colorset >= 0)
	{
		Pixmap cs_pix;
		cs_pix = CreateBackgroundPixmap(dpy, main_win, w, h,
						GetColorset((colorset)),
						Pdepth, gc, False);
		if (cs_pix == ParentRelative)
		{
			pix = cs_pix;
		}
		else
		{
			pix = CreateTiledPixmap(
				dpy, cs_pix, 0,0,w,h,Pdepth, gc);
			XFreePixmap(dpy, cs_pix);
		}
	}
	else
	{
		gcm = GCForeground;
		gcv.foreground = back_pix;
		XChangeGC(dpy, gc, gcm, &gcv);
		pix = XCreatePixmap(dpy, main_win, w, h, Pdepth);
		XFillRectangle(dpy, pix, gc, 0, 0, w, h);
		gcv.foreground = fore_pix;
		XChangeGC(dpy, gc, gcm, &gcv);
	}

	if (pix != ParentRelative)
	{
		DrawItems(pix, 0, 0, 0, 0);
		XSetWindowBackgroundPixmap(dpy, main_win, pix);
		XClearWindow(dpy, main_win);
		XFreePixmap(dpy, pix);
	}
	else
	{
		XSetWindowBackgroundPixmap(dpy, main_win, pix);
		XClearWindow(dpy, main_win);
		DrawItems(main_win, 0, 0, 0, 0);
	}
}

/*
 *  Change the window name displayed in the title bar.
 */
void change_window_name(char *str)
{
	XTextProperty name;
	XClassHint myclasshints;

	if (XStringListToTextProperty(&str,1,&name) == 0)
	{
		fvwm_debug(module->name, "%s: cannot allocate window name",
			   __func__);
		return;
	}
	XSetWMName(dpy,main_win,&name);
	XSetWMIconName(dpy,main_win,&name);
	XFree(name.value);
	myclasshints.res_name = str;
	myclasshints.res_class = "FvwmIdent";
	XSetClassHint(dpy,main_win,&myclasshints);
}


void DestroyList(void)
{
	struct Item *t;
	struct Item *tmp;

	for (t = itemlistRoot; t; t = tmp)
	{
		tmp = t->next;
		free(t);
	}
	itemlistRoot = NULL;
}

/*
*
* Add s1(string at first column) and s2(string at second column) to itemlist
*
*/
void AddToList(char *s1, char* s2)
{
	int tw1, tw2;
	struct Item* item, *cur = itemlistRoot;

	tw1 = FlocaleTextWidth(Ffont, s1, strlen(s1));
	tw2 = FlocaleTextWidth(Ffont, s2, strlen(s2));
	max_col1 = max_col1 > tw1 ? max_col1 : tw1;
	max_col2 = max_col2 > tw2 ? max_col2 : tw2;

	item = fxmalloc(sizeof(struct Item));
	item->col1 = s1;
	item->col2 = s2;
	item->next = NULL;

	if (cur == NULL)
	{
		itemlistRoot = item;
	}
	else
	{
		while(cur->next != NULL)
		{
			cur = cur->next;
		}
		cur->next = item;
	}
	ListSize++;
}

void MakeList(void)
{
	int bw,width,height,x1,y1,x2,y2;
	char loc[24];
	static char xstr[21],ystr[21];
	/* GSFR - quick hack because the new macros depend on a prt reference
	 */
	struct target_struct  *targ  =  &target;

	ListSize = 0;

	bw = 2*target.border_w;
	width = target.frame_w - bw;
	height = target.frame_h - bw;
	if (target.title_dir == DIR_W || target.title_dir == DIR_E)
	{
		width -= target.title_h;
	}
	else if (target.title_dir == DIR_N || target.title_dir == DIR_S)
	{
		height -= target.title_h;
	}

	snprintf(desktop, sizeof(desktop), "%ld",  target.desktop);
	snprintf(layer, sizeof(layer),     "%ld",  target.layer);
	snprintf(id, sizeof(id),           "0x%x", (unsigned int)target.id);
	snprintf(swidth, sizeof(swidth),   "%d",   width);
	snprintf(sheight, sizeof(sheight), "%d",   height);
	snprintf(borderw, sizeof(borderw), "%ld",  target.border_w);
	snprintf(xstr, sizeof(xstr),       "%ld",  target.frame_x);
	snprintf(ystr, sizeof(ystr),       "%ld",  target.frame_y);

	AddToList((char *)_("Name:"),          target.name);
	AddToList((char *)_("Icon Name:"),     target.icon_name);
	AddToList((char *)_("Class:"),         target.class);
	AddToList((char *)_("Resource:"),      target.res);
	AddToList((char *)_("Window ID:"),     id);
	AddToList((char *)_("Monitor:"),       target.monitor);
	AddToList((char *)_("Desk:"),          desktop);
	AddToList((char *)_("Layer:"),         layer);
	AddToList((char *)_("Width:"),         swidth);
	AddToList((char *)_("Height:"),        sheight);
	AddToList((char *)_("X (current page):"),   xstr);
	AddToList((char *)_("Y (current page):"),   ystr);
	AddToList((char *)_("Boundary Width:"), borderw);

	AddToList((char *)_("StickyPage:"),
		(IS_STICKY_ACROSS_PAGES(targ) ? yes : no));
	AddToList((char *)_("StickyDesk:"),
		(IS_STICKY_ACROSS_DESKS(targ) ? yes : no));
	AddToList((char *)_("StickyPageIcon:"),
		(IS_ICON_STICKY_ACROSS_PAGES(targ) ? yes : no));
	AddToList((char *)_("StickyDeskIcon:"),
		(IS_ICON_STICKY_ACROSS_DESKS(targ) ? yes : no));
	AddToList((char *)_("NoTitle:"),       (HAS_TITLE(targ)    ? no : yes));
	AddToList((char *)_("Iconified:"),     (IS_ICONIFIED(targ) ? yes : no));
	AddToList((char *)_("Transient:"),     (IS_TRANSIENT(targ) ? yes : no));
	AddToList((char *)_("WindowListSkip:"),
		(DO_SKIP_WINDOW_LIST(targ) ? yes : no));

	switch(target.gravity)
	{
	case ForgetGravity:
		AddToList((char *)_("Gravity:"), (char *)_("Forget"));
		break;
	case NorthWestGravity:
		AddToList((char *)_("Gravity:"), (char *)_("NorthWest"));
		break;
	case NorthGravity:
		AddToList((char *)_("Gravity:"), (char *)_("North"));
		break;
	case NorthEastGravity:
		AddToList((char *)_("Gravity:"), (char *)_("NorthEast"));
		break;
	case WestGravity:
		AddToList((char *)_("Gravity:"), (char *)_("West"));
		break;
	case CenterGravity:
		AddToList((char *)_("Gravity:"), (char *)_("Center"));
		break;
	case EastGravity:
		AddToList((char *)_("Gravity:"), (char *)_("East"));
		break;
	case SouthWestGravity:
		AddToList((char *)_("Gravity:"), (char *)_("SouthWest"));
		break;
	case SouthGravity:
		AddToList((char *)_("Gravity:"), (char *)_("South"));
		break;
	case SouthEastGravity:
		AddToList((char *)_("Gravity:"), (char *)_("SouthEast"));
		break;
	case StaticGravity:
		AddToList((char *)_("Gravity:"), (char *)_("Static"));
		break;
	default:
		AddToList((char *)_("Gravity:"), (char *)_("Unknown"));
		break;
	}
	x1 = target.frame_x;
	if(x1 < 0)
	{
		x1 = 0;
	}
	x2 = DisplayWidth(dpy,screen) - x1 - target.frame_w;
	if(x2 < 0)
	{
		x2 = 0;
	}
	y1 = target.frame_y;
	if(y1 < 0)
	{
		y1 = 0;
	}
	y2 = DisplayHeight(dpy,screen) - y1 -  target.frame_h;
	if(y2 < 0)
	{
		y2 = 0;
	}
	width = (width - target.base_w)/target.width_inc;
	height = (height - target.base_h)/target.height_inc;

	snprintf(loc,sizeof(loc),"%dx%d",width,height);
	strlcpy(geometry, loc, sizeof(geometry));

	if ((target.gravity == EastGravity) ||
	    (target.gravity == NorthEastGravity)||
	    (target.gravity == SouthEastGravity))
	{
		snprintf(loc,sizeof(loc),"-%d",x2);
	}
	else
	{
		snprintf(loc,sizeof(loc),"+%d",x1);
	}
	strlcat(geometry, loc, sizeof(geometry));

	if((target.gravity == SouthGravity)||
	   (target.gravity == SouthEastGravity)||
	   (target.gravity == SouthWestGravity))
	{
		snprintf(loc,sizeof(loc),"-%d",y2);
	}
	else
	{
		snprintf(loc,sizeof(loc),"+%d",y1);
	}
	strlcat(geometry, loc, sizeof(geometry));
	AddToList((char *)_("Geometry:"), geometry);

	{
		Atom *protocols = NULL, *ap;
		Atom _XA_WM_TAKE_FOCUS = XInternAtom(
			dpy, "WM_TAKE_FOCUS", False);
		XWMHints *wmhintsp = XGetWMHints(dpy,target.id);
		int i,n;
		Boolean HasTakeFocus=False,InputField=True;
		char *focus_policy="",*ifstr="",*tfstr="";

		if (wmhintsp)
		{
			InputField=wmhintsp->input;
			ifstr=InputField?(char *)_("True"):(char *)_("False");
			XFree(wmhintsp);
		}
		else
		{
			ifstr=(char *)_("XWMHints missing");
		}
		if (XGetWMProtocols(dpy,target.id,&protocols,&n))
		{
			for (i = 0, ap = protocols; i < n; i++, ap++)
			{
				if (*ap == (Atom)_XA_WM_TAKE_FOCUS)
					HasTakeFocus = True;
			}
			tfstr=HasTakeFocus?(char *)_("Present"):(char *)_("Absent");
			XFree(protocols);
		}
		else
		{
			tfstr=(char *)_("XGetWMProtocols failed");
		}
		if (HasTakeFocus)
		{
			if (InputField)
			{
				focus_policy = (char *)_("Locally Active");
			}
			else
			{
				focus_policy = (char *)_("Globally Active");
			}
		}
		else
		{
			if (InputField)
			{
				focus_policy = (char *)_("Passive");
			}
			else
			{
				focus_policy = (char *)_("No Input");
			}
		}
		AddToList((char *)_("Focus Policy:"),focus_policy);
		AddToList((char *)_("  - Input Field:"),ifstr);
		AddToList((char *)_("  - WM_TAKE_FOCUS:"),tfstr);
		{
			/* flags hints that were supplied */
			long supplied_return;
			int getrc;
			XSizeHints size_hints = {0};
			if ((getrc = XGetWMSizeHints(
				dpy,target.id, /* get size hints */
				&size_hints,   /* Hints */
				&supplied_return,
				XA_WM_ZOOM_HINTS)))
			{
				if (supplied_return & PAspect)
				{ /* if window has a aspect ratio */
					snprintf(mymin_aspect, sizeof(mymin_aspect),
						"%d/%d",
						size_hints.min_aspect.x,
						size_hints.min_aspect.y);
					AddToList(
						(char *)_("Minimum aspect ratio:"),
						mymin_aspect);
					snprintf(max_aspect, sizeof(max_aspect),
						"%d/%d",
						size_hints.max_aspect.x,
						size_hints.max_aspect.y);
					AddToList(
						(char *)_("Maximum aspect ratio:"),
						max_aspect);
				} /* end aspect ratio */
			} /* end getsizehints worked */
		}
	}

	/* EWMH window type */
	if (target.ewmh_window_type == EWMH_WINDOW_TYPE_DESKTOP_ID)
		AddToList((char *)_("EWMH Window Type:"),(char *)_("Desktop"));
	else if (target.ewmh_window_type == EWMH_WINDOW_TYPE_DIALOG_ID)
		AddToList((char *)_("EWMH Window Type:"),(char *)_("Dialog"));
	else if (target.ewmh_window_type == EWMH_WINDOW_TYPE_DOCK_ID)
		AddToList((char *)_("EWMH Window Type:"),(char *)_("Dock"));
	else if (target.ewmh_window_type == EWMH_WINDOW_TYPE_MENU_ID)
		AddToList((char *)_("EWMH Window Type:"),(char *)_("Menu"));
	else if (target.ewmh_window_type == EWMH_WINDOW_TYPE_NORMAL_ID)
		AddToList((char *)_("EWMH Window Type:"),(char *)_("Normal"));
	else if (target.ewmh_window_type == EWMH_WINDOW_TYPE_TOOLBAR_ID)
		AddToList((char *)_("EWMH Window Type:"),(char *)_("ToolBar"));

	/* EWMH state values retain their protocol and style token spellings. */
	ewmh_init_state[0] = '\0';
	if (HAS_EWMH_INIT_FULLSCREEN_STATE(targ) == EWMH_STATE_HAS_HINT)
	{
		strcat(ewmh_init_state, "FullScreen ");
	}
	if (HAS_EWMH_INIT_HIDDEN_STATE(targ) == EWMH_STATE_HAS_HINT)
	{
		strcat(ewmh_init_state, "Iconic ");
	}
	if (HAS_EWMH_INIT_MAXHORIZ_STATE(targ) == EWMH_STATE_HAS_HINT)
	{
		strcat(ewmh_init_state, "MaxHoriz ");
	}
	if (HAS_EWMH_INIT_MAXVERT_STATE(targ) == EWMH_STATE_HAS_HINT)
	{
		strcat(ewmh_init_state, "MaxVert ");
	}
	if (HAS_EWMH_INIT_MODAL_STATE(targ) == EWMH_STATE_HAS_HINT)
	{
		strcat(ewmh_init_state, "Modal ");
	}
	if (HAS_EWMH_INIT_SHADED_STATE(targ)== EWMH_STATE_HAS_HINT)
	{
		strcat(ewmh_init_state, "Shaded ");
	}
	if (HAS_EWMH_INIT_SKIP_PAGER_STATE(targ) == EWMH_STATE_HAS_HINT ||
	    HAS_EWMH_INIT_SKIP_TASKBAR_STATE(targ) == EWMH_STATE_HAS_HINT )
	{
		strcat(ewmh_init_state, "SkipList ");
	}
	if (HAS_EWMH_INIT_STICKY_STATE(targ) == EWMH_STATE_HAS_HINT ||
	    (HAS_EWMH_INIT_WM_DESKTOP(targ) ==  EWMH_STATE_HAS_HINT &&
	     (target.ewmh_hint_desktop == (unsigned long)-2 ||
	      target.ewmh_hint_desktop == (unsigned long)-1)))
	{
		strcat(ewmh_init_state, "Sticky ");
	}
	/* FIXME: we should use the fvwm default layers */
	if (target.ewmh_hint_layer == 6)
	{
		strcat(ewmh_init_state, "StaysOnTop ");
	}
	else if (target.ewmh_hint_layer == 2)
	{
		strcat(ewmh_init_state, "StaysOnBottom ");
	}
	if (HAS_EWMH_INIT_WM_DESKTOP(targ) == EWMH_STATE_HAS_HINT &&
	    target.ewmh_hint_desktop < 256)
	{
                char desk_buf[32];
                snprintf(desk_buf, 32, "StartOnDesk %lu ", target.ewmh_hint_desktop);
		strcat(ewmh_init_state, desk_buf);
	}
	if (ewmh_init_state[0] != '\0')
	{
		/* remove ending space */
		ewmh_init_state[strlen(ewmh_init_state)-1] = '\0';
		AddToList((char *)_("EWMH Init State:"),ewmh_init_state);
	}
}

/*
  X Error Handler
*/
static int
ErrorHandler(Display *d, XErrorEvent *event)
{
#if 0
	if (event->error_code == BadPixmap)
	{
		return 0;
	}
	if (event->error_code == BadDrawable)
	{
		return 0;
	}
	if (event->error_code == FRenderGetErrorCodeBase() + FRenderBadPicture)
	{
		return 0;
	}
#endif

	PrintXErrorAndCoredump(d, event, module->name);
	return 0;
}
