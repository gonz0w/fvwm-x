/* -*-c-*- */
#ifndef FVWMFORM_H
#define FVWMFORM_H

/*  Modification History

 Created 12/20/98 Dan Espen:

 - FvwmForm.c got too big for my home machine to deal with.

 */

#include "form_list.h"
#include "form_scale.h"
#include "libs/Flocale.h"               /* for font definition stuff */
#include "libs/FGettext.h"              /* for localization of messages */
/*
 * This next stuff should be more specific and customizable.
 * For example padVText (above) was one of the things TXT_SPC
 * controlled. (dje)
 */
#define TEXT_SPC (CF.ui_metrics.text ? CF.ui_metrics.text : 3)
/* This one, box_spc would have to be saved as part of an "item".
   It's used for input boxes, buttons, and I think, choices.
   dje */
#define BOX_SPC (CF.ui_metrics.box ? CF.ui_metrics.box : 3)
/* Item_hspc is only used during the "massage phase"
   has to be saved in items. */
#define ITEM_HSPC (CF.ui_metrics.horizontal ? CF.ui_metrics.horizontal : 10)
#define ITEM_VSPC (CF.ui_metrics.vertical ? CF.ui_metrics.vertical : 5)
#define LIST_GUTTER (CF.ui_metrics.gutter ? CF.ui_metrics.gutter : 16)

/* Control the areas that are realloced in chunks: */
#define ITEMS_PER_EXPANSION 32
#define CHOICES_PER_SEL_EXPANSION 8
#define BUTTON_COMMAND_EXPANSION 8
#define TIMEOUT_COMMAND_EXPANSION 8

#define I_TEXT          1
#define I_INPUT         2
#define I_SELECT        3
#define I_CHOICE        4
#define I_BUTTON        5
#define I_TIMEOUT       6
#define I_SEPARATOR     7
#define I_LIST          8

#define IS_SINGLE       1
#define IS_MULTIPLE     2

#define IB_CONTINUE     1
#define IB_RESTART      2
#define IB_QUIT         3

/* There is a "drawtable" for each item drawn in a form */
typedef struct _drawtable {
  struct _drawtable *dt_next;           /* link list, circle */
  char *dt_font_name;                   /* font name */
  char *dt_color_names[4];
  int dt_used;                          /* 1=used as text, 2 used as item */
  unsigned long dt_colors[6];             /* text fore/back
					   button/choice/input fore/back
					   hilite and shadow (item only)
					   Note, need all 6 because choices
					   use them all */
  GC dt_GC;                             /* graphic ctx used for text */
  GC dt_item_GC;                        /* graphic ctx used for graphics */
  FlocaleFont *dt_Ffont;                /* Fvwm font structure */
  FlocaleWinString *dt_Fstr;            /* Fvwm string (handles multibyte) */
} DrawTable;

typedef struct
{
  char *label;
  enum form_list_icon icon;
} form_list_entry;

/* An "item" is something in a form. Part of the structure is common
   for all item types, the rest of the structure is a union. */
