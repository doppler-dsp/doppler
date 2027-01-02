/**
 * @file dp_live_core.c
 * @brief Live values: what is set, the message made of it, and the block that
 *        holds the latest one.
 *
 * The values are kept as the message's own JSON tree, so that a message is
 * that tree printed and nothing is copied between two forms. A setter walks a
 * short list of names and writes one number.
 */
#include "doppler/dp_live/dp_live_core.h"
#include "dp_live_private.h"

#include "cJSON.h"
#include "doppler/stream/stream.h" /* dp_header_t; no function of it */
#include "doppler/timing/timing_core.h"
#include "doppler/version.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A value sent as a mean: the readings since the last message. */
typedef struct
{
  cJSON *node;
  double sum;
  size_t n;
} mean_t;

/* The frames listed for one item. The rows are `rows`'s, newest first, and
   `pos` has where each was in the stream. */
typedef struct
{
  cJSON   *total, *rows; /* NULL until there is a list    */
  uint64_t seen;         /* the reader's last number      */
  uint64_t starts;       /* and how often it started again */
  uint64_t pos[DP_LIVE_FRAMES];
  size_t   n;
  size_t   bytes; /* the rows' text                */
} frames_t;

struct dp_live
{
  struct dp_live *root;   /* the live view; itself when this is no item */
  cJSON          *node;   /* the object its values go in                */
  const char     *prefix; /* an item's, in its node's name            */
  size_t          i;      /* an item's number                         */
  cJSON          *first;  /* the first value set here                 */
  cJSON          *next;   /* the one that is likely set next          */
  frames_t        frames; /* this one's last frames                   */

  /* The rest is the live view's alone. */
  dp_live_place_t  place;
  int              sends;     /* 0: opened to read                     */
  int              loud;      /* print what is wrong                   */
  char             say[1280]; /* why there is no file, or ""       */
  char             over[128]; /* why the last was not sent, or ""  */
  cJSON           *items;
  struct dp_live **item;
  size_t           n_item;
  mean_t          *mean;
  size_t           n_mean;
  size_t           next_mean; /* the one that is likely read next   */
  uint64_t         next_ns;   /* when a message is due, monotonic    */
  int              early;     /* dp__live_due() said 0 since the send */
  uint64_t         sequence;
  uint64_t         lost;    /* dp_live_lost()'s sum                */
  uint64_t         lost_ns; /* when the last were, monotonic       */
};

/* ── the block ────────────────────────────────────────────────────────── */

/*
 * One writer, any number of readers, and nobody waits. The counter is odd
 * while a message is written. A reader takes its copy and then looks at the
 * counter again: if that moved, the copy is thrown away.
 *
 * The order comes from the words themselves: each is stored with release and
 * loaded with acquire. So a reader that got any word of a new message also
 * sees that message's odd counter. A fence would do the same, but the thread
 * sanitizer doesn't know fences.
 */
void
dp__live_block_write (uint64_t *w, const uint64_t *message, size_t bytes)
{
  /* Odd already when a program was killed while it wrote. */
  const uint64_t odd
      = __atomic_load_n (&w[DP_LIVE_W_COUNT], __ATOMIC_RELAXED) | 1u;
  __atomic_store_n (&w[DP_LIVE_W_COUNT], odd, __ATOMIC_RELAXED);
  __atomic_store_n (&w[DP_LIVE_W_BYTES], (uint64_t)bytes, __ATOMIC_RELEASE);
  for (size_t k = 0; k < (bytes + 7u) / 8u; k++)
    __atomic_store_n (&w[DP_LIVE_W_DATA + k], message[k], __ATOMIC_RELEASE);
  __atomic_store_n (&w[DP_LIVE_W_COUNT], odd + 1u, __ATOMIC_RELEASE);
}

/* Bytes [from, from + n) of the message. */
static void
block_copy (const uint64_t *w, size_t from, unsigned char *out, size_t n)
{
  while (n)
    {
      const uint64_t v
          = __atomic_load_n (&w[DP_LIVE_W_DATA + from / 8u], __ATOMIC_ACQUIRE);
      const size_t at   = from % 8u;
      const size_t part = n < 8u - at ? n : 8u - at;
      memcpy (out, (const unsigned char *)&v + at, part);
      out += part;
      from += part;
      n -= part;
    }
}

