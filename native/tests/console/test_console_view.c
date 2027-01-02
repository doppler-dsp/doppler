/**
 * @file test_console_view.c
 * @brief The console without a terminal: what a screen file says, every
 *        sentence about a mistake in one, and a message's values in its lines.
 */
#include "console_private.h"
#include "dp_test.h"
#include "dp_tmpdir_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char say[DP_VIEW_SAY];

/* `text` is refused, and the sentence is exactly that. */
static void
refused (const char *text, const char *sentence)
{
  say[0]       = 0;
  dp_view_t *v = dp__view_parse (text, "my.view", say);
  DP_CHECK_MSG (!v, text);
  if (strcmp (say, sentence))
    printf ("got:  %s\nwant: %s\n", say, sentence);
  DP_CHECK_MSG (!strcmp (say, sentence), text);
  dp__view_free (v);
}

static int
mistakes (void)
{
  static const char WHAT[]
      = "my.view, line 2: expected \"label = text {value}\", a \"[panel]\" or "
        "a comment that starts with #.";
  refused ("[A]\nhello\n", WHAT);
  refused ("[A]\n[B\n", WHAT);
  refused ("[A]\n[]\n", WHAT);
  refused ("\xef\xbb\xbf[A]\r\nhello\r\n", WHAT);
  refused ("x = {a}\n",
           "my.view, line 1: this stands before the first \"[panel]\".");
#define FORM(f)                                                               \
  refused ("[A]\n\nx = {" f "} dB\n",                                         \
           "my.view, line 3: \"{" f "}\": use .1f, +.1f, a comma, x or 04x.")
  FORM ("cn0:.1g");
  FORM ("cn0:");
  FORM ("cn0:s");
  FORM ("cn0:.10f");
  FORM ("cn0:.f");
  FORM ("cn0:.1fx");
  FORM ("cn0:+,");
  FORM ("cn0:00x");
  FORM ("cn0:4x");
  FORM ("cn0:%n");
  FORM ("");
  FORM (" ");
  FORM ("a b");
  refused ("[A]\nx = {cn0\n", "my.view, line 2: a \"{\" without its \"}\".");
  refused ("[programs]\nq = ./x \"a b\n",
           "my.view, line 2: a \" without the one that closes it.");
  refused ("[program q]\nrun = \"./x\" \"\n",
           "my.view, line 2: a \" without the one that closes it.");
  refused ("[programs]\nrx2.8 = ./x\n[program Rx2.8]\nlayout = o.view\n",
           "my.view, line 3: there is no program \"Rx2.8\" in [programs]. "
           "Correct the name, or give it a \"run\" or a \"source\" here.");
  refused ("[A]\nx = {frame.*}\n",
           "my.view, line 2: \"{frame.*}\" gives lines of its own, so it "
           "stands alone.");
  refused ("[A]\n{frame.*:x}\n",
           "my.view, line 2: \"{frame.*:x}\": a star stands for a whole "
           "group, as in {frame.*}.");
  refused ("[A; wide]\n",
           "my.view, line 1: \"wide\": after the panel's name come \"full "
           "width\", \"512 characters\" and \"list of frames\".");
  refused ("[A; list of a b]\nx = {y}\n",
           "my.view, line 1: \"list of a b\": after the panel's name come "
           "\"full width\", \"512 characters\" and \"list of frames\".");
  refused ("[A; list of frames]\n{bits}\n",
           "my.view, line 2: in a \"list of frames\" every line is a column: "
           "\"Heading = {value}\".");
  refused ("[B]\nx = {y}\n[A; list of frames]\n",
           "my.view, line 3: a \"list of frames\" needs its columns: "
           "\"Heading = {value}\".");
  refused ("[screen]\nheight = 3\n",
           "my.view, line 2: [screen] has \"title\", \"progress\", "
           "\"behind\", \"layout\" and warnings, which start with a !.");
  refused ("[preset]\nname = x\n",
           "my.view, line 2: [preset] has \"about\" and \"for\".");
  refused ("[list]\n{cn0}\n",
           "my.view, line 2: a column has a heading: \"Doppler Hz = "
           "{doppler}\".");
  refused ("[colors]\nlock = yes pink\n",
           "my.view, line 2: \"yes pink\": expected a value and a color: "
           "plain, green, yellow, red, blue, cyan or magenta.");
  refused ("# one\n[screen]\nlayout = preset:mpsk\n[A]\nx = {a}\n",
           "my.view, line 3: a file with \"layout\" has no panels of its own. "
           "Print the preset and change it.");

  DP_CHECK (!dp__view_load ("preset:mpks", say));
  DP_CHECK (
      !strncmp (say, "there is no preset \"mpks\". There are: async,", 44));
  DP_CHECK (say[strlen (say) - 1] == '.');
  DP_CHECK (!dp__view_load ("/no/such.view", say));
  DP_CHECK (!strcmp (say, "there is no /no/such.view. Give a screen file, or "
                          "none to see every value."));
  return 0;
}

