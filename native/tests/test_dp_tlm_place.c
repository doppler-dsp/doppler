/* dp_tlm_place_test.h can fail: an object with one fault at a time, and the
   claim that names it. */
#include "dp_tlm_place_test.h"

enum
{
  RIGHT,
  AT_THE_BLOCK,       /* the event is put on the block's first sample */
  UNCOUNTED,          /* the block is never numbered                  */
  RESET_KEEPS,        /* a reset starts nothing over                  */
  RESTORE_KEEPS,      /* nor does a restore                           */
  REFUSAL_RESTARTS,   /* a refused blob starts the events over        */
  TAKES_ANY_ENABLE,   /* an enable never issued is taken as 0         */
  VALUE_OF_THE_BLOCK, /* a value depends on how the input was cut     */
  SHORT_BLOCKS_ONLY,  /* wrong in blocks of some lengths and not all  */
  NEVER_ON_THE_BLOCK, /* makes its own enable when told the block's   */
  FULL_ROWS_LOSE_ONE, /* the 64th event, on a block's last input      */
  ASKS_LATE,          /* what is due is made one event late           */
  PASSES_A_CHANGE,    /* on change, one value in five is not reported */
  FAULTS
};

static int fault;

/* Reports the running sum every fifth sample. */
typedef struct
{
  float          sum;
  size_t         k;
  dp_tlm_t      *t;
  dp_tlm_event_t ev;
  int            id;
} toy_t;

static int
toy_set_telemetry_on (toy_t *o, dp_tlm_t *t, const char *p, uint32_t decim,
                      int enable)
{
  o->t = NULL;
  if (!t)
    return DP_OK;
  dp_tlm_event_t ev;
  if (fault == NEVER_ON_THE_BLOCK && enable == 0)
    enable = DP_TLM_OWN;
  int en = dp_tlm_event_attach (&ev, t, enable, p, "s");
  if (en < 0 && fault == TAKES_ANY_ENABLE)
    en = dp_tlm_event_attach (&ev, t, 0, p, "s");
  if (en < 0)
    return DP_ERR_INVALID;
  o->id = dp_tlm_probe_on (t, "p.sum", decim, en);
  o->ev = ev;
  o->t  = t;
  return DP_OK;
}

static size_t
toy_steps (toy_t *o, const float _Complex *x, size_t n, float _Complex *out,
           size_t max_out)
{
  (void)out;
  (void)max_out;
  if (o->t && fault != UNCOUNTED)
    dp_tlm_event_take (o->t, &o->ev, n);
  for (size_t i = 0; i < n; i++)
    {
      o->sum += crealf (x[i]);
      if (++o->k % 5 || !o->t)
        continue;
      size_t at = i;
      if (fault == AT_THE_BLOCK
          || (fault == SHORT_BLOCKS_ONLY && n > 1 && n < 999))
        at = 0;
      if (fault == FULL_ROWS_LOSE_ONE && i == n - 1 && n == 5 * DP_TLM_ROWS)
        continue;
      if (fault == ASKS_LATE && i >= 5
          && !dp_tlm_rows_due (o->t, &o->ev, i - 5))
        continue;
      uint32_t sampler = 0;
      (void)dp_tlm_cadence (o->t, o->id, &sampler);
      if (fault == PASSES_A_CHANGE && sampler == DP_TLM_CHANGE
          && o->k % 25 == 0)
        continue;
      const int32_t id = o->id;
      const double  v  = fault == VALUE_OF_THE_BLOCK ? (double)n : o->sum;
      dp_tlm_events (o->t, &o->ev, &id, 1, &at, &v, 1);
    }
  return 0;
}

static void
toy_reset (toy_t *o)
{
  o->sum = 0.0f;
  o->k   = 0;
  if (fault != RESET_KEEPS)
    dp_tlm_event_restart (o->t, &o->ev);
}

static size_t
toy_state_bytes (const toy_t *o)
{
  return 1 + sizeof o->sum + sizeof o->k;
}

static void
toy_get_state (const toy_t *o, void *blob)
{
  char *b = blob;
  b[0]    = 'T';
  memcpy (b + 1, &o->sum, sizeof o->sum);
  memcpy (b + 1 + sizeof o->sum, &o->k, sizeof o->k);
}

static int
toy_set_state (toy_t *o, const void *blob)
{
  const char *b  = blob;
  const int   ok = b[0] == 'T';
  if (ok)
    {
      memcpy (&o->sum, b + 1, sizeof o->sum);
      memcpy (&o->k, b + 1 + sizeof o->sum, sizeof o->k);
    }
  if (ok ? fault != RESTORE_KEEPS : fault == REFUSAL_RESTARTS)
    dp_tlm_event_restart (o->t, &o->ev);
  return ok ? DP_OK : DP_ERR_INVALID;
}

DP_TLM_PLACE_OPS (toy, toy_t)

int
main (void)
{
  static const char *const names[FAULTS] = {
    [AT_THE_BLOCK]       = "one block after a restore",
    [UNCOUNTED]          = "a record is on the sample",
    [RESET_KEEPS]        = "a reset and a restore",
    [RESTORE_KEEPS]      = "a reset and a restore",
    [REFUSAL_RESTARTS]   = "a refused blob",
    [TAKES_ANY_ENABLE]   = "an enable never issued",
    [VALUE_OF_THE_BLOCK] = "one block after a restore",
    [SHORT_BLOCKS_ONLY]  = "uneven blocks after a reset",
    [NEVER_ON_THE_BLOCK] = "on the block's enable",
    [FULL_ROWS_LOSE_ONE] = "full rows",
    [ASKS_LATE]          = "a slow watch",
    [PASSES_A_CHANGE]    = "a value on change",
  };
  float _Complex x[1000];
  for (int i = 0; i < 1000; i++)
    x[i] = (float)(i % 13);
  for (fault = RIGHT; fault < FAULTS; fault++)
    {
      toy_t       o   = { 0 };
      const char *why = dp_tlm_place_broken (&toy_place, &o, x, 1000);
      printf ("fault %d: %s\n", fault, why ? why : "every claim holds");
      if (fault == RIGHT)
        DP_CHECK (why == NULL);
      else
        DP_CHECK (why
                  && strncmp (why, names[fault], strlen (names[fault])) == 0);
    }
  /* An input that makes no event is refused, not passed. */
  fault         = RIGHT;
  toy_t       o = { 0 };
  const char *why_few;
  DP_CHECK (dp_tlm_place_broken (&toy_place, &o, x, 4) != NULL);
  /* So is one that does not fill the rows twice. */
  toy_t few = { 0 };
  why_few   = dp_tlm_place_broken (&toy_place, &few, x, 600);
  DP_CHECK (why_few && strncmp (why_few, "the input makes events", 22) == 0);
  DP_TEST_END ("test_dp_tlm_place");
}