/* The message from byte `from` on. `room` is what `out` holds. */
size_t
dp__live_block_read (const uint64_t *w, size_t from, void *out, size_t room)
{
  const uint64_t count
      = __atomic_load_n (&w[DP_LIVE_W_COUNT], __ATOMIC_ACQUIRE);
  const uint64_t bytes
      = __atomic_load_n (&w[DP_LIVE_W_BYTES], __ATOMIC_ACQUIRE);
  if (count == 0 || count & 1u || bytes > DP_LIVE_MAX_BYTES || bytes <= from
      || bytes - from > room || !out)
    return 0;
  block_copy (w, from, (unsigned char *)out, (size_t)bytes - from);
  return __atomic_load_n (&w[DP_LIVE_W_COUNT], __ATOMIC_RELAXED) == count
             ? (size_t)bytes - from
             : 0;
}

size_t
dp_live_read (const dp_live_t *live, void *out, size_t max_out)
{
  return dp__live_block_read (live->root->place.word, 0, out, max_out);
}

size_t
dp_live_read_json (const dp_live_t *live, char *out, size_t max_out)
{
  if (!out || !max_out)
    return 0;
  const size_t n = dp__live_block_read (
      live->root->place.word, sizeof (dp_header_t), out, max_out - 1u);
  out[n] = '\0';
  return n;
}

/* ── start and end ────────────────────────────────────────────────────── */

/* A problem, printed for a program that asked for that. */
static void
tell (const dp_live_t *live, const char *say)
{
  if (live->loud && say[0])
    fprintf (stderr, "%s\n", say);
}

static dp_live_t *
start (const char *where, int sends, const char **why)
{
  static const char *const NAME
      = "live view: give a name of letters, digits, '.', '-' and '_', or a "
        "path, which has a slash in it. nats:// is not there yet.";
  static const char *const FILE_
      = "live view: the file can't be opened, or is not a live view's of this "
        "release.";
  dp_live_t *live = (dp_live_t *)dp_xcalloc (1, sizeof *live);
  live->root      = live;
  live->sends     = sends;
  int bad         = 0;
  if (dp__live_place_open (&live->place, where, sends, live->say,
                           sizeof live->say, &bad)
      != 0)
    {
      if (bad || !sends)
        {
          if (why)
            *why = bad ? NAME : FILE_;
          free (live);
          return NULL;
        }
      live->place.word = (uint64_t *)dp_xcalloc (1, DP_LIVE_BLOCK_BYTES);
    }
  if (!sends)
    return live;

  /* The file may be one that another release made. */
  __atomic_store_n (&live->place.word[DP_LIVE_W_LAYOUT], DP_LIVE_LAYOUT,
                    __ATOMIC_RELEASE);
  live->node = cJSON_CreateObject ();
  if (!live->node
      || !cJSON_AddNumberToObject (live->node, "form", DP_LIVE_FORM)
      || !cJSON_AddStringToObject (live->node, "version", DP_DOPPLER_VERSION))
    {
      if (why)
        *why = "live view: out of memory.";
      live->sends = 0;
      dp_live_destroy (live);
      return NULL;
    }
  return live;
}

dp_live_t *
dp__live_create_why (const char *where, const char **why)
{
  return start (where, 1, why);
}

dp_live_t *
dp_live_create (const char *where)
{
  const char *why  = NULL;
  dp_live_t  *live = start (where, 1, &why);
  if (!live)
    {
      fprintf (stderr, "%s\n", why);
      return NULL;
    }
  live->loud = 1;
  tell (live, live->say);
  return live;
}

dp_live_t *
dp_live_open (const char *where, const char **why)
{
  return start (where, 0, why);
}

const char *
dp_live_problem (const dp_live_t *live)
{
  live = live->root;
  return live->over[0] ? live->over : live->say[0] ? live->say : NULL;
}