typedef union _item {
  int type;                /* item type, one of I_TEXT .. I_BUTTON */
  struct _head {           /* common header */
    int type;
    union _item *next;                  /* for all items linklist */
    int win;               /* X window id */
    char *name;            /* identifier name */
    int size_x, size_y;    /* size of bounding box */
    int pos_x, pos_y;      /* position of top-left corner */
    DrawTable *dt_ptr;                  /* only used for items that need it */
  } header;

  struct {                 /* I_TEXT */
    struct _head head;
    int n;                 /* string length */
    bool fixed;            /* named clipped Label; owns name and value */
    bool value_owned;      /* literal TextHex owns its decoded value */
	bool viewport;         /* dedicated LabelViewport line, validated at startup */
	int minimum_width;     /* admitted configured width, never stretched width */
    char *value;           /* string to display */
    unsigned long color;                /* color of text */
  } text;

  struct {                 /* I_INPUT */
    struct _head head;
    int buf;               /* input string buffer */
    int n;                 /* string length */
    char *value;           /* input string */
    char *init_value;      /* default string */
    char *blanks;          /* blank string */
    int size;              /* value size in bytes */
    int width;             /* input field width */
    int left;              /* position of the left-most displayed char */
    bool read_only;        /* refuse human edits; setup/reset still set value */
    union _item *next_input;            /* a ring of input fields */
    union _item *prev_input;            /* for tabbing */
    int value_history_count;            /* count of input history */
    int value_history_yankat;           /* yank point between restarts */
    char **value_history_ptr;           /* curr insertion point */
  } input;
  struct {                 /* I_LIST: owns published and pending snapshots */
    struct _head head;
    form_list_state *state, *initial;
    form_list_entry *entries;
    int capacity, row_height;
    int viewport_cell, viewport_columns, viewport_units;
    form_list_update *update;
    form_list_entry *pending;
    int pending_capacity, update_serial;
    char notify[65];
    form_list_watch watch;
    struct _line *line;
  } list;
  struct {                 /* I_SELECT */
    struct _head head;
    int key;               /* one of IS_MULTIPLE, IS_SINGLE */
    int n;                 /* number of choices */
    int choices_array_count;             /* current choices array size */
    union _item **choices; /* list of choices */
  } selection;
  struct {                 /* I_CHOICE */
    struct _head head;
    int on;                /* selected or not */
    int init_on;           /* initially selected or not */
    char *value;           /* value if selected */
    int n;                 /* text string length */
    char *text;            /* text string */
    union _item *sel;      /* selection it belongs to */
  } choice;
  struct {                 /* I_BUTTON */
    struct _head head;
    int key;               /* one of IB_CONTINUE, IB_RESTART, IB_QUIT */
    int n;                 /* # of commands */
    int len;               /* text length */
    char *text;            /* text string */
    int keypress;          /* short cut */
    int button_array_size;              /* current size of next array */
    char **commands;    /* Fvwm command to execute */
    int command_refused; /* incomplete appended command: do not execute */
  } button;
  struct {              /* I_TIMEOUT */
    struct _head head;
    int timeleft;       /* seconds left on timer */
    int len;            /* text length */
    char *text;         /* text string */
    char *command;    /* Fvwm command(s) to execute */
  } timeout;
  struct {              /* I_SEPARATOR */
    struct _head head;
  } separator;
} Item;

#define L_LEFT        1
#define L_RIGHT       2
#define L_CENTER      3
#define L_LEFTRIGHT   4
#define MICRO_S_FOR_10MS 10000
#define VH_SIZE 50                      /* size of value history */

/* There is one "line" structure for each line in the form.
   "Lines" point at an array of "items". */
typedef struct _line {
  struct _line *next;                   /* Pointer to next line */
  int n;                                /* number of items on the line */
  int justify;                          /* justification */
  int size_x, size_y;                   /* size of bounding rectangle */
  int item_array_size;                  /* track size */
  Item **items;                         /* ptr to array of items */
} Line;

/* Need a struct for the pointer color.
   Since colors are unsigned, we need a flag to indicate whether
   the color was ever set. */
typedef struct _ptrc {
  XColor pointer_color;
  char used;
} Ptr_color;

/* There is one "form". Start of attempt to change that. */
typedef struct _form {
#if 0
  struct _form *next;                   /* dje hmm. a linklist of forms? */
#endif
  Item def_button;
  int grab_server;                      /* set during parse used on display */
  int server_grabbed;                   /* first time switch */
  int gx, gy, have_geom;
  int xneg, yneg;
  int warp_pointer;
  int max_width, total_height;          /* frame size */
  Item *viewport;                      /* optional dedicated list line */
  int viewport_fixed_height, viewport_min_width, viewport_min_height;
  form_scale_metrics ui_metrics;
  bool ui_scale_enabled, ui_scale_resize_all;
  unsigned long screen_background;
  Item *cur_list;
  Item *cur_choice;                    /* runtime keyboard choice, if any */
  Bool keyboard_focus;                 /* frame focus controls visible ring */
  Item *cur_input;                      /* current input during parse and run */
  Item *first_input;                    /* forms first input item during parse*/
  Item *last_error;                     /* fvwm error message display area */
  DrawTable *roots_dt;                  /* root draw tables linklist */
  int abs_cursor;                      /* character offset within viewport */
  int rel_cursor;                      /* character index in current value */
  Window frame;
  int padVText;                         /* vert space for text item */
  char *leading;                        /* part of command to match for data */
  char *file_to_read;                   /* file to read for data */
  char *title;                          /* form title, NULL, use alias */
  char *close_command;                  /* literal WM_DELETE command, owned */
  char *expand_buffer;                  /* buffer to expand commands in */
  int expand_buffer_size;               /* current size */
  char have_env_var;                    /* at least one env var on cmd line */
  Cursor pointer[3];
  Ptr_color p_c[6];                     /* fg/bg for pointers, used flag */
  int activate_on_press;                /* activate button on press */
} Form;