static int
write_file (const char *path, const char *text)
{
  FILE     *f  = fopen (path, "wb");
  const int ok = f && fputs (text, f) >= 0;
  return f && fclose (f) == 0 && ok;
}

static int
what_it_says (void)
{
  dp_view_t *v = dp__view_parse ("# a comment\n"
                                 "[programs]\n"
                                 "2.2GHz = ./ccsds415 --carrier lo\n"
                                 "far =\n"
                                 "[program far]\n"
                                 "source = nats://h:4222/far\n"
                                 "[list]\n"
                                 "  C/N0 dB-Hz = {cn0:.1f}  \r\n"
                                 "[screen]\n"
                                 "title = Two = {carrier:.1f} GHz\n"
                                 "? progress = {elapsed} / {length}\n"
                                 "! lost = {input.lost:,} lost\n"
                                 "[Data; full width, 512 characters]\n"
                                 "{frame.data}\n"
                                 "[Frame]\n"
                                 "{frame.*}\n"
                                 "Length = {frame.length} = {frame.octets:04x}"
                                 " octets\n"
                                 "[colors]\n"
                                 "lock = yes green, not yet yellow, other red",
                                 "my.view", say);
  DP_REQUIRE_MSG (v, say);
  DP_CHECK (v->n_program == 2 && !strcmp (v->program[0].name, "2.2GHz")
            && !strcmp (v->program[0].run, "./ccsds415 --carrier lo")
            && !strcmp (v->program[1].name, "far") && !v->program[1].run
            && !strcmp (v->program[1].source, "nats://h:4222/far"));
  DP_REQUIRE (v->list.n == 1 && v->list.line[0].n == 1);
  DP_CHECK (!strcmp (v->list.line[0].label, "C/N0 dB-Hz"));
  const dp_view_part_t *p = v->list.line[0].part;
  DP_CHECK (p->value && !strcmp (p->text, "cn0") && p->form == 'f'
            && p->digits == 1 && !p->plus && v->list.line[0].line == 8);
  DP_CHECK (v->title.n == 3 && !strcmp (v->title.part[0].text, "Two = "));
  DP_CHECK (v->bottom.n == 1 && v->bottom.line[0].mark == '?');
  DP_CHECK (v->warning.n == 1 && v->warning.line[0].mark == '!');
  DP_REQUIRE (v->n_panel == 2);
  DP_CHECK (v->panel[0].full && v->panel[0].most == 512
            && !strcmp (v->panel[0].name, "Data")
            && v->panel[0].line[0].label == NULL);
  DP_REQUIRE (!v->panel[1].full && v->panel[1].most == 0
              && v->panel[1].n == 2);
  DP_CHECK (v->panel[1].line[0].all
            && !strcmp (v->panel[1].line[0].part[0].text, "frame"));
  DP_CHECK (!v->panel[1].line[1].all && v->panel[1].line[1].n == 4
            && v->panel[1].line[1].part[2].form == 'x'
            && v->panel[1].line[1].part[2].digits == 4);
  DP_CHECK (v->n_rule == 3 && !strcmp (v->rule[1].is, "not yet")
            && v->rule[1].color == DP_VIEW_YELLOW && !v->rule[2].is
            && v->rule[2].color == DP_VIEW_RED);
  dp__view_free (v);

  /* Nothing given is a view with nothing in it. */
  v = dp__view_load (NULL, say);
  DP_REQUIRE (v);
  DP_CHECK (!v->n_panel && !v->title.n && !v->list.n);
  dp__view_free (v);
  return 0;
}

/* A layout is the other file's screen and this one's programs. */
static int
layouts (void)
{
  char a[600], b[600], c[600];
  snprintf (a, sizeof a, "%s/console_a.view", dp_test_tmpdir ());
  snprintf (b, sizeof b, "%s/console_b.view", dp_test_tmpdir ());
  snprintf (c, sizeof c, "%s/console_c.view", dp_test_tmpdir ());
  DP_REQUIRE (write_file (a, "[programs]\nmine = ./a\n[screen]\n"
                             "layout = console_b.view\n"));
  DP_REQUIRE (write_file (b, "[programs]\nother = ./b\n[P]\nx = {a}\n"));
  DP_REQUIRE (write_file (c, "[screen]\nlayout = console_a.view\n"));
  dp_view_t *v = dp__view_load (a, say);
  DP_REQUIRE_MSG (v, say);
  DP_CHECK (v->n_panel == 1 && !strcmp (v->name, b));
  DP_CHECK (v->n_program == 1 && !strcmp (v->program[0].name, "mine"));
  dp__view_free (v);
  DP_CHECK (!dp__view_load (c, say) && strstr (say, "names another"));
  DP_REQUIRE (write_file (c, "[screen]\nlayout = preset:ccsds415\n"));
  v = dp__view_load (c, say);
  DP_REQUIRE_MSG (v, say);
  DP_CHECK (v->n_panel == 3 && v->serves);
  dp__view_free (v);
  remove (a);
  remove (b);
  remove (c);
  return 0;
}