const char *
dp_live_path (const dp_live_t *live)
{
  return live->root->place.path;
}

/* ── values ───────────────────────────────────────────────────────────── */

dp_live_t *
dp_live_item (dp_live_t *live, const char *prefix, size_t i)
{
  live = live->root;
  if (!live->sends || !prefix || !*prefix)
    return NULL;
  const size_t len = strlen (prefix);
  /* Most often there is one kind of item, made in order: number i is there. */
  for (size_t k = 0; k <= live->n_item; k++)
    {
      const size_t j = k ? k - 1u : i;
      if (j < live->n_item && live->item[j]->i == i
          && !strncmp (live->item[j]->prefix, prefix, len)
          && live->item[j]->prefix[len] == '.')
        return live->item[j];
    }

  if (!live->items
      && !(live->items = cJSON_AddArrayToObject (live->node, "items")))
    return NULL;
  const size_t room = len + 24u;
  char        *name = (char *)dp_xmalloc (room);
  snprintf (name, room, "%s.%zu", prefix, i);
  cJSON *node = cJSON_CreateObject ();
  cJSON *said = node ? cJSON_AddStringToObject (node, "name", name) : NULL;
  free (name);
  if (!said || !cJSON_AddItemToArray (live->items, node))
    {
      cJSON_Delete (node);
      return NULL;
    }
  dp_live_t *at = (dp_live_t *)dp_xcalloc (1, sizeof *at);
  at->root      = live;
  at->node      = node;
  at->prefix    = said->valuestring;
  at->i         = i;
  live->item    = (dp_live_t **)dp_xreallocn (live->item, live->n_item + 1u,
                                              sizeof *live->item);
  live->item[live->n_item++] = at;
  return at;
}

/* The member of `o` whose name is the `n` characters at `name`. */
static cJSON *
member (const cJSON *o, const char *name, size_t n)
{
  cJSON *c = o->child;
  while (c && (strncmp (c->string, name, n) || c->string[n]))
    c = c->next;
  return c;
}

/* What holds other values, and is none. */
#define GROUP (cJSON_Object | cJSON_Array)

/* The value `name` belongs to, made if it is new. */
static int
value (dp_live_t *at, const char *name, cJSON **out)
{
  static const char *const MINE[]
      = { "form", "version", "items", "name", "ended" };
  if (!at->root->sends || !name)
    return DP_ERR_INVALID;
  /* A program sets its values in the same order after every push, so the one
     behind the last is looked at first. It costs a tenth of a search. */
  cJSON *c = at->next;
  if (c && !strcmp (c->string, name) && !(c->type & GROUP))
    {
      at->next = c->next ? c->next : at->first;
      *out     = c;
      return DP_OK;
    }
  for (size_t k = 0; k < sizeof MINE / sizeof *MINE; k++)
    {
      const size_t n = strlen (MINE[k]);
      if (!strncmp (name, MINE[k], n) && (!name[n] || name[n] == '.'))
        return DP_ERR_INVALID;
    }
  /* Every part is looked at before the first is made: a name that is refused
     leaves nothing behind. */
  for (const char *p = name;; p++)
    {
      const size_t n = strcspn (p, ".");
      if (!n)
        return DP_ERR_INVALID;
      p += n;
      if (!*p)
        break;
    }

  cJSON *o = at->node;
  for (;;)
    {
      const size_t n    = strcspn (name, ".");
      const int    last = !name[n];
      c                 = member (o, name, n);
      if (c && (cJSON_IsArray (c) || cJSON_IsObject (c) == last))
        return DP_ERR_INVALID; /* a group's name, or a name in a value */
      if (!c)
        {
          char *own = (char *)dp_xmalloc (n + 1u);
          memcpy (own, name, n);
          own[n] = '\0';
          c      = last ? cJSON_AddNullToObject (o, own)
                        : cJSON_AddObjectToObject (o, own);
          free (own);
          if (!c)
            return DP_ERR_MEMORY;
        }
      if (last)
        {
          if (o == at->node)
            {
              at->first = at->first ? at->first : c;
              at->next  = c->next ? c->next : at->first;
            }
          *out = c;
          return DP_OK;
        }
      o = c;
      name += n + 1u;
    }
}

