/* jm:generated detection_ext_lock_combine.c */
/*
 * detection_ext_lock_combine.c — LockCombine type for the detection module.
 *
 * Included by detection_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in detection_ext_lock_combine_extra.c.
 * Do NOT compile this file directly — only detection_ext.c is compiled.
 */
/* ======================================================== */
/* LockCombineObject — wraps dp_lock_combine_state_t *       */
/* ======================================================== */

#include "doppler/lock_combine/lock_combine_core.h"

typedef struct
{
  PyObject_HEAD dp_lock_combine_state_t *handle;
  PyObject *_jm_retain_watch_a; /* keeps a's owner alive */
  PyObject *_jm_retain_watch_b; /* keeps b's owner alive */
  PyObject *_jm_retain_watch_c; /* keeps c's owner alive */
  PyObject *_jm_retain_watch_d; /* keeps d's owner alive */
  PyObject *_jm_retain_watch_e; /* keeps e's owner alive */
  PyObject *_jm_retain_watch_f; /* keeps f's owner alive */
  PyObject *_jm_retain_watch_g; /* keeps g's owner alive */
  PyObject *_jm_retain_watch_h; /* keeps h's owner alive */
} LockCombineObject;

static void
LockCombineObj_dealloc (LockCombineObject *self)
{
  if (self->handle)
    dp_lock_combine_destroy (self->handle);
  Py_XDECREF (self->_jm_retain_watch_a);
  Py_XDECREF (self->_jm_retain_watch_b);
  Py_XDECREF (self->_jm_retain_watch_c);
  Py_XDECREF (self->_jm_retain_watch_d);
  Py_XDECREF (self->_jm_retain_watch_e);
  Py_XDECREF (self->_jm_retain_watch_f);
  Py_XDECREF (self->_jm_retain_watch_g);
  Py_XDECREF (self->_jm_retain_watch_h);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
LockCombineObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  LockCombineObject *self = (LockCombineObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
LockCombineObj_init (LockCombineObject *self, PyObject *args, PyObject *kwds)
{
  (void)args;
  (void)kwds;
  self->handle = dp_lock_combine_create ();
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError,
                       "dp_lock_combine_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
LockCombineObj_watch (LockCombineObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "a", "b", "c", "d", "e", "f", "g", "h", NULL };
  PyObject    *a_obj     = Py_None;
  PyObject    *b_obj     = Py_None;
  PyObject    *c_obj     = Py_None;
  PyObject    *d_obj     = Py_None;
  PyObject    *e_obj     = Py_None;
  PyObject    *f_obj     = Py_None;
  PyObject    *g_obj     = Py_None;
  PyObject    *h_obj     = Py_None;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OOOOOOO", _kwlist, &a_obj,
                                    &b_obj, &c_obj, &d_obj, &e_obj, &f_obj,
                                    &g_obj, &h_obj))
    return NULL;
  dp_lockdet_state_t *a = NULL;
  if (a_obj == Py_None || a_obj == NULL)
    {
      PyErr_SetString (
          PyExc_TypeError,
          "a is required and cannot be None;"
          " pass the doppler.detection.lockdet capsule or an object"
          " exposing it as ._capsule");
      return NULL;
    }
  PyObject *a_cap = a_obj;
  Py_INCREF (a_cap);
  if (!PyCapsule_CheckExact (a_cap))
    {
      Py_DECREF (a_cap);
      a_cap = PyObject_GetAttrString (a_obj, "_capsule");
      if (!a_cap)
        {
          if (!PyErr_ExceptionMatches (PyExc_AttributeError))
            return NULL;
          PyErr_Clear ();
          PyErr_Format (PyExc_TypeError,
                        "a must be the doppler.detection.lockdet capsule"
                        " or an object exposing it as ._capsule,"
                        " not %s",
                        Py_TYPE (a_obj)->tp_name);
          return NULL;
        }
    }
  a = (dp_lockdet_state_t *)PyCapsule_GetPointer (a_cap,
                                                  "doppler.detection.lockdet");
  Py_DECREF (a_cap);
  if (!a)
    return NULL;
  dp_lockdet_state_t *b = NULL;
  if (b_obj != Py_None)
    {
      PyObject *b_cap = b_obj;
      Py_INCREF (b_cap);
      if (!PyCapsule_CheckExact (b_cap))
        {
          Py_DECREF (b_cap);
          b_cap = PyObject_GetAttrString (b_obj, "_capsule");
          if (!b_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "b must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (b_obj)->tp_name);
              return NULL;
            }
        }
      b = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          b_cap, "doppler.detection.lockdet");
      Py_DECREF (b_cap);
      if (!b)
        return NULL;
    }
  dp_lockdet_state_t *c = NULL;
  if (c_obj != Py_None)
    {
      PyObject *c_cap = c_obj;
      Py_INCREF (c_cap);
      if (!PyCapsule_CheckExact (c_cap))
        {
          Py_DECREF (c_cap);
          c_cap = PyObject_GetAttrString (c_obj, "_capsule");
          if (!c_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "c must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (c_obj)->tp_name);
              return NULL;
            }
        }
      c = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          c_cap, "doppler.detection.lockdet");
      Py_DECREF (c_cap);
      if (!c)
        return NULL;
    }
  dp_lockdet_state_t *d = NULL;
  if (d_obj != Py_None)
    {
      PyObject *d_cap = d_obj;
      Py_INCREF (d_cap);
      if (!PyCapsule_CheckExact (d_cap))
        {
          Py_DECREF (d_cap);
          d_cap = PyObject_GetAttrString (d_obj, "_capsule");
          if (!d_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "d must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (d_obj)->tp_name);
              return NULL;
            }
        }
      d = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          d_cap, "doppler.detection.lockdet");
      Py_DECREF (d_cap);
      if (!d)
        return NULL;
    }
  dp_lockdet_state_t *e = NULL;
  if (e_obj != Py_None)
    {
      PyObject *e_cap = e_obj;
      Py_INCREF (e_cap);
      if (!PyCapsule_CheckExact (e_cap))
        {
          Py_DECREF (e_cap);
          e_cap = PyObject_GetAttrString (e_obj, "_capsule");
          if (!e_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "e must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (e_obj)->tp_name);
              return NULL;
            }
        }
      e = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          e_cap, "doppler.detection.lockdet");
      Py_DECREF (e_cap);
      if (!e)
        return NULL;
    }
  dp_lockdet_state_t *f = NULL;
  if (f_obj != Py_None)
    {
      PyObject *f_cap = f_obj;
      Py_INCREF (f_cap);
      if (!PyCapsule_CheckExact (f_cap))
        {
          Py_DECREF (f_cap);
          f_cap = PyObject_GetAttrString (f_obj, "_capsule");
          if (!f_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "f must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (f_obj)->tp_name);
              return NULL;
            }
        }
      f = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          f_cap, "doppler.detection.lockdet");
      Py_DECREF (f_cap);
      if (!f)
        return NULL;
    }
  dp_lockdet_state_t *g = NULL;
  if (g_obj != Py_None)
    {
      PyObject *g_cap = g_obj;
      Py_INCREF (g_cap);
      if (!PyCapsule_CheckExact (g_cap))
        {
          Py_DECREF (g_cap);
          g_cap = PyObject_GetAttrString (g_obj, "_capsule");
          if (!g_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "g must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (g_obj)->tp_name);
              return NULL;
            }
        }
      g = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          g_cap, "doppler.detection.lockdet");
      Py_DECREF (g_cap);
      if (!g)
        return NULL;
    }
  dp_lockdet_state_t *h = NULL;
  if (h_obj != Py_None)
    {
      PyObject *h_cap = h_obj;
      Py_INCREF (h_cap);
      if (!PyCapsule_CheckExact (h_cap))
        {
          Py_DECREF (h_cap);
          h_cap = PyObject_GetAttrString (h_obj, "_capsule");
          if (!h_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "h must be the doppler.detection.lockdet capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (h_obj)->tp_name);
              return NULL;
            }
        }
      h = (dp_lockdet_state_t *)PyCapsule_GetPointer (
          h_cap, "doppler.detection.lockdet");
      Py_DECREF (h_cap);
      if (!h)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  int         _rc
      = dp_lock_combine_watch (self->handle, a, b, c, d, e, f, g, h, &_why);
  if (_rc != 0)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                      "watch: the flags were refused", (long long)_rc);
      return NULL;
    }
  /* retain: the kernel keeps `a`, so this object keeps its owner
     until the next call replaces it. */
  Py_INCREF (a_obj);
  Py_XSETREF (self->_jm_retain_watch_a, a_obj);
  /* retain: the kernel keeps `b`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (b_obj != Py_None)
    Py_INCREF (b_obj);
  Py_XSETREF (self->_jm_retain_watch_b, b_obj != Py_None ? b_obj : NULL);
  /* retain: the kernel keeps `c`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (c_obj != Py_None)
    Py_INCREF (c_obj);
  Py_XSETREF (self->_jm_retain_watch_c, c_obj != Py_None ? c_obj : NULL);
  /* retain: the kernel keeps `d`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (d_obj != Py_None)
    Py_INCREF (d_obj);
  Py_XSETREF (self->_jm_retain_watch_d, d_obj != Py_None ? d_obj : NULL);
  /* retain: the kernel keeps `e`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (e_obj != Py_None)
    Py_INCREF (e_obj);
  Py_XSETREF (self->_jm_retain_watch_e, e_obj != Py_None ? e_obj : NULL);
  /* retain: the kernel keeps `f`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (f_obj != Py_None)
    Py_INCREF (f_obj);
  Py_XSETREF (self->_jm_retain_watch_f, f_obj != Py_None ? f_obj : NULL);
  /* retain: the kernel keeps `g`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (g_obj != Py_None)
    Py_INCREF (g_obj);
  Py_XSETREF (self->_jm_retain_watch_g, g_obj != Py_None ? g_obj : NULL);
  /* retain: the kernel keeps `h`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (h_obj != Py_None)
    Py_INCREF (h_obj);
  Py_XSETREF (self->_jm_retain_watch_h, h_obj != Py_None ? h_obj : NULL);
  Py_RETURN_NONE;
}

static PyObject *
LockCombineObj_set_rates (LockCombineObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "flag", "interval", "p_miss", "p_false", NULL };
  PyObject    *flag_obj  = NULL;
  unsigned long long flag_raw = 0ULL;
  double             interval = 0.0;
  double             p_miss   = 0.0;
  double             p_false  = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oddd", _kwlist, &flag_obj,
                                    &interval, &p_miss, &p_false))
    return NULL;
  if (flag_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (flag_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      flag_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((flag_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || flag_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "flag: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t flag = (size_t)flag_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  int _rc = dp_lock_combine_watch_rates (self->handle, flag, interval, p_miss,
                                         p_false, &_why);
  if (_rc != 0)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                      "set_rates: the rates were refused", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
LockCombineObj_size (LockCombineObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "rates", "span", "drop", "declare", NULL };
  PyObject    *rates_obj = NULL;
  double       span      = 600.0;
  double       drop      = 1e-3;
  double       declare   = 1e-2;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|ddd", _kwlist, &rates_obj,
                                    &span, &drop, &declare))
    return NULL;
  PyArrayObject *rates_arr
      = jm_array_arg (rates_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "rates");
  if (!rates_arr)
    {
      return NULL;
    }
  const double *rates     = (const double *)PyArray_DATA (rates_arr);
  size_t        rates_len = (size_t)PyArray_SIZE (rates_arr);
  if (!self->handle)
    {
      Py_DECREF (rates_arr);
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  int _rc = dp_lock_combine_watch_size (self->handle, rates, rates_len, span,
                                        drop, declare, &_why);
  Py_DECREF (rates_arr);
  if (_rc != 0)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                      "size: the flags could not be sized", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyStructSequence_Field LockCombineObj_report_fields[] = {
  { "drop_chance", "Chance of a false drop in the span." },
  { "drop_gap", "Average seconds between false drops." },
  { "declare_chance", "At most this chance of a false declare in the span." },
  { "declare_gap",
    "At least this many seconds between false declares, on average." },
  { "loss_time", "Average seconds until a vanished signal is reported." },
  { "declare_time",
    "Average seconds for the slowest flag to declare on a good signal." },
  { NULL, NULL },
};
static PyStructSequence_Desc LockCombineObj_report_desc = {
  "doppler.detection.LockReport",
  "What the watched flags' verify counts give. The drop figures count only "
  "time on a good signal and the declare figures only time on noise. The "
  "declare figures are bounds, however the flags are related. The two times "
  "assume level thresholds; a gap between them makes the real times longer.",
  LockCombineObj_report_fields, 6
};
static PyTypeObject *LockCombineObj_report_type = NULL;

static PyObject *
LockCombineObj_report (LockCombineObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  if (!LockCombineObj_report_type)
    {
      LockCombineObj_report_type
          = PyStructSequence_NewType (&LockCombineObj_report_desc);
      if (!LockCombineObj_report_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  dp_lock_report_t _r = dp_lock_combine_watch_report (self->handle);
  PyObject        *_o = PyStructSequence_New (LockCombineObj_report_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.drop_chance));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.drop_gap));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.declare_chance));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.declare_gap));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.loss_time));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.declare_time));
  return _o;
}
static PyObject *
LockCombine_getprop_locked (LockCombineObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_lock_combine_get_locked (self->handle)));
}
static PyObject *
LockCombine_getprop_down (LockCombineObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockCombine is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_lock_combine_get_down (self->handle));
}

static PyGetSetDef LockCombine_getset[]
    = { { "locked", (getter)LockCombine_getprop_locked, NULL,
          "Is every watched flag locked, now. False while none is watched.\n",
          NULL },
        { "down", (getter)LockCombine_getprop_down, NULL,
          "Which watched flags are down: bit i for flag i, in the order "
          "watch() took them. 0 when none is.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
LockCombineObj_destroy (LockCombineObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_lock_combine_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
LockCombineObj_enter (LockCombineObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
LockCombineObj_exit (LockCombineObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_lock_combine_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef LockCombineObj_methods[] = {

  { "watch", (PyCFunction)(void *)LockCombineObj_watch,
    METH_VARARGS | METH_KEYWORDS,
    "watch(a, b, c, d, e, f, g, h) -> None\n"
    "\n"
    "Choose the flags the answer is made of, replacing any before.\n"
    "\n"
    "Give a LockDet, or an object with one lock of its own: a Dll, a Costas,\n"
    "a CarrierNda, a SymbolSync or a RateSync. A Despreader has two, given\n"
    "as `code_lock` and `carrier_lock`. The objects are watched, not copied:\n"
    "the answer follows them.\n"
    "\n"
    "On a refusal the flags watched before are kept.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : object\n"
    "    The first flag: flag 0, bit 0 of `down`.\n"
    "b : object | None, default None\n"
    "    Flag 1.\n"
    "c : object | None, default None\n"
    "    Flag 2.\n"
    "d : object | None, default None\n"
    "    Flag 3.\n"
    "e : object | None, default None\n"
    "    Flag 4.\n"
    "f : object | None, default None\n"
    "    Flag 5.\n"
    "g : object | None, default None\n"
    "    Flag 6.\n"
    "h : object | None, default None\n"
    "    Flag 7.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    the reason the C call gives, or ``watch: the flags were refused``,\n"
    "    with the return code appended (gh-869), when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockCombine, LockDet\n"
    ">>> flag = LockDet(3.0, 3.0)\n"
    ">>> LockCombine().watch(flag, flag)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: flag 1 is flag 0 again; give each flag once\n" },
  { "set_rates", (PyCFunction)(void *)LockCombineObj_set_rates,
    METH_VARARGS | METH_KEYWORDS,
    "set_rates(flag, interval, p_miss, p_false) -> None\n"
    "\n"
    "State how often one watched flag checks, and how often a check is\n"
    "wrong.\n"
    "\n"
    "For a flag inside another object, whose detector has no set_rates() to\n"
    "call. A SymbolSync has stated its own. The numbers are cleared when the\n"
    "object's lock rule changes, and are then stated again.\n"
    "\n"
    "Every check must be independent of the last one, so a lock that looks\n"
    "at a smoothed value on every symbol has no honest numbers to give.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "flag : int\n"
    "    Which flag, from 0, in the order watch() took them.\n"
    "interval : float\n"
    "    Samples between checks; > 0.\n"
    "p_miss : float\n"
    "    Chance that one check misses on a good signal; in (0, 1).\n"
    "p_false : float\n"
    "    Chance that one check passes on noise; in (0, 1).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    the reason the C call gives, or ``set_rates: the rates were\n"
    "    refused``, with the return code appended (gh-869), when it gives\n"
    "    none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockCombine, LockDet\n"
    ">>> lock = LockCombine()\n"
    ">>> lock.watch(LockDet(3.0, 3.0))\n"
    ">>> lock.set_rates(0, interval=4000, p_miss=0.01, p_false=1e-3)\n"
    ">>> lock.size([1e6])\n"
    ">>> lock.report().drop_chance < 1e-3\n"
    "True\n" },
  { "size", (PyCFunction)(void *)LockCombineObj_size,
    METH_VARARGS | METH_KEYWORDS,
    "size(rates, span, drop, declare) -> None\n"
    "\n"
    "Choose every watched flag's verify counts, so the answer keeps a\n"
    "promise.\n"
    "\n"
    "On a good signal the answer drops with chance at most `drop` in `span`\n"
    "seconds. On noise each flag declares with chance at most `declare` in\n"
    "the same time. report() says what the counts chosen give.\n"
    "\n"
    "A flag is refused when it has not stated its rates: a guessed rate\n"
    "would size a count that means nothing. State them with set_rates().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rates : npt.NDArray[np.float64]\n"
    "    Samples a second into each flag's object, one a flag; a single one\n"
    "    is for all of them.\n"
    "span : float, default 600.0\n"
    "    Seconds the two chances are over.\n"
    "drop : float, default 1e-3\n"
    "    Chance the answer drops, on a good signal; in (0, 1).\n"
    "declare : float, default 1e-2\n"
    "    Chance any one flag declares, on noise; in (0, 1).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    the reason the C call gives, or ``size: the flags could not be\n"
    "    sized``, with the return code appended (gh-869), when it gives\n"
    "    none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockCombine, LockDet\n"
    ">>> lock = LockCombine()\n"
    ">>> lock.watch(LockDet(3.0, 3.0))\n"
    ">>> lock.size([1e6])  # doctest: +ELLIPSIS\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: flag 0 has not stated how often its checks are wrong; "
    "...\n" },
  { "report", (PyCFunction)LockCombineObj_report, METH_NOARGS,
    "report() -> LockReport record (drop_chance, drop_gap, declare_chance, "
    "declare_gap, loss_time, declare_time)\n"
    "\n"
    "What the watched flags' counts give, over the span last sized for.\n"
    "\n"
    "The drop figures count only time on a good signal, and the declare\n"
    "figures only time on noise. The declare figures are bounds, however the\n"
    "flags are related: the chance is at most `declare_chance` and the\n"
    "average gap at least `declare_gap`.\n"
    "\n"
    "The two times assume level thresholds (`up_thresh` equal to\n"
    "`down_thresh`). With a gap between them the real times are longer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "LockReport\n"
    "    The report. Every figure is NaN before a size(), and after a flag\n"
    "    has lost its stated rates.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockCombine, LockDet\n"
    ">>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)\n"
    ">>> code.set_rates(4000, 0.01, 1e-3)\n"
    ">>> timing.set_rates(30000, 0.01, 1e-3)\n"
    ">>> lock = LockCombine()\n"
    ">>> lock.watch(code, timing)\n"
    ">>> lock.size([1e6])\n"
    ">>> r = lock.report()\n"
    ">>> r.drop_chance < 1e-3, r.loss_time < 0.03\n"
    "(True, True)\n" },
  { "destroy", (PyCFunction)LockCombineObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)LockCombineObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a LockCombine be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "LockCombine\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)LockCombineObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the LockCombine.\n"
    "\n"
    "Equivalent to calling `destroy()`. Returns ``None``, so an exception\n"
    "raised inside the `with` body propagates normally; this never\n"
    "suppresses one.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "exc_type : object | None\n"
    "    Exception class, or None. Ignored.\n"
    "exc : object | None\n"
    "    Exception instance, or None. Ignored.\n"
    "tb : object | None\n"
    "    Traceback object, or None. Ignored.\n" },
  { NULL, NULL, 0, NULL }
};

static PyTypeObject LockCombineObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.detection.LockCombine",
  .tp_basicsize                           = sizeof (LockCombineObject),
  .tp_dealloc                             = (destructor)LockCombineObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "One lock answer from several lock flags.\n"
    "\n"
    "Watch the objects whose locks matter, then read `locked`. That needs no\n"
    "numbers. size() is for a promise about the answer: how often it may drop "
    "on\n"
    "a good signal, and how often a flag may declare on noise.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockCombine, LockDet\n"
    ">>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)\n"
    ">>> lock = LockCombine()\n"
    ">>> lock.watch(code, timing)\n"
    ">>> code.step(5.0), lock.locked, lock.down\n"
    "(1, False, 2)\n"
    ">>> timing.step(0.9), lock.locked, lock.down\n"
    "(1, True, 0)\n",
  .tp_methods = LockCombineObj_methods,
  .tp_getset  = LockCombine_getset,
  .tp_new     = LockCombineObj_new,
  .tp_init    = (initproc)LockCombineObj_init,
};