static const char MESSAGE[]
    = "{\"form\":1,\"version\":\"1\",\"carrier\":2.2,\"speed\":480.06,"
      "\"input\":{\"lost\":1284,\"lost_ago\":3.2,\"behind\":0},"
      "\"items\":[{\"name\":\"rx.0\",\"lock\":\"yes\",\"cn0\":44.94,"
      "\"doppler\":1234.5,\"passed\":1234567,\"failed\":2,"
      "\"frame\":{\"start\":60304,\"data\":\"0f3a\",\"octets\":262}},"
      "{\"name\":\"rx.1\",\"lock\":\"idle\",\"cn0\":null,\"speed\":1,"
      "\"passed\":-999,\"evil\":\"a\\u001b[2Jb\\u009b\\n%n%s\","
      "\"frame\":{\"start\":null}}]}";

/* What item `k`, or the program for -1, shows for a line of a file. */
static const char *
shows (const cJSON *m, int k, const char *line)
{
  static dp_view_shown_t out;
  char                   file[800];
  snprintf (file, sizeof file,
            "[P]\n%s\n[colors]\nlock = yes green, other yellow\n"
            "failed = 0 plain, other red\n",
            line);
  say[0]       = 0;
  dp_view_t *v = dp__view_parse (file, "my.view", say);
  DP_CHECK_MSG (v, say);
  if (!v)
    return "";
  const cJSON *item
      = k < 0 ? NULL
              : cJSON_GetArrayItem (cJSON_GetObjectItem (m, "items"), k);
  const int there
      = dp__view_show (v, &v->panel[0].line[0], m, item, &out, say);
  dp__view_free (v);
  return there ? out.text : "(left out)";
}