static void
put (cJSON *c, double v)
{
  if (isfinite (v))
    {
      c->type = cJSON_Number;
      cJSON_SetNumberValue (c, v);
    }
  else
    c->type = cJSON_NULL;
}

int
dp_live_set (dp_live_t *at, const char *name, double v)
{
  cJSON    *c  = NULL;
  const int rc = value (at, name, &c);
  if (rc == DP_OK)
    put (c, v);
  return rc;
}

int
dp__live_set_mean (dp_live_t *at, const char *name, double reading)
{
  cJSON    *c  = NULL;
  const int rc = value (at, name, &c);
  if (rc != DP_OK)
    return rc;
  dp_live_t *live = at->root;
  size_t     k    = live->next_mean;
  if (k >= live->n_mean || live->mean[k].node != c)
    for (k = 0; k < live->n_mean && live->mean[k].node != c;)
      k++;
  if (k == live->n_mean)
    {
      live->mean
          = (mean_t *)dp_xreallocn (live->mean, k + 1u, sizeof *live->mean);
      live->mean[live->n_mean++] = (mean_t){ c, 0.0, 0u };
    }
  /* There was no value to read, or there is one again: start over. */
  mean_t *m = &live->mean[k];
  if (!isfinite (reading) || !isfinite (m->sum))
    *m = (mean_t){ c, 0.0, 0u };
  m->sum += reading;
  m->n++;
  live->next_mean = k + 1u < live->n_mean ? k + 1u : 0u;
  return DP_OK;
}

int
dp_live_set_text (dp_live_t *at, const char *name, const char *text)
{
  cJSON    *c  = NULL;
  const int rc = value (at, name, &c);
  if (rc != DP_OK)
    return rc;
  if (!text)
    {
      c->type = cJSON_NULL;
      return DP_OK;
    }
  /* A text stays in its node while the value is null or a number. */
  if (!c->valuestring || strcmp (c->valuestring, text))
    {
      const size_t n   = strlen (text) + 1u;
      char        *own = (char *)cJSON_malloc (n);
      if (!own)
        return DP_ERR_MEMORY;
      memcpy (own, text, n);
      cJSON_free (c->valuestring);
      c->valuestring = own;
    }
  c->type = cJSON_String;
  return DP_OK;
}

int
dp_live_set_speed (dp_live_t *at, double ns, double fs)
{
  const int rc = dp_live_set (at, "speed", ns > 0.0 ? 1e3 / ns : NAN);
  return rc != DP_OK ? rc : dp_live_set (at, "sample_rate", fs / 1e6);
}

int
dp_live_lost (dp_live_t *live, uint64_t n)
{
  live = live->root;
  if (live->sends && n)
    {
      live->lost += n;
      live->lost_ns = dp_mono_ns ();
    }
  const int rc = dp_live_set (live, "input.lost", (double)live->lost);
  /* The seconds are the message's to fill in: they go on by themselves. */
  return rc != DP_OK ? rc : dp_live_set (live, "input.lost_ago", NAN);
}

int
dp_live_behind (dp_live_t *live, double seconds)
{
  return dp_live_set (live->root, "input.behind", seconds);
}

/* ── a frame's fields ─────────────────────────────────────────────────── */

/* `n` bits, most significant first, as hexadecimal digits. */
static void
hex (const uint8_t *bits, size_t n, char *out)
{
  unsigned v = 0;
  for (size_t k = 0; k < n; k++)
    {
      v = v << 1 | (bits[k] & 1u);
      if ((n - 1u - k) % 4u == 0)
        {
          *out++ = "0123456789abcdef"[v];
          v      = 0;
        }
    }
  *out = '\0';
}

