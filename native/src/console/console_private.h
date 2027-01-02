/**
 * @file console_private.h
 * @brief The console's inner parts: what a screen file says, and what a
 *        message puts in it. Nothing here knows a receiver or a terminal.
 */
#ifndef CONSOLE_PRIVATE_H
#define CONSOLE_PRIVATE_H

#include "cJSON.h"
#include "doppler/dp_live/dp_live_core.h"
#include <stddef.h>
#include <stdint.h>

/** What stands for a value there is none of. */
#define DP_VIEW_NONE "\xe2\x80\x93"

/** Room for a sentence about a screen file. */
#define DP_VIEW_SAY 512

/** The colors a screen file can name. */
typedef enum
{
  DP_VIEW_PLAIN = 0,
  DP_VIEW_GREEN,
  DP_VIEW_YELLOW,
  DP_VIEW_RED,
  DP_VIEW_BLUE,
  DP_VIEW_CYAN,
  DP_VIEW_MAGENTA
} dp_view_color_t;

/** A piece of a line: text as it stands, or a value in braces. */
typedef struct
{
  char *text;   /**< The text, or the value's name. */
  int   value;  /**< Whether it is a value. */
  char  form;   /**< 0 as it is, 'f', ',' or 'x'. */
  int   plus;   /**< For 'f': a sign always. */
  int   digits; /**< For 'f' those after the point, for 'x' the least. */
} dp_view_part_t;

/** One line of a screen file that shows something. */
typedef struct
{
  char           *label; /**< In front of it; NULL for text alone. */
  dp_view_part_t *part;  /**< Its pieces. */
  size_t          n;     /**< How many. */
  char            mark;  /**< 0, or the '?' or '!' in front. */
  int             all;   /**< Whether it is one `{group.*}`: a line for each
                              value there, with the group's name in `part`. */
  int line;              /**< Where in the file it is, from 1. */
} dp_view_line_t;

/** Lines under one heading. */
typedef struct
{
  char  *name;             /**< The heading. */
  int    full;             /**< Whether it takes the whole width. */
  size_t most;             /**< The most characters of a line, 0 for all. */
  char  *each;             /**< The list it has a row for each of, its lines
                                being the columns; or NULL. */
  int             line_of; /**< Where its heading is, from 1. */
  dp_view_line_t *line;    /**< Its lines. */
  size_t          n;       /**< How many. */
} dp_view_panel_t;

/** The color of one value of one name. */
typedef struct
{
  char           *name;  /**< The value's name. */
  char           *is;    /**< What it has to be; NULL for any other. */
  dp_view_color_t color; /**< Its color then. */
} dp_view_rule_t;

/** A line of `[programs]`, or a `[program <name>]`, for the console that
 *  starts them. */
typedef struct
{
  char *name;   /**< Its name on the screen, for its file and its log. */
  char *run;    /**< The command, or NULL to watch only. */
  char *source; /**< Where its values are, or NULL: at its name. */
  char *layout; /**< Its own screen, or NULL: the file's. */
  int   line;   /**< Where in the file it is, from 1. */
  int   listed; /**< Whether `[programs]` has it. */
} dp_view_program_t;

/** A screen file, read. */
typedef struct
{
  char              *name;    /**< How the sentences call it. */
  char              *about;   /**< A preset's line about itself, or NULL. */
  char              *serves;  /**< A preset's classes, or NULL. */
  char              *layout;  /**< The other file to take instead, or NULL. */
  dp_view_line_t     title;   /**< The title; no piece when there is none. */
  dp_view_panel_t    bottom;  /**< `progress` and `behind`. */
  dp_view_panel_t    warning; /**< The lines with a '!'. */
  dp_view_panel_t    list;    /**< The list's columns. */
  dp_view_panel_t   *panel;   /**< The panels, in order. */
  size_t             n_panel; /**< How many. */
  dp_view_rule_t    *rule;    /**< The colors. */
  size_t             n_rule;  /**< How many. */
  dp_view_program_t *program; /**< The programs. */
  size_t             n_program; /**< How many. */
} dp_view_t;

/**
 * Read a screen file's text.
 *
 * @param text  The text.
 * @param name  How the sentences call it, such as "my.view".
 * @param say   Receives a sentence on NULL, DP_VIEW_SAY bytes.
 * @return The view, for dp__view_free(), or NULL.
 */
dp_view_t *dp__view_parse (const char *text, const char *name, char *say);

/**
 * Read a preset or a file, and the one it names as its `layout`.
 *
 * @param where  `preset:<name>` or a path; NULL or "" for a view with nothing
 *               in it, which shows every value.
 * @param say    Receives a sentence on NULL, DP_VIEW_SAY bytes.
 * @return The view, for dp__view_free(), or NULL.
 */
dp_view_t *dp__view_load (const char *where, char *say);

/**
 * Free a view.
 *
 * @param v  May be NULL.
 */
void dp__view_free (dp_view_t *v);

/**
 * A preset's text.
 *
 * @param name  Its name.
 * @return The text, static, or NULL when there is none of that name.
 */
