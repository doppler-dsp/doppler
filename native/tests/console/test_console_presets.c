/**
 * @file test_console_presets.c
 * @brief Every preset against what its receivers really send, and the
 *        console's source against every name they use.
 *
 * A preset is a file of names, and a receiver sends names: nothing but this
 * holds the two together. The console knows neither, so that a new receiver
 * needs a preset and no change in it.
 */
#include "console_private.h"
#include "doppler/dp_live/dp_live_async_dsss.h"
#include "dp_live_test.h"

#define FS DP_CCSDS_415_FS
#define FC DP_CCSDS_415_FC_LO
#define PUSH 65536u

static char say[DP_VIEW_SAY];

/* What a program adds to its receivers' values. Each is behind a mark in the
   presets, since not every program has it. */
static void
program_values (dp_live_t *v)
{
  DP_CHECK (!dp_live_set (v, "elapsed", 1.0)
            && !dp_live_set (v, "length", 2.0));
  DP_CHECK (!dp_live_set_speed (v, 2.0, FS));
  DP_CHECK (!dp_live_lost (v, 1284) && !dp_live_behind (v, 0.5));
}

/* The message of one receiver, or of a pool of two, with one good frame read.
   The caller frees it. */
static cJSON *
async_dsss (int pool)
{
  static uint8_t code[DP_CCSDS_415_SF];
  static char    text[DP_LIVE_MAX_BYTES];
  dp_live_sent_t s;
  dp_air_t       air;
  dp_dsss_gold_1023 (code);
  if (dp_live_sent_make (&s, 8u, 16u, 21u))
    return NULL;
  dp_air_emitter_t em = dp_live_emitter (&s, code, FC, 300.0, 0.01, 8u);
  float _Complex  *x  = (float _Complex *)malloc (PUSH * sizeof *x);
  float _Complex  *y  = (float _Complex *)malloc (PUSH * sizeof *y);
  dp_live_t       *v  = dp__live_create_why ("/no/such/place", NULL);
  dp_async_dsss_receiver_state_t *rx
      = pool ? NULL : dp_s415_rx_shipped (code, FC, FS, true);
  dp_async_dsss_pool_state_t *p
      = pool ? dp_s415_pool (code, FC, 2, 0.1, 0) : NULL;
  size_t good = 0;
  if (x && y && v && (rx || p)
      && dp_air_init (&air, &em, 1, FS, em.cn0_dbhz, 417u, PUSH))
    {
      for (size_t at = 0; !good && (double)at < 2.0 * FS; at += PUSH)
        {
          if (!dp_air_next (&air, x, PUSH))
            break;
          if (rx)
            (void)dp_async_dsss_receiver_steps (rx, x, PUSH, y, PUSH);
          else
            (void)dp_async_dsss_pool_push (p, x, PUSH);
          dp_live_make_due (v);
          if (rx)
            dp_async_dsss_receiver_live (rx, v);
          else
            dp_async_dsss_pool_live (p, v);
          for (size_t i = 0; i < (p ? 2u : 1u); i++)
            good += dp_async_dsss_receiver_get_good_frames (p ? p->rx[i] : rx);
        }
      program_values (v);
      DP_CHECK (dp__live_send_now (v) == DP_OK);
      (void)dp_live_read_json (v, text, sizeof text);
      dp_air_free (&air);
    }
  DP_CHECK_MSG (good > 0, "a good frame was read");
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_pool_destroy (p);
  dp_live_destroy (v);
  dp_live_sent_free (&s);
  free (x);
  free (y);
  return good ? cJSON_Parse (text) : NULL;
}

/* Which receivers a preset is for. A new preset gets a line here. */
static const struct
{
  const char *preset;
  cJSON *(*message) (int which);
  int which;
} FOR[] = {
  { "async", async_dsss, 0 },
  { "async", async_dsss, 1 },
  { "ccsds415", async_dsss, 0 },
  { "ccsds415", async_dsss, 1 },
};
#define N_FOR (sizeof FOR / sizeof *FOR)

/* The item with a frame: the one that holds the signal. */
static const cJSON *
busy (const cJSON *m)
{
  const cJSON *i;
  cJSON_ArrayForEach (i, cJSON_GetObjectItem (m, "items"))
  {
    if (cJSON_IsNumber (cJSON_GetObjectItem (i, "passed"))
        && cJSON_GetObjectItem (i, "passed")->valuedouble > 0.0)
      return i;
  }
  return NULL;
}

/* A line shows a value, and nothing is wrong with it. */
static void
line_shows (const dp_view_t *v, const dp_view_line_t *l, const cJSON *m,
            const cJSON *item)
{
  static dp_view_shown_t out;
  if (l->all)
    {
      const cJSON *g
          = cJSON_GetObjectItemCaseSensitive (item, l->part[0].text);
      if (!g)
        g = cJSON_GetObjectItemCaseSensitive (m, l->part[0].text);
      DP_CHECK_MSG (cJSON_IsObject (g) && g->child, l->part[0].text);
      return;
    }
  say[0] = 0;
  DP_CHECK_MSG (dp__view_show (v, l, m, item, &out, say), v->name);
  DP_CHECK_MSG (!say[0], say);
  DP_CHECK_MSG (!out.none && !strstr (out.text, DP_VIEW_NONE), out.text);
}