int
dp__live_set_frame (dp_live_t *at, const dp_wfm_frame_desc_t *frame,
                    const uint8_t *bits, size_t n_bits)
{
  dp_wfm_frame_desc_t        d = *frame;
  dp_wfm_frame_desc_layout_t l;
  double                     octets = NAN;
  int                        known  = dp_wfm_frame_desc_layout (&d, &l) == 0;
  int                        rc     = known ? DP_OK : DP_ERR_INVALID;

  /* A length field says how long this one is. It is ahead of what it counts,
     or the receiver could not have found the frame's end. */
  for (unsigned f = 0; known && bits && f < d.n_fields; f++)
    if (d.field[f].count_fields)
      {
        uint64_t v = 0;
        if (l.field_off[f] + l.field_bits[f] > n_bits)
          known = 0;
        for (size_t k = 0; known && k < l.field_bits[f]; k++)
          v = v << 1 | (bits[l.field_off[f] + k] & 1u);
        known = known && dp_wfm_frame_desc_resize (&d, v, NULL) == 0
                && dp_wfm_frame_desc_layout (&d, &l) == 0;
        const double unit = d.field[f].count_unit ? d.field[f].count_unit : 1u;
        octets            = ((double)v - d.field[f].count_offset) * unit / 8.0;
        break;
      }
  if (bits && (!known || l.frame_bits != n_bits))
    {
      bits = NULL;
      rc   = DP_ERR_INVALID;
    }
  if (!bits)
    octets = NAN;
  else if (!isfinite (octets))
    octets = (double)n_bits / 8.0;

  for (unsigned f = 0; f < d.n_fields; f++)
    {
      char name[sizeof "frame." + DP_WFM_FRAME_NAME_MAX];
      int  one;
      if (!d.field[f].name[0])
        continue;
      snprintf (name, sizeof name, "frame.%.*s", DP_WFM_FRAME_NAME_MAX,
                d.field[f].name);
      if (!bits)
        one = dp_live_set (at, name, NAN);
      else if (l.field_bits[f] <= 32u)
        {
          uint64_t v = 0;
          for (size_t k = 0; k < l.field_bits[f]; k++)
            v = v << 1 | (bits[l.field_off[f] + k] & 1u);
          one = dp_live_set (at, name, (double)v);
        }
      else
        {
          char *text = (char *)dp_xmalloc (l.field_bits[f] / 4u + 2u);
          hex (bits + l.field_off[f], l.field_bits[f], text);
          one = dp_live_set_text (at, name, text);
          free (text);
        }
      if (rc == DP_OK)
        rc = one;
    }
  const int one = dp_live_set (at, "frame.octets", octets);
  return rc != DP_OK ? rc : one;
}

/* ── the list of frames ───────────────────────────────────────────────── */

static const char NUMBER[] = "{\"number\":";

/* The oldest row goes. */
static void
drop_oldest (frames_t *f)
{
  f->n--;
  f->bytes -= strlen (cJSON_GetArrayItem (f->rows, (int)f->n)->valuestring);
  cJSON_DeleteItemFromArray (f->rows, (int)f->n);
}

static void
clear_list (frames_t *f)
{
  while (f->n)
    drop_oldest (f);
  cJSON_SetNumberValue (f->total, 0.0);
}

/* Every list as short as it has to be for all of them to have room. */
static void
make_room (dp_live_t *live)
{
  const size_t each = DP_LIVE_FRAMES_BYTES / (live->n_item + 1u);
  size_t       all  = live->frames.bytes;
  for (size_t k = 0; k < live->n_item; k++)
    all += live->item[k]->frames.bytes;
  for (size_t k = 0; all > DP_LIVE_FRAMES_BYTES && k <= live->n_item; k++)
    {
      frames_t *f = k ? &live->item[k - 1u]->frames : &live->frames;
      while (f->n > 1 && f->bytes > each)
        {
          all -= f->bytes;
          drop_oldest (f);
          all += f->bytes;
        }
    }
}

/* Row `k` says another number. */
static int
renumber (frames_t *f, size_t k, double number)
{
  cJSON       *row  = cJSON_GetArrayItem (f->rows, (int)k);
  const char  *rest = strchr (row->valuestring, ',');
  const size_t room = strlen (rest) + sizeof NUMBER + 24u;
  char        *text = (char *)cJSON_malloc (room);
  if (!text)
    return DP_ERR_MEMORY;
  f->bytes -= strlen (row->valuestring);
  f->bytes += (size_t)snprintf (text, room, "%s%.0f%s", NUMBER, number, rest);
  cJSON_free (row->valuestring);
  row->valuestring = text;
  return DP_OK;
}