const char *dp__view_preset (const char *name);

/**
 * The name of preset `k`, in the alphabet's order.
 *
 * @param k  From 0.
 * @return The name, static, or NULL past the last.
 */
const char *dp__view_preset_name (size_t k);

/** A line with its values in it. */
typedef struct
{
  char            text[4096]; /**< UTF-8, without control characters. */
  dp_view_color_t color;      /**< By the file's `[colors]`. */
  int             none;       /**< Whether it has values, and none is there. */
} dp_view_shown_t;

/**
 * Put a message's values into a line.
 *
 * A name is looked up in the item first, and then in the program.
 *
 * @param v        The view.
 * @param l        One of its lines, not one with `all`.
 * @param message  The message.
 * @param item     An item of it, or NULL.
 * @param out      Receives the text.
 * @param say      Receives a sentence when the line asks for something that
 *                 can't be shown, and is left alone otherwise. DP_VIEW_SAY
 *                 bytes; may be NULL.
 * @return 1, or 0 when the line is to be left out: one with a '?' whose value
 *         nobody sends, or a '!' with nothing to warn of.
 */
int dp__view_show (const dp_view_t *v, const dp_view_line_t *l,
                   const cJSON *message, const cJSON *item,
                   dp_view_shown_t *out, char *say);

/**
 * A value by its name, dots for groups, in an item and then in its program.
 *
 * @param message  The message.
 * @param item     An item of it, or NULL.
 * @param name     The name.
 * @return The value, which may be a `null`; NULL when nobody sends it.
 */
const cJSON *dp__view_value (const cJSON *message, const cJSON *item,
                             const char *name);

/**
 * A list by its name, in an item and then in its program: an object with its
 * `rows`, newest first, and with `total`, how many there were of them.
 *
 * @param message  The message.
 * @param item     An item of it, or NULL.
 * @param name     The name.
 * @return The object, a `null`, or NULL when nobody sends such a list.
 */
const cJSON *dp__view_list (const cJSON *message, const cJSON *item,
                            const char *name);

/**
 * Columns that a UTF-8 text takes, one for each character.
 *
 * @param text  The text.
 * @return The columns.
 */
size_t dp__view_columns (const char *text);

/**
 * Add a text to a line: whole characters as far as they fit, without those
 * that control a terminal, and a ? for what is no character.
 *
 * @param out   The line.
 * @param from  The text.
 */
void dp__view_add (dp_view_shown_t *out, const char *from);

/**
 * The sentence for a name that is not in the message.
 *
 * @param v        The view.
 * @param l        Its line with the name.
 * @param name     The value, or the group of a {group.*}.
 * @param message  The message.
 * @param item     Its item, or NULL.
 * @param say      Receives it, DP_VIEW_SAY bytes.
 */
void dp__view_missing (const dp_view_t *v, const dp_view_line_t *l,
                       const char *name, const cJSON *message,
                       const cJSON *item, char *say);

/* ── the screen (console_draw.c) ──────────────────────────────────────── */

/** How a character looks beside its color. */
enum
{
  DP_VIEW_BOLD  = 1, /**< A title. */
  DP_VIEW_DIM   = 2, /**< A border. */
  DP_VIEW_ALARM = 4  /**< White on red. */
};

/** One place on the screen. */
typedef struct
{
  char          c[5];  /**< Its character, UTF-8. */
  unsigned char color; /**< A dp_view_color_t. */
  unsigned char look;  /**< Of the ones above. */
} dp_view_cell_t;

/** A screen, row by row. */
typedef struct
{
  size_t          rows; /**< Its height. */
  size_t          cols; /**< Its width. */
  dp_view_cell_t *cell; /**< rows * cols of them. */
  int             more; /**< Whether a taller one would show more. */
} dp_view_grid_t;

/** Where values come from: this program, or one of several. */
typedef struct
{
  const char      *name;    /**< In front of its items; NULL for the one. */
  const dp_view_t *view;    /**< What its panels are. */
  const cJSON     *message; /**< The latest, or NULL before the first. */
  double           age_s;   /**< How long ago that came. */
  const char      *place;   /**< Where it is awaited, or NULL. */
  const char      *state;   /**< In place of how old the values are, or
                                 NULL. */
  const char *log;          /**< The heading of `tail`. */
  const char *tail;         /**< Lines in place of the panels: why it failed;
                                 or NULL. */
} dp_view_source_t;

/** What the user has done to the screen. */
typedef struct
{
  size_t chosen;    /**< The list's row, from 0; drawing keeps it in it. */
  size_t first;     /**< The first row shown; drawing keeps it right. */
  int    alone;     /**< Whether the chosen one has the screen. */
  size_t right;     /**< How many steps a list's last column is moved;
                         drawing stops it at the longest text's end. */
  const char *keys; /**< What the last line says of the keys. */
  const char *say;  /**< In place of the whole last line, or NULL. */
} dp_view_hand_t;

