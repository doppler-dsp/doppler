/**
 * @file console_value.c
 * @brief A message's values as text. What comes from a message or a file is
 *        never a format of printf()'s, and never drives the terminal.
 */
#include "console_private.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ── text ─────────────────────────────────────────────────────────────── */

/* The bytes of the character at `s`, or 0 when it is no UTF-8. */
static size_t
character (const unsigned char *s)
{
  const size_t n = s[0] < 0x80                   ? 1
                   : s[0] >= 0xc2 && s[0] < 0xe0 ? 2
                   : s[0] >= 0xe0 && s[0] < 0xf0 ? 3
                   : s[0] >= 0xf0 && s[0] < 0xf5 ? 4
                                                 : 0;
  for (size_t k = 1; k < n; k++)
    if ((s[k] & 0xc0) != 0x80)
      return 0;
  return n;
}

size_t
dp__view_columns (const char *text)
{
  size_t n = 0;
  for (; *text; text++)
    n += ((unsigned char)*text & 0xc0) != 0x80;
  return n;
}

void
dp__view_add (dp_view_shown_t *out, const char *from)
{
  size_t               at = strlen (out->text);
  const unsigned char *s  = (const unsigned char *)from;
  while (*s)
    {
      const size_t n = character (s);
      if (n == 1 && (*s < 0x20 || *s == 0x7f))
        {
          s++;
          continue;
        }
      if (n == 2 && s[0] == 0xc2 && s[1] < 0xa0)
        {
          s += 2;
          continue;
        }
      const size_t take = n ? n : 1u;
      if (at + take >= sizeof out->text)
        break;
      if (n)
        memcpy (out->text + at, s, n);
      else
        out->text[at] = '?';
      at += take;
      s += take;
    }
  out->text[at] = 0;
}

/* ── values ───────────────────────────────────────────────────────────── */

static const cJSON *
in_group (const cJSON *at, const char *name)
{
  while (at)
    {
      const size_t n = strcspn (name, ".");
      char         part[128];
      if (!n || n >= sizeof part || !cJSON_IsObject (at))
        return NULL;
      memcpy (part, name, n);
      part[n] = 0;
      at      = cJSON_GetObjectItemCaseSensitive (at, part);
      if (!name[n])
        return at;
      name += n + 1;
    }
  return NULL;
}

/* A group or a list is no value. */
static const cJSON *
value_in (const cJSON *at, const char *name)
{
  const cJSON *v = in_group (at, name);
  return v && !cJSON_IsObject (v) && !cJSON_IsArray (v) ? v : NULL;
}

const cJSON *
dp__view_value (const cJSON *message, const cJSON *item, const char *name)
{
  const cJSON *v = value_in (item, name);
  return v ? v : value_in (message, name);
}

const cJSON *
dp__view_list (const cJSON *message, const cJSON *item, const char *name)
{
  const cJSON *at[] = { in_group (item, name), in_group (message, name) };
  for (int k = 0; k < 2; k++)
    if (cJSON_IsNull (at[k])
        || cJSON_IsArray (cJSON_GetObjectItemCaseSensitive (at[k], "rows")))
      return at[k];
  return NULL;
}

/* 1,234,567 */
static void
grouped (double x, char *out, size_t n)
{
  char digits[400];
  snprintf (digits, sizeof digits, "%.0f", x);
  const char *d    = digits;
  size_t      at   = 0;
  size_t      left = strlen (d);
  if (*d == '-')
    {
      out[at++] = *d++;
      left--;
    }
  for (; *d && at + 2 < n; d++)
    {
      out[at++] = *d;
      if (--left && left % 3 == 0)
        out[at++] = ',';
    }
  out[at] = 0;
}

/* A number by its form, or -1 when that is for others. */
static int
number (const dp_view_part_t *p, double x, char *out, size_t n)
{
  switch (p->form)
    {
    case 'f':
      if (p->plus)
        snprintf (out, n, "%+.*f", p->digits, x);
      else
        snprintf (out, n, "%.*f", p->digits, x);
      return 0;
    case ',':
      grouped (x, out, n);
      return 0;
    case 'x':
      if (!(x >= 0.0 && x < 9007199254740992.0) || x != floor (x))
        return -1;
      snprintf (out, n, "%0*llx", p->digits, (unsigned long long)x);
      return 0;
    default:
      if (x == floor (x) && fabs (x) < 1e15)
        snprintf (out, n, "%.0f", x);
      else
        snprintf (out, n, "%.6g", x);
      return 0;
    }
}

static const char *
form_name (const dp_view_part_t *p, char *out, size_t n)
{
  if (p->form == 'f')
    snprintf (out, n, "%s.%df", p->plus ? "+" : "", p->digits);
  else if (p->form == 'x' && p->digits)
    snprintf (out, n, "0%dx", p->digits);
  else
    snprintf (out, n, "%c", p->form);
  return out;
}