/* One frame. Its sequence number is the `seq_bits` bits from `seq_at` on. */
static int
list_one (frames_t *f, const dp__frame_told_t *t, size_t seq_at,
          size_t seq_bits)
{
  const double total = f->total->valuedouble + 1.0;
  size_t       k     = 0;
  while (k < f->n && f->pos[k] > t->at)
    k++;
  cJSON_SetNumberValue (f->total, total);
  for (size_t i = 0; i < k; i++)
    if (renumber (f, i, total - (double)i) != DP_OK)
      return DP_ERR_MEMORY;
  if (k == DP_LIVE_FRAMES || !t->bits)
    return DP_OK; /* older than all that are listed: counted */

  const size_t n    = t->n_bits - t->lead;
  const size_t room = n / 4u + 128u;
  char        *text = (char *)dp_xmalloc (room);
  int          at
      = snprintf (text, room, "%s%.0f,\"check\":%s", NUMBER, total - (double)k,
                  t->check > 0   ? "\"ok\""
                  : t->check < 0 ? "null"
                                 : "\"bad\"");
  if (seq_bits && seq_at + seq_bits <= t->n_bits)
    {
      uint32_t v = 0;
      for (size_t b = 0; b < seq_bits; b++)
        v = v << 1 | (t->bits[seq_at + b] & 1u);
      at += snprintf (text + at, room - (size_t)at, ",\"seq\":%lu",
                      (unsigned long)v);
    }
  else if (seq_bits)
    at += snprintf (text + at, room - (size_t)at, ",\"seq\":null");
  at += snprintf (text + at, room - (size_t)at, ",\"bits\":\"");
  hex (t->bits + t->lead, n, text + at);
  strcat (text + at, "\"}");
  cJSON *row = cJSON_CreateRaw (text);
  free (text);
  if (!row || !cJSON_InsertItemInArray (f->rows, (int)k, row))
    {
      cJSON_Delete (row);
      return DP_ERR_MEMORY;
    }
  if (f->n == DP_LIVE_FRAMES)
    {
      f->bytes -= strlen (
          cJSON_GetArrayItem (f->rows, (int)DP_LIVE_FRAMES)->valuestring);
      cJSON_DeleteItemFromArray (f->rows, (int)DP_LIVE_FRAMES);
      f->n--;
    }
  memmove (f->pos + k + 1, f->pos + k, (f->n - k) * sizeof *f->pos);
  f->pos[k] = t->at;
  f->n++;
  f->bytes += strlen (row->valuestring);
  return DP_OK;
}

int
dp__live_list_frames (dp_live_t *at, const dp_frame_reader_state_t *reader)
{
  frames_t *f = &at->frames;
  if (!reader)
    return f->rows ? DP_OK : dp_live_set (at, "frames", NAN);
  const uint64_t last   = dp__frame_reader_told_last (reader);
  const uint64_t starts = dp__frame_reader_told_starts (reader);
  if (f->rows && last == f->seen && starts == f->starts)
    return DP_OK;
  if (!at->root->sends)
    return DP_ERR_INVALID;
  if (!f->rows)
    {
      if (member (at->node, "frames", 6))
        return DP_ERR_INVALID;
      cJSON *o = cJSON_AddObjectToObject (at->node, "frames");
      f->total = o ? cJSON_AddNumberToObject (o, "total", 0.0) : NULL;
      f->rows  = f->total ? cJSON_AddArrayToObject (o, "rows") : NULL;
      if (!f->rows)
        return DP_ERR_MEMORY;
    }
  if (starts != f->starts)
    clear_list (f);
  f->starts = starts;

  const int seq = dp_wfm_frame_field_index (&reader->d, "seq");
  dp_wfm_frame_desc_layout_t l;
  /* Ahead of the data its place is the same in a frame of any length. */
  const int has
      = seq >= 0 && dp_wfm_frame_desc_layout (&reader->d, &l) == 0
        && l.field_bits[seq] <= 32u
        && (reader->count < 0 || reader->data < 0 || seq < reader->data);
  dp__frame_told_t t;
  int              rc = DP_OK;
  for (size_t i = 0; rc == DP_OK && dp__frame_reader_told (reader, i, &t); i++)
    rc = list_one (f, &t, has ? l.field_off[seq] : 0u,
                   has ? l.field_bits[seq] : 0u);
  f->seen = last;
  make_room (at->root);
  return rc;
}