/**
 * How many rows the list has, and whose the chosen one is.
 *
 * @param from    The sources.
 * @param n       How many, from 1.
 * @param chosen  A row from 0; past the last it is the last.
 * @param whose   Receives the source's number; may be NULL.
 * @return The rows, from 1.
 */
size_t dp__view_rows (const dp_view_source_t *from, size_t n, size_t chosen,
                      size_t *whose);

/**
 * How long ago something was: "12 s ago", "3 h ago".
 *
 * @param s    Seconds.
 * @param out  Receives it.
 * @param n    Its room, bytes.
 */
void dp__view_ago (double s, char *out, size_t n);

/**
 * What an arrow or Enter does to the lists.
 *
 * @param hand  What the user has done so far.
 * @param key   From dp__term_key().
 * @return 1 when it was one of those: draw before the next key, because
 *         drawing keeps the choice in the list.
 */
int dp__view_key (dp_view_hand_t *hand, int key);

/** The latest message of one live view. All zero before the first. */
typedef struct
{
  cJSON   *message;  /**< It, or NULL. */
  double   made_s;   /**< When it was made, by the system's clock. */
  uint64_t sequence; /**< Its number. */
} dp_view_news_t;

/**
 * Take the latest message, if it is another than the one in hand.
 *
 * @param live  The view.
 * @param text  Room for a message, DP_LIVE_MAX_BYTES.
 * @param news  The message in hand; free with cJSON_Delete().
 * @return 1 when it is a new one.
 */
int dp__view_news (const dp_live_t *live, char *text, dp_view_news_t *news);

/**
 * Draw.
 *
 * @param list  The view whose columns the list has.
 * @param from  The sources.
 * @param n     How many, from 1.
 * @param hand  What the user has done.
 * @param rows  The window's height, from 1.
 * @param cols  Its width, from 1.
 * @param out   Receives the screen. Zero at the first call; used again by the
 *              next ones; free `out->cell` at the end.
 */
void dp__view_draw (const dp_view_t *list, const dp_view_source_t *from,
                    size_t n, dp_view_hand_t *hand, size_t rows, size_t cols,
                    dp_view_grid_t *out);

/**
 * One row of a screen as plain text, without the spaces at its end.
 *
 * @param g    The screen.
 * @param row  From 0.
 * @param out  Receives it, 4 * cols + 1 bytes.
 */
void dp__view_row (const dp_view_grid_t *g, size_t row, char *out);

/* ── the terminal (console_term.c) ───────────────────────────────────── */

/** Text that grows. All zero is empty; free `text` at the end. */
typedef struct
{
  char  *text; /**< Not closed by a NUL. */
  size_t n;    /**< Its length. */
  size_t room; /**< What `text` holds. */
} dp_term_bytes_t;

/**
 * What a terminal has to be sent to show one screen in place of another.
 *
 * Only the rows that differ are sent. After a character that some terminals
 * draw wider than others, the next one is put at its column by number.
 *
 * @param now     The screen to show.
 * @param before  The one it shows, or NULL when that isn't known.
 * @param out     The bytes are added to it.
 */
void dp__term_paint (const dp_view_grid_t *now, const dp_view_grid_t *before,
                     dp_term_bytes_t *out);

/** Keys that are no character. */
enum
{
  DP_TERM_UP    = 256,
  DP_TERM_DOWN  = 257,
  DP_TERM_ENTER = 258,
  DP_TERM_LEFT  = 259,
  DP_TERM_RIGHT = 260
};

/** A terminal that shows the console. */
typedef struct dp_term dp_term_t;

/**
 * Take the terminal: its second screen, no cursor, and keys without Enter.
 * Ctrl+C stays the system's.
 *
 * @param at   Its path, or NULL for this program's own. Windows has only
 *             that.
 * @param say  Receives a sentence when it can't, DP_VIEW_SAY bytes.
 * @return The terminal, or NULL.
 */
dp_term_t *dp__term_open (const char *at, char *say);

/**
 * The window's size.
 *
 * @param t     The terminal.
 * @param rows  Receives its height, from 1.
 * @param cols  Receives its width, from 1.
 */
void dp__term_size (const dp_term_t *t, size_t *rows, size_t *cols);

/**
 * Show a screen. On Linux and macOS this never waits: while the terminal
 * takes nothing, the screen is not taken either, and a later one is. Some
 * take a screen in pieces, so call it every few ms, with the same one too.
 *
 * @param t  The terminal.
 * @param g  The screen.
 * @return 1 when it is on its way, or 0: call again.
 */
int dp__term_show (dp_term_t *t, const dp_view_grid_t *g);

/**
 * The next key pressed, without waiting for one.
 *
 * @param t  The terminal.
 * @return A character, one of the keys above, or 0.
 */
int dp__term_key (dp_term_t *t);

/**
 * Give the terminal back as it was.
 *
 * @param t        The terminal; freed.
 * @param limit_s  How long it may take nothing, seconds.
 * @return 0, or -1 when it took nothing for so long: then it has its keys
 *         back, and not its first screen.
 */
int dp__term_close (dp_term_t *t, double limit_s);

#endif /* CONSOLE_PRIVATE_H */