static void
panel_shows (const dp_view_t *v, const dp_view_panel_t *p, const cJSON *m,
             const cJSON *item)
{
  if (p->each)
    {
      /* Its lines are of a row, and no longer of the receiver. */
      const cJSON *l = dp__view_list (m, item, p->each);
      item           = cJSON_GetArrayItem (cJSON_GetObjectItem (l, "rows"), 0);
      DP_CHECK_MSG (item, p->each);
      if (!item)
        return;
    }
  for (size_t i = 0; i < p->n; i++)
    line_shows (v, &p->line[i], m, item);
}

static int
every_preset (cJSON *const *message)
{
  for (size_t k = 0;; k++)
    {
      const char *name = dp__view_preset_name (k);
      if (!name)
        break;
      size_t met = 0;
      char   where[80];
      snprintf (where, sizeof where, "preset:%s", name);
      dp_view_t *v = dp__view_load (where, say);
      DP_REQUIRE_MSG (v, say);
      for (size_t i = 0; i < N_FOR; i++)
        {
          if (strcmp (FOR[i].preset, name))
            continue;
          met++;
          const cJSON *m = message[i], *item = busy (m);
          line_shows (v, &v->title, m, item);
          panel_shows (v, &v->bottom, m, item);
          panel_shows (v, &v->warning, m, item);
          for (size_t p = 0; p < v->n_panel; p++)
            panel_shows (v, &v->panel[p], m, item);
          if (item)
            panel_shows (v, &v->list, m, item);
          for (size_t r = 0; r < v->n_rule; r++)
            {
              /* A receiver's value, or one of a list's rows. */
              const cJSON *is = dp__view_value (m, item, v->rule[r].name);
              for (size_t p = 0; !is && p < v->n_panel; p++)
                if (v->panel[p].each)
                  is = dp__view_value (
                      NULL,
                      cJSON_GetArrayItem (
                          cJSON_GetObjectItem (
                              dp__view_list (m, item, v->panel[p].each),
                              "rows"),
                          0),
                      v->rule[r].name);
              DP_CHECK_MSG (is, v->rule[r].name);
            }
        }
      DP_CHECK_MSG (met, name); /* its receivers are in the table above */
      dp__view_free (v);
    }
  return 0;
}

/* A file of the console's source, its comments taken out. */
static char *
source (const char *name)
{
  char path[1024];
  snprintf (path, sizeof path, "%s/%s", CONSOLE_SOURCE, name);
  FILE *f = fopen (path, "rb");
  if (!f)
    return NULL;
  static char text[1 << 18];
  size_t      n = fread (text, 1, sizeof text - 1u, f), to = 0;
  fclose (f);
  for (size_t i = 0; i < n; i++)
    {
      if (text[i] == '/' && text[i + 1] == '*')
        {
          const char *end = strstr (text + i, "*/");
          i               = end ? (size_t)(end - text) + 1u : n;
          continue;
        }
      text[to++] = text[i];
    }
  text[to] = 0;
  return text;
}

/* No name of `o`, and none in its groups, is a text in `code`. */
static size_t
no_name (const cJSON *o, const char *code, const char *file)
{
  /* What every message has: dp_live's own (dp_live_set()), and what every
     list in one has (dp__view_list()). */
  static const char *const OWN[]
      = { "form", "version", "items", "name", "ended", "total", "rows" };
  size_t       n = 0;
  const cJSON *c;
  cJSON_ArrayForEach (c, o)
  {
    int own = !c->string;
    for (size_t k = 0; !own && k < sizeof OWN / sizeof *OWN; k++)
      own = !strcmp (c->string, OWN[k]);
    if (!own)
      {
        char text[128], what[256];
        snprintf (text, sizeof text, "\"%s\"", c->string);
        snprintf (what, sizeof what, "%s knows %s", file, text);
        DP_CHECK_MSG (!strstr (code, text), what);
        n++;
      }
    n += no_name (c, code, file);
  }
  return n;
}

static int
no_receiver_in_the_source (cJSON *const *message)
{
  static const char *const FILES[]
      = { "console_view.c", "console_value.c", "console_draw.c",
          "console_term.c", "console_core.c" };
  for (size_t f = 0; f < sizeof FILES / sizeof *FILES; f++)
    {
      const char *code = source (FILES[f]);
      DP_REQUIRE_MSG (code && strstr (code, "#include"), FILES[f]);
      for (size_t i = 0; i < N_FOR; i++)
        DP_CHECK (no_name (message[i], code, FILES[f]) > 15);
    }
  return 0;
}

int
main (void)
{
  cJSON *message[N_FOR];
  for (size_t i = 0; i < N_FOR; i++)
    {
      message[i] = FOR[i].message (FOR[i].which);
      DP_REQUIRE_MSG (message[i], FOR[i].preset);
    }
  if (every_preset (message))
    return 1;
  /* What only a program knows is no receiver's. */
  static const char *const PROGRAM[]
      = { "elapsed", "length", "input", "speed", "sample_rate" };
  for (size_t i = 0; i < N_FOR; i++)
    for (size_t k = 0; k < sizeof PROGRAM / sizeof *PROGRAM; k++)
      cJSON_DeleteItemFromObject (message[i], PROGRAM[k]);
  if (no_receiver_in_the_source (message))
    return 1;
  for (size_t i = 0; i < N_FOR; i++)
    cJSON_Delete (message[i]);
  DP_TEST_END ("test_console_presets");
}