/* ── the message ──────────────────────────────────────────────────────── */

int
dp__live_send_now (dp_live_t *live)
{
  const uint64_t now_ns = dp_mono_ns ();
  live->next_ns         = now_ns + (uint64_t)(DP_LIVE_PERIOD_S * 1e9);
  live->early           = 0;
  for (size_t k = 0; k < live->n_mean; k++)
    if (live->mean[k].n)
      {
        mean_t *m = &live->mean[k];
        put (m->node, m->sum / (double)m->n);
        m->sum = 0.0;
        m->n   = 0;
      }
  if (live->lost)
    (void)dp_live_set (live, "input.lost_ago",
                       (double)(now_ns - live->lost_ns) * 1e-9);

  char *text = cJSON_PrintUnformatted (live->node);
  if (!text)
    return DP_ERR_MEMORY;
  const size_t n     = strlen (text);
  const size_t bytes = sizeof (dp_header_t) + n;
  if (bytes > DP_LIVE_MAX_BYTES)
    {
      cJSON_free (text);
      const int first = !live->over[0];
      snprintf (live->over, sizeof live->over,
                "live view: a message of %zu bytes is over the limit of %u, "
                "and is not sent.",
                bytes, DP_LIVE_MAX_BYTES);
      if (first)
        tell (live, live->over);
      return DP_ERR_TOO_LARGE;
    }

  dp_header_t h;
  memset (&h, 0, sizeof h);
  h.magic = DP_STREAM_MAGIC;
  memcpy (h.data_rep,
          __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? DP_REP_LE : DP_REP_BE,
          sizeof h.data_rep);
  h.kind          = (uint16_t)DP_KIND_VALUES;
  h.version       = DP_WIRE_VERSION;
  h.payload_bytes = (uint32_t)n;
  h.sequence      = live->sequence++;
  h.timestamp_ns  = dp_real_ns ();
  h.num_samples   = 1;

  uint64_t *message = (uint64_t *)dp_xcalloc ((bytes + 7u) / 8u, 8u);
  memcpy (message, &h, sizeof h);
  memcpy ((char *)message + sizeof h, text, n);
  dp__live_block_write (live->place.word, message, bytes);
  free (message);
  cJSON_free (text);
  live->over[0] = '\0';
  return DP_OK;
}

int
dp__live_due (dp_live_t *live)
{
  live = live->root;
  if (live->sends && dp_mono_ns () >= live->next_ns)
    return 1;
  live->early = 1;
  return 0;
}

void
dp_live_make_due (dp_live_t *live)
{
  live->root->next_ns = 0;
  live->root->early   = 0;
}

int
dp_live_send (dp_live_t *live)
{
  live = live->root;
  if (!live->sends)
    return DP_ERR_INVALID;
  const int early = live->early;
  live->early     = 0;
  if (early || dp_mono_ns () < live->next_ns)
    return DP_OK;
  return dp__live_send_now (live);
}

void
dp_live_destroy (dp_live_t *live)
{
  if (!live)
    return;
  live = live->root;
  if (live->sends)
    {
      (void)cJSON_AddTrueToObject (live->node, "ended");
      (void)dp__live_send_now (live);
    }
  cJSON_Delete (live->node);
  for (size_t k = 0; k < live->n_item; k++)
    free (live->item[k]);
  free (live->item);
  free (live->mean);
  dp__live_place_close (&live->place);
  free (live);
}