enum {input_pointer,button_pointer,button_in_pointer};
enum {input_fore,input_back,
      button_fore,button_back,
      button_in_fore,button_in_back};

extern Form cur_form;                   /* current form */
#define CF cur_form                     /* I may want to undo this... */

  /* Globals: */

/* Link list roots */
extern Item *root_item_ptr;             /* pointer to root of item list */
extern Line root_line;
extern Line *cur_line;
extern char preload_yorn;
extern Item *item;                             /* current during parse */
extern Item *cur_sel, *cur_button;             /* current during parse */
extern Display *dpy;
extern Atom wm_del_win;
extern int fd_x;                  /* fd for X connection */
extern Window root, ref;
extern int screen;

enum { c_bg, c_fg, c_item_bg, c_item_fg, c_itemlo, c_itemhi };
extern char *color_names[4];
extern char bg_state;
extern char endDefaultsRead;
enum { f_text, f_input, f_button, f_timeout };
extern char *font_names[4];
extern char *screen_background_color;

extern int colorset;
extern int itemcolorset;

/* From FvwmAnimate start */
extern char *MyName;
extern int MyNameLen;
/* here is the old double parens trick. */
/* #define DEBUG */
#ifdef DEBUG
#define myfprintf(X) \
  fprintf X;\
  fflush (stderr);
#else
#define myfprintf(X)
#endif

#define tempmyfprintf(X) \
  fprintf X;\
  fflush (stderr);

extern int Channel[2];

/* From FvwmAnimate end */

/* prototypes */
void ReadXServer(void);                  /* ReadXServer.c */
/* One frame-owned input context, with a filter mask merged at creation. */
long form_input_method_initialize(void);
void form_input_method_reset(void);
void form_input_method_withdraw(void);
void form_input_method_rebind(void);
/* Retiring frames must not be redrawn or regain a modal pointer grab. */
void form_button_cancel(Bool retiring);
/* Returned encoded field is owned by the caller. */
char *form_encoded_value(const Item *item);
void RedrawText(Item *item);             /* FvwmForm.c */
void form_draw_caret(Item *item, int x);
bool form_input_graphemes(void);
void form_input_click(Item *item, int x);
void RedrawTimeout(Item *item);          /* FvwmForm.c */
void RedrawItem (
	Item *item, int click, XEvent *pev); /* FvwmForm.c */
void UpdateRootTransapency(
	Bool pr_only, Bool do_draw);     /* FvwmForm.c */
void DoCommand (Item *cmd);              /* FvwmForm.c */
int FontWidth (XFontStruct *xfs);        /* FvwmForm.c */
void RedrawFrame (XEvent *pev);          /* FvwmForm.c */
char * ParseCommand (int, char *, char, int *, char **s); /* ParseCommand.c */
Bool form_set_input_value(Item *item, const char *value);

RETSIGTYPE DeadPipe(int nonsense);            /* FvwmForm.c */

/* Native controls share one logical focus owner and IME transition. */
bool form_focus_control(Item *item);
/* Native collection input; legacy input-only forms keep their input ring. */
Bool form_list_key(KeySym key, unsigned int modifiers);
void form_list_click(Item *item, XButtonEvent *event);
bool form_list_drag_select(Item *item, int index);
void form_list_draw(Item *item);
void form_viewport_resize(int width, int height);
void form_viewport_set_minimum(int width, int height);

#endif