static int
values (void)
{
  cJSON *m = cJSON_Parse (MESSAGE);
  DP_REQUIRE (m);
  static const struct
  {
    int         item;
    const char *line, *text;
  } CASES[] = {
    { 0, "x = {cn0:.1f} dB-Hz", "44.9 dB-Hz" },
    { 0, "x = {doppler:+.1f} Hz", "+1234.5 Hz" },
    { 0, "x = {doppler:.0f}", "1234" },
    { 0, "x = {passed:,}", "1,234,567" },
    { 1, "x = {passed:,}", "-999" },
    { 0, "x = {passed}", "1234567" },
    { 0, "x = {cn0}", "44.94" },
    { 0, "x = {frame.start:04x}", "eb90" },
    { 0, "x = {frame.octets:04x}", "0106" },
    { 0, "x = {frame.octets:x}", "106" },
    { 0, "x = \xe2\x97\x8f {lock}", "\xe2\x97\x8f yes" },
    /* The program's, where the item has none; the item's own first. */
    { 0, "x = {speed:.1f} MSa/s", "480.1 MSa/s" },
    { 1, "x = {speed:.1f} MSa/s", "1.0 MSa/s" },
    { -1, "x = {carrier}", "2.2" },
    /* None is none, with no unit, and half of two is shown. */
    { 1, "x = {cn0:.1f} dB-Hz", DP_VIEW_NONE },
    { 1, "x = {frame.start:x} / {lock}", DP_VIEW_NONE " / idle" },
    /* What nobody sends leaves a ? line out, and a null doesn't. */
    { 0, "? x = {elapsed} s", "(left out)" },
    { 1, "? x = {cn0} s", DP_VIEW_NONE },
    /* A message can't drive the terminal, nor printf(). */
    { 1, "x = {evil}", "a[2Jb%n%s" },
    { 0, "{frame.data}", "0f3a" },
    { 0, "{cn0} = {passed}", "44.94 = 1234567" },
  };
  for (size_t k = 0; k < sizeof CASES / sizeof *CASES; k++)
    {
      const char *got = shows (m, CASES[k].item, CASES[k].line);
      DP_CHECK_MSG (!strcmp (got, CASES[k].text), CASES[k].line);
      DP_CHECK_MSG (!say[0], say);
    }

  /* A warning shows from 1 on. */
  dp_view_shown_t out;
  dp_view_t      *v = dp__view_parse (
      "[screen]\n"
      "title = Receiver {none}\n"
      "! lost = {input.lost:,} lost, {input.lost_ago:.0f} s\n"
      "! late = {input.behind} s\n"
      "! gone = {input.gone} s\n"
      "[colors]\n"
      "lock = yes green, other yellow\n"
      "failed = 0 plain, other red\n"
      "[P]\na = {lock}\nb = {failed}\nc = {cn0}\n",
      "my.view", say);
  DP_REQUIRE_MSG (v, say);
  DP_CHECK (dp__view_show (v, &v->warning.line[0], m, NULL, &out, NULL)
            && !strcmp (out.text, "1,284 lost, 3 s"));
  DP_CHECK (!dp__view_show (v, &v->warning.line[1], m, NULL, &out, NULL));
  DP_CHECK (!dp__view_show (v, &v->warning.line[2], m, NULL, &out, NULL));
  /* A title stays without its value. */
  DP_CHECK (dp__view_show (v, &v->title, m, NULL, &out, NULL) && out.none
            && !strcmp (out.text, "Receiver " DP_VIEW_NONE));
  static const dp_view_color_t IS[2][3]
      = { { DP_VIEW_GREEN, DP_VIEW_RED, DP_VIEW_PLAIN },
          { DP_VIEW_YELLOW, DP_VIEW_PLAIN, DP_VIEW_PLAIN } };
  for (int i = 0; i < 2; i++)
    for (int l = 0; l < 3; l++)
      {
        const cJSON *item
            = cJSON_GetArrayItem (cJSON_GetObjectItem (m, "items"), i);
        DP_CHECK (
            dp__view_show (v, &v->panel[0].line[l], m, item, &out, NULL));
        DP_CHECK (out.color == IS[i][l]);
      }
  dp__view_free (v);

  /* The two sentences that only a message can bring. */
  DP_CHECK (!strcmp (shows (m, 0, "x = {cno:.1f} dB"), DP_VIEW_NONE));
  DP_CHECK_MSG (!strcmp (say, "my.view, line 2: there is no value \"cno\". "
                              "The program sends: lock, cn0, doppler, passed, "
                              "failed, frame.start, frame.data, frame.octets, "
                              "carrier, speed, input.lost, input.lost_ago, "
                              "input.behind"),
                say);
  DP_CHECK (!strcmp (shows (m, 0, "x = {lock:.1f}"), DP_VIEW_NONE));
  DP_CHECK_MSG (!strcmp (say, "my.view, line 2: \"lock\" is a text, and .1f "
                              "is for numbers."),
                say);
  DP_CHECK (!strcmp (shows (m, 1, "x = {passed:04x}"), DP_VIEW_NONE));
  DP_CHECK_MSG (strstr (say, "and 04x is for those"), say);
  DP_CHECK (!strcmp (shows (m, 0, "x = {frame}"), DP_VIEW_NONE));
  DP_CHECK (strstr (say, "there is no value \"frame\""));
  cJSON_Delete (m);
  DP_CHECK (dp__view_columns ("\xe2\x97\x8f yes") == 5);
  return 0;
}

/* A message with more names than a sentence holds, and a text longer than a
   line: both end, whole characters to the last. */
static int
too_much (void)
{
  cJSON *m = cJSON_CreateObject ();
  for (int k = 0; k < 200; k++)
    {
      char name[32];
      snprintf (name, sizeof name, "value_%d", k);
      cJSON_AddNumberToObject (m, name, k);
    }
  (void)shows (m, -1, "x = {none}");
  const size_t n = strlen (say);
  DP_CHECK (n < DP_VIEW_SAY && !strcmp (say + n - 5, ", ..."));
  char *dots = (char *)malloc (3 * 5000 + 1);
  DP_REQUIRE (dots);
  for (int k = 0; k < 5000; k++)
    memcpy (dots + 3 * k, "\xe2\x97\x8f", 4);
  cJSON_AddStringToObject (m, "dots", dots);
  const char *got = shows (m, -1, "x = {dots}");
  DP_CHECK (strlen (got) == 4095 && dp__view_columns (got) == 1365);
  /* One more has room for a byte and not for a character. */
  got = shows (m, -1, "x = ab{dots}");
  DP_CHECK (strlen (got) == 4094 && dp__view_columns (got) == 1366);
  free (dots);
  cJSON_Delete (m);
  return 0;
}

static int
presets (void)
{
  size_t n = 0;
  for (const char *name; (name = dp__view_preset_name (n)); n++)
    {
      char where[80];
      snprintf (where, sizeof where, "preset:%s", name);
      dp_view_t *v = dp__view_load (where, say);
      DP_REQUIRE_MSG (v, say);
      DP_CHECK_MSG (v->about && v->serves && v->title.n && v->n_panel, name);
      DP_CHECK_MSG (!v->n_program, "a preset never runs anything");
      dp__view_free (v);
    }
  DP_CHECK (n >= 2);
  return 0;
}

int
main (void)
{
  if (mistakes () || what_it_says () || layouts () || values () || too_much ()
      || presets ())
    return 1;
  DP_TEST_END ("test_console_view");
}
