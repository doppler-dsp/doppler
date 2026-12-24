/* lock_combine -- the sizing, the report, the refusals and the live answer.
 *
 * What the counts give against flags that really drop is counted by
 * native/validation/lock_combine_verify.c, with its own wrong cases.
 */
#include "doppler/detection/detection_core.h"
#include "doppler/lock_combine/lock_combine_core.h"
#include "dp_test.h"
#include <math.h>
#include <string.h>

/* The design page's three flags, in samples at 1 MHz. */
static void
three (dp_lockdet_state_t d[3], dp_lock_flag_t f[3])
{
  const double interval[3] = { 7000.0, 11000.0, 44000.0 };
  memset (d, 0, 3 * sizeof *d);
  for (int i = 0; i < 3; i++)
    {
      dp_lockdet_init (&d[i], 1.0, 1.0, 1, 1);
      DP_CHECK (dp_lockdet_set_rates (&d[i], interval[i], 0.01, 1e-3)
                == DP_OK);
      f[i] = (dp_lock_flag_t){ &d[i], 1e6 };
    }
}

int
main (void)
{
  dp_lockdet_state_t d[3];
  dp_lock_flag_t     f[3];

  /* The page's worked example, count for count. */
  {
    three (d, f);
    d[1].locked        = 1;
    d[1].cnt           = 1;
    dp_lock_report_t r = dp_lock_combine_size (f, 3, NULL);
    DP_REQUIRE (r.status == DP_OK);
    DP_CHECK (d[0].n_down == 5 && d[1].n_down == 5 && d[2].n_down == 4);
    DP_CHECK (d[0].n_up == 3 && d[1].n_up == 3 && d[2].n_up == 3);
    DP_CHECK (d[1].locked == 1); /* sizing is not a drop */
    DP_CHECK (d[1].cnt == 0);
    DP_CHECK (d[0].interval == 7000.0 && d[0].up_thresh == 1.0);

    DP_CHECK (r.drop_chance <= DP_LOCK_COMBINE_DROP);
    DP_CHECK_NEAR (r.drop_chance, 1.5e-4, 0.05e-4);
    DP_CHECK_NEAR (r.drop_gap, 4.0e6, 0.1e6);
    DP_CHECK_NEAR (r.loss_time, 0.035, 0.001); /* code: 5 x 7 ms */
    /* Three in a row at 1 % misses, on the 44 ms flag. */
    DP_CHECK_NEAR (r.declare_time, 0.044 * dp_det_verify_delay (0.99, 3),
                   1e-12);

    /* One flag short is over the budget: the counts are the smallest. */
    for (int i = 0; i < 3; i++)
      {
        dp_lockdet_state_t less = d[i];
        dp_lock_flag_t     one  = { &less, 1e6 };
        less.n_down--;
        DP_CHECK (dp_lock_combine_report (&one, 1, 0.0).drop_chance
                  > DP_LOCK_COMBINE_DROP / 3.0);
        less = d[i];
        DP_CHECK (dp_lock_combine_report (&one, 1, 0.0).declare_chance
                  <= DP_LOCK_COMBINE_DECLARE);
        less.n_up--;
        DP_CHECK (dp_lock_combine_report (&one, 1, 0.0).declare_chance
                  > DP_LOCK_COMBINE_DECLARE);
      }

    /* The answer's rates are its flags' added up. */
    double drop = 0.0, declare = 0.0;
    for (int i = 0; i < 3; i++)
      {
        dp_lock_report_t one = dp_lock_combine_report (&f[i], 1, 0.0);
        drop += 1.0 / one.drop_gap;
        declare += 1.0 / one.declare_gap;
      }
    DP_CHECK_NEAR (r.drop_gap * drop, 1.0, 1e-12);
    DP_CHECK_NEAR (r.declare_gap * declare, 1.0, 1e-12);
  }

  /* Samples at a rate and the same time in seconds are one thing. */
  {
    three (d, f);
    dp_lockdet_state_t e = d[0];
    dp_lock_flag_t     s = { &e, 1.0 };
    DP_REQUIRE (dp_lockdet_set_rates (&e, 0.007, 0.01, 1e-3) == DP_OK);
    dp_lock_report_t a = dp_lock_combine_size (&f[0], 1, NULL);
    dp_lock_report_t b = dp_lock_combine_size (&s, 1, NULL);
    DP_CHECK (d[0].n_down == e.n_down && d[0].n_up == e.n_up);
    DP_CHECK_NEAR (a.drop_gap / b.drop_gap, 1.0, 1e-12);
    /* Read as seconds, 7000 samples would need far fewer checks. */
    f[0].rate = 1.0;
    (void)dp_lock_combine_size (&f[0], 1, NULL);
    DP_CHECK (d[0].n_down < e.n_down);
  }

  /* Every flag spends from one budget: many of them, whose checks miss often
     enough that a share is worth several checks, still meet it. */
  {
    dp_lockdet_state_t many[DP_LOCK_COMBINE_MAX];
    dp_lock_flag_t     all[DP_LOCK_COMBINE_MAX];
    memset (many, 0, sizeof many);
    for (size_t i = 0; i < DP_LOCK_COMBINE_MAX; i++)
      {
        dp_lockdet_init (&many[i], 1.0, 1.0, 1, 1);
        DP_REQUIRE (dp_lockdet_set_rates (&many[i], 0.01, 0.3, 1e-3) == DP_OK);
        all[i] = (dp_lock_flag_t){ &many[i], 1.0 };
      }
    dp_lock_report_t one = dp_lock_combine_size (all, 1, NULL);
    const uint32_t   n1  = many[0].n_down;
    dp_lock_report_t r   = dp_lock_combine_size (all, 64, NULL);
    DP_CHECK (one.drop_chance <= DP_LOCK_COMBINE_DROP);
    DP_CHECK (r.drop_chance <= DP_LOCK_COMBINE_DROP);
    DP_CHECK (many[0].n_down > n1 && many[63].n_down == many[0].n_down);
    /* Each keeps its own declare floor, so the answer's is 64 times it. */
    DP_CHECK (many[0].n_up == many[63].n_up);
    DP_CHECK_NEAR (r.declare_gap * 64.0 / one.declare_gap, 1.0, 1e-9);
  }

  /* Each field of the budget moves what it names, and a 0 is the default. */
  {
    three (d, f);
    dp_lock_budget_t b = { 0 };
    dp_lock_report_t r = dp_lock_combine_size (f, 3, &b);
    DP_CHECK (r.status == DP_OK && d[0].n_down == 5 && d[0].n_up == 3);
    b.drop = 1e-9;
    r      = dp_lock_combine_size (f, 3, &b);
    DP_CHECK (r.drop_chance <= 1e-9 && d[0].n_down > 5 && d[0].n_up == 3);
    b = (dp_lock_budget_t){ .declare = 1e-9 };
    r = dp_lock_combine_size (f, 3, &b);
    DP_CHECK (d[0].n_down == 5 && d[0].n_up > 3);
    b = (dp_lock_budget_t){ .span = 6e6 };
    r = dp_lock_combine_size (f, 3, &b);
    DP_CHECK (r.drop_chance <= DP_LOCK_COMBINE_DROP);
    DP_CHECK (d[0].n_down > 5 && d[0].n_up > 3);
  }

  /* Refusals name the flag, and nothing is written. */
  {
    three (d, f);
    const dp_lockdet_state_t was = d[0];
    for (int how = 0; how < 6; how++)
      {
        three (d, f);
        if (how == 0)
          f[2].det = NULL;
        else if (how == 1)
          f[2].rate = 0.0;
        else if (how == 2)
          f[2].rate = NAN;
        else if (how == 3)
          dp_lockdet_set_up_thresh (&d[2], 1.0); /* forgets its rates */
        else if (how == 4)
          DP_REQUIRE (dp_lockdet_set_rates (&d[2], 1.0, 1.0 - 1e-15, 1e-3)
                      == DP_OK); /* no count can meet the budget */
        else
          DP_REQUIRE (dp_lockdet_set_rates (&d[2], 1.0, 0.01, 1.0 - 1e-15)
                      == DP_OK);
        dp_lock_report_t r = dp_lock_combine_size (f, 3, NULL);
        DP_CHECK (r.status == DP_ERR_INVALID && r.bad == 2);
        DP_CHECK (r.drop_gap == 0.0 && r.loss_time == 0.0);
        DP_CHECK (memcmp (&d[0], &was, sizeof was) == 0);
      }

    three (d, f);
    DP_CHECK (dp_lock_combine_size (NULL, 3, NULL).bad == 3);
    DP_CHECK (dp_lock_combine_size (f, 0, NULL).status == DP_ERR_INVALID);
    DP_CHECK (dp_lock_combine_report (f, 0, 0.0).status == DP_ERR_INVALID);
    const dp_lock_budget_t bad[]
        = { { .span = -1.0 }, { .span = NAN },     { .span = INFINITY },
            { .drop = 1.0 },  { .drop = -1e-3 },   { .drop = NAN },
            { .declare = 1 }, { .declare = -0.1 }, { .declare = NAN } };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
      {
        dp_lock_report_t r = dp_lock_combine_size (f, 3, &bad[i]);
        DP_CHECK (r.status == DP_ERR_INVALID && r.bad == 3);
      }
    DP_CHECK (memcmp (&d[0], &was, sizeof was) == 0);
  }

  /* The live answer: all, which are down, and the two edges. */
  {
    three (d, f);
    uint64_t down = 0;
    d[0].locked = d[1].locked = d[2].locked = 1;
    DP_CHECK (dp_lock_combine (f, 3, &down) == 1 && down == 0);
    d[1].locked = 0;
    DP_CHECK (dp_lock_combine (f, 3, &down) == 0 && down == 2);
    DP_CHECK (dp_lock_combine (f, 1, NULL) == 1);
    DP_CHECK (dp_lock_combine (f, 0, &down) == 0 && down == 0);

    dp_lock_flag_t many[DP_LOCK_COMBINE_MAX + 1];
    for (size_t i = 0; i <= DP_LOCK_COMBINE_MAX; i++)
      many[i] = f[0];
    DP_CHECK (dp_lock_combine (many, DP_LOCK_COMBINE_MAX, &down) == 1);
    DP_CHECK (dp_lock_combine_report (many, DP_LOCK_COMBINE_MAX, 0.0).status
              == DP_OK);
    many[63] = f[1];
    DP_CHECK (dp_lock_combine (many, DP_LOCK_COMBINE_MAX, &down) == 0
              && down == (uint64_t)1 << 63);
    many[63] = f[0];
    DP_CHECK (dp_lock_combine (many, DP_LOCK_COMBINE_MAX + 1, &down) == 0
              && down == UINT64_MAX);
    DP_CHECK (dp_lock_combine_size (many, DP_LOCK_COMBINE_MAX + 1, NULL).status
              == DP_ERR_INVALID);
  }

  /* The kept list: what watch() takes, refuses and keeps. */
  {
    dp_lock_combine_state_t *s = dp_lock_combine_create ();
    DP_REQUIRE (s != NULL);
    const char *why = NULL;
    DP_CHECK (!dp_lock_combine_get_locked (s)
              && dp_lock_combine_get_down (s) == 0);
    DP_CHECK (dp_lock_combine_watch_size (s, (double[]){ 1.0 }, 1, 600.0, 1e-3,
                                          1e-2, &why)
              == DP_ERR_INVALID);
    DP_CHECK (why && strstr (why, "watch()"));

    /* Eight flags, each on its own bit: all up but one, at every place. */
    dp_lockdet_state_t e[8];
    for (int i = 0; i < 8; i++)
      dp_lockdet_init (&e[i], 1.0, 1.0, 1, 1);
    DP_CHECK (dp_lock_combine_watch (s, &e[0], &e[1], &e[2], &e[3], &e[4],
                                     &e[5], &e[6], &e[7], NULL)
              == DP_OK);
    for (int k = 0; k < 8; k++)
      {
        for (int i = 0; i < 8; i++)
          e[i].locked = i != k;
        DP_CHECK (!dp_lock_combine_get_locked (s)
                  && dp_lock_combine_get_down (s) == (uint64_t)1 << k);
      }
    e[7].locked = 1;
    DP_CHECK (dp_lock_combine_get_locked (s)
              && dp_lock_combine_get_down (s) == 0);

    /* Refused whole: the eight stay. */
    DP_CHECK (dp_lock_combine_watch (s, &e[0], &e[1], &e[0], NULL, NULL, NULL,
                                     NULL, NULL, &why)
                  == DP_ERR_INVALID
              && strstr (why, "flag 2 is flag 0 again"));
    DP_CHECK (dp_lock_combine_watch (s, &e[0], NULL, &e[1], NULL, NULL, NULL,
                                     NULL, NULL, &why)
                  == DP_ERR_INVALID
              && strstr (why, "flag 1 is left out before flag 2"));
    DP_CHECK (dp_lock_combine_watch (s, NULL, NULL, NULL, NULL, NULL, NULL,
                                     NULL, NULL, &why)
              == DP_ERR_INVALID);
    e[7].locked = 0;
    DP_CHECK (dp_lock_combine_get_down (s) == 1u << 7);

    /* The sizing is the array form's, and one rate serves every flag. */
    three (d, f);
    DP_CHECK (dp_lock_combine_watch (s, &d[0], &d[1], &d[2], NULL, NULL, NULL,
                                     NULL, NULL, NULL)
              == DP_OK);
    DP_CHECK (isnan (dp_lock_combine_watch_report (s).drop_chance)
              && isnan (dp_lock_combine_watch_report (s).loss_time));
    const double rates[] = { f[0].rate, f[1].rate, f[2].rate };
    DP_CHECK (dp_lock_combine_watch_size (s, rates, 3, 300.0, 1e-4, 1e-3, NULL)
              == DP_OK);
    const dp_lock_report_t got  = dp_lock_combine_watch_report (s);
    const uint32_t         down = d[2].n_down, up = d[2].n_up;
    three (d, f);
    const dp_lock_budget_t b
        = { .span = 300.0, .drop = 1e-4, .declare = 1e-3 };
    const dp_lock_report_t want = dp_lock_combine_size (f, 3, &b);
    /* By field: the record has padding, which memcmp() would read. */
    DP_CHECK (want.status == DP_OK && got.status == DP_OK
              && got.bad == want.bad);
    DP_CHECK (got.drop_chance == want.drop_chance
              && got.drop_gap == want.drop_gap);
    DP_CHECK (got.declare_chance == want.declare_chance
              && got.declare_gap == want.declare_gap);
    DP_CHECK (got.loss_time == want.loss_time
              && got.declare_time == want.declare_time);
    DP_CHECK (down == d[2].n_down && up == d[2].n_up);
    DP_CHECK (dp_lock_combine_watch_size (s, (double[]){ 50.0 }, 1, 300.0,
                                          1e-4, 1e-3, NULL)
              == DP_OK);
    for (int i = 0; i < 3; i++)
      f[i].rate = 50.0;
    const dp_lock_report_t one = dp_lock_combine_watch_report (s);
    DP_CHECK (one.loss_time == dp_lock_combine_report (f, 3, 300.0).loss_time);
    DP_CHECK (one.loss_time != want.loss_time); /* the control */

    /* Refusals name the flag, and change no count. */
    const dp_lockdet_state_t was = d[0];
    DP_CHECK (dp_lock_combine_watch_size (s, rates, 2, 300.0, 1e-4, 1e-3, &why)
                  == DP_ERR_INVALID
              && strstr (why, "2 rates for 3 flags"));
    const double bad[] = { 1.0, 0.0, 1.0 };
    DP_CHECK (dp_lock_combine_watch_size (s, bad, 3, 300.0, 1e-4, 1e-3, &why)
                  == DP_ERR_INVALID
              && strstr (why, "flag 1: its rate"));
    const double budgets[][3]
        = { { 0.0, 1e-4, 1e-3 },  { NAN, 1e-4, 1e-3 },  { 300.0, 0.0, 1e-3 },
            { 300.0, 1.0, 1e-3 }, { 300.0, 1e-4, 0.0 }, { 300.0, 1e-4, NAN } };
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++)
      DP_CHECK (dp_lock_combine_watch_size (s, rates, 3, budgets[i][0],
                                            budgets[i][1], budgets[i][2], &why)
                    == DP_ERR_INVALID
                && strstr (why, "span must be"));
    dp_lockdet_set_up_thresh (&d[1], 7.0); /* forgets its rates */
    DP_CHECK (dp_lock_combine_watch_size (s, rates, 3, 300.0, 1e-4, 1e-3, &why)
                  == DP_ERR_INVALID
              && strstr (why, "flag 1 has not stated")
              && strstr (why, "set_rates(1,"));
    DP_CHECK (isnan (dp_lock_combine_watch_report (s).drop_gap));

    /* Stating them there is stating them on the detector. */
    DP_CHECK (dp_lock_combine_watch_rates (s, 3, 1.0, 0.1, 0.1, &why)
                  == DP_ERR_INVALID
              && strstr (why, "flag 3 is not watched; 3 are"));
    DP_CHECK (dp_lock_combine_watch_rates (s, 1, 0.0, 0.1, 0.1, &why)
                  == DP_ERR_INVALID
              && d[1].p_miss == 0.0);
    DP_CHECK (dp_lock_combine_watch_rates (s, 1, 1.0, 1.0 - 1e-15, 0.1, NULL)
                  == DP_OK
              && d[1].interval == 1.0 && d[1].p_false == 0.1);
    DP_CHECK (dp_lock_combine_watch_size (s, rates, 3, 300.0, 1e-4, 1e-3, &why)
                  == DP_ERR_INVALID
              && strstr (why, "flag 1: its checks are wrong too often"));
    DP_CHECK (memcmp (&d[0], &was, sizeof was) == 0);
    dp_lock_combine_destroy (s);
    dp_lock_combine_destroy (NULL);
  }

  DP_TEST_END ("test_lock_combine_core");
}