/* The names of what `at` holds, after `before`, as far as they fit. */
static void
names (const cJSON *at, const char *before, char *say)
{
  const cJSON *v;
  cJSON_ArrayForEach (v, at)
  {
    static const char *const FORM[]
        = { "form", "version", "items", "name", "ended" };
    if (!v->string)
      continue; /* an array's, where an object belongs */
    char name[200];
    int  form = 0;
    for (size_t k = 0; !before[0] && k < sizeof FORM / sizeof *FORM; k++)
      form |= !strcmp (v->string, FORM[k]);
    if (form || cJSON_IsArray (v))
      continue;
    snprintf (name, sizeof name, "%s%s%s", before, before[0] ? "." : "",
              v->string);
    if (cJSON_IsObject (v))
      {
        names (v, name, say);
        continue;
      }
    const size_t k = strlen (say);
    if (k + strlen (name) + 8u >= DP_VIEW_SAY)
      {
        if (k + 6u < DP_VIEW_SAY && strcmp (say + k - 3, "..."))
          strcpy (say + k, ", ...");
        return;
      }
    snprintf (say + k, DP_VIEW_SAY - k, "%s%s", say[k - 1] == ':' ? " " : ", ",
              name);
  }
}

void
dp__view_missing (const dp_view_t *v, const dp_view_line_t *l,
                  const char *name, const cJSON *message, const cJSON *item,
                  char *say)
{
  dp_view_shown_t clean = { .text = "" };
  snprintf (say, DP_VIEW_SAY,
            "%.100s, line %d: there is no %s \"%.60s\". The program sends:",
            v->name, l->line,
            l->all ? "group"
            : l->n ? "value"
                   : "list",
            name);
  names (item, "", say);
  names (message, "", say);
  /* The names are a message's, so they are cleaned like a value. */
  dp__view_add (&clean, say);
  snprintf (say, DP_VIEW_SAY, "%.*s", DP_VIEW_SAY - 1, clean.text);
}

/* The color of the first of the line's values that has one. */
static dp_view_color_t
color (const dp_view_t *v, const char *name, const cJSON *value)
{
  char text[64];
  if (cJSON_IsNumber (value))
    number (&(dp_view_part_t){ 0 }, value->valuedouble, text, sizeof text);
  else
    snprintf (text, sizeof text, "%s",
              cJSON_IsString (value) ? value->valuestring : "");
  for (size_t k = 0; k < v->n_rule; k++)
    if (!strcmp (v->rule[k].name, name)
        && (!v->rule[k].is || !strcmp (v->rule[k].is, text)))
      return v->rule[k].color;
  return DP_VIEW_PLAIN;
}

int
dp__view_show (const dp_view_t *v, const dp_view_line_t *l,
               const cJSON *message, const cJSON *item, dp_view_shown_t *out,
               char *say)
{
  size_t asked = 0, there = 0;
  out->text[0] = 0;
  out->color   = DP_VIEW_PLAIN;
  out->none    = 0;
  for (size_t k = 0; k < l->n; k++)
    {
      const dp_view_part_t *p = &l->part[k];
      if (!p->value)
        {
          dp__view_add (out, p->text);
          continue;
        }
      const cJSON *value = dp__view_value (message, item, p->text);
      if (!value && l->mark)
        return 0;
      if (!asked++ && l->mark == '!'
          && !(cJSON_IsNumber (value) && value->valuedouble != 0.0))
        return 0;
      if (!value && say)
        dp__view_missing (v, l, p->text, message, item, say);
      char text[420];
      int  bad = 0;
      if (cJSON_IsNumber (value))
        {
          bad = number (p, value->valuedouble, text, sizeof text) != 0;
          if (!bad)
            dp__view_add (out, text);
        }
      else if (cJSON_IsString (value))
        {
          bad = p->form != 0;
          if (!bad)
            dp__view_add (out, value->valuestring);
        }
      else if (cJSON_IsBool (value))
        dp__view_add (out, cJSON_IsTrue (value) ? "yes" : "no");
      else
        {
          dp__view_add (out, DP_VIEW_NONE);
          continue;
        }
      if (bad)
        {
          dp__view_add (out, DP_VIEW_NONE);
          if (say && cJSON_IsString (value))
            snprintf (say, DP_VIEW_SAY,
                      "%.100s, line %d: \"%.60s\" is a text, and %.60s is for "
                      "numbers.",
                      v->name, l->line, p->text,
                      form_name (p, text, sizeof text));
          else if (say)
            snprintf (say, DP_VIEW_SAY,
                      "%.100s, line %d: \"%.60s\" is no whole number from 0 "
                      "on, and %.60s is for those.",
                      v->name, l->line, p->text,
                      form_name (p, text, sizeof text));
          continue;
        }
      there++;
      if (out->color == DP_VIEW_PLAIN)
        out->color = color (v, p->text, value);
    }
  /* "– dB-Hz" says no more than "–". A title says more without its value. */
  out->none = asked && !there;
  if (out->none && l != &v->title)
    strcpy (out->text, DP_VIEW_NONE);
  return 1;
}
