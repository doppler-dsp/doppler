/*
 * ber_ext.c — Python extension module ber
 *
 * Objects: BerMeter, FrameMeter
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/ber/ber_core.h"

#ifndef JM_ARRAY_ARG_DEFINED
#define JM_ARRAY_ARG_DEFINED
/* Convert a Python argument for an array parameter to an ndarray of
 * `typenum` meeting `requirements` -- PyArray_FROM_OTF, except that for a
 * one-byte element type a byte buffer (bytes, bytearray, memoryview) is its
 * bytes, one element per byte (gh-1700). `name` is the parameter, for the
 * message. `hint` is its declared str_hint, or NULL. Declaring one is the
 * opt-in to refusing text (gh-1824): a str, or a bytes numpy would parse as
 * a number, and a str's refusal ends with the hint (gh-1756). With NULL,
 * numpy converts a str as it converts anything else. Returns a new
 * reference, or NULL with an exception. */
static inline PyArrayObject *
jm_array_arg_hint (PyObject *obj, int typenum, int requirements,
                   const char *name, const char *hint)
{
  int one_byte = typenum == NPY_UINT8 || typenum == NPY_INT8;
  int text     = PyUnicode_Check (obj) || (!one_byte && PyBytes_Check (obj));
  if (hint && text)
    {
      /* The hint says where text goes instead: a str's refusal only. */
      int say = PyUnicode_Check (obj);
      PyErr_Format (PyExc_TypeError,
                    "%s must be an array of numbers, not %.200s%s%s", name,
                    Py_TYPE (obj)->tp_name, say ? ": " : "", say ? hint : "");
      return NULL;
    }
  if (one_byte && !PyArray_Check (obj) && PyObject_CheckBuffer (obj))
    {
      PyObject *view = PyMemoryView_FromObject (obj);
      if (!view)
        return NULL;
      if (PyMemoryView_GET_BUFFER (view)->itemsize == 1)
        {
          PyObject *raw = PyArray_FromBuffer (
              view, PyArray_DescrFromType (typenum), -1, 0);
          Py_DECREF (view);
          if (!raw)
            return NULL;
          PyObject *arr = PyArray_FROM_OTF (raw, typenum, requirements);
          Py_DECREF (raw);
          return (PyArrayObject *)arr;
        }
      Py_DECREF (view);
    }
  return (PyArrayObject *)PyArray_FROM_OTF (obj, typenum, requirements);
}
/* `unused` (gh-1747): emitted into every extension translation unit,
 * including one that takes no array, or calls only jm_array_arg_hint above
 * -- which needs no mark, since this wrapper always calls it. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline PyArrayObject *
jm_array_arg (PyObject *obj, int typenum, int requirements, const char *name)
{
  return jm_array_arg_hint (obj, typenum, requirements, name, NULL);
}
#endif /* JM_ARRAY_ARG_DEFINED */

#ifndef JM_INFLIGHT_DEFINED
#define JM_INFLIGHT_DEFINED
/* gh-2272: the GIL-free calls running on one object, so its explicit
 * teardown can wait for them instead of freeing under them. `n` is read
 * and written only with the GIL held. `idle` exists only once a teardown
 * has had to wait: that teardown holds it, and the last call to leave
 * gives it back. */
typedef struct
{
  Py_ssize_t         n;
  int                waiting;
  PyThread_type_lock idle;
} jm_inflight_t;

#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline void
jm_inflight_enter (jm_inflight_t *g)
{
  g->n++;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline void
jm_inflight_leave (jm_inflight_t *g)
{
  if (--g->n == 0 && g->waiting)
    {
      g->waiting = 0;
      PyThread_release_lock (g->idle);
    }
}

/* Called with the GIL held, after the object refuses new calls. Returns
 * with none running: 0, or -1 with MemoryError when no lock could be had,
 * in which case nothing has been waited for. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline int
jm_inflight_wait (jm_inflight_t *g)
{
  while (g->n > 0)
    {
      if (!g->idle)
        {
          g->idle = PyThread_allocate_lock ();
          if (!g->idle)
            {
              PyErr_NoMemory ();
              return -1;
            }
        }
      /* Take the lock, then block on it again with the GIL released:
       * the last jm_inflight_leave releases it. The GIL is dropped by
       * function here, not by the macro pair, so the macro still marks
       * exactly the calls a binding runs without it. */
      (void)PyThread_acquire_lock (g->idle, NOWAIT_LOCK);
      g->waiting        = 1;
      PyThreadState *ts = PyEval_SaveThread ();
      (void)PyThread_acquire_lock (g->idle, WAIT_LOCK);
      PyEval_RestoreThread (ts);
      PyThread_release_lock (g->idle);
    }
  return 0;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline void
jm_inflight_free (jm_inflight_t *g)
{
  if (g->idle)
    {
      PyThread_free_lock (g->idle);
      g->idle = NULL;
    }
}
#endif /* JM_INFLIGHT_DEFINED */

#ifndef JM_CAPSULE_LEND_DEFINED
#define JM_CAPSULE_LEND_DEFINED
/* gh-2328: a lent capsule's context is the object that owns its pointer.
 * The destructor releases that reference and nothing else -- the pointer is
 * the owner's to free -- so whoever keeps the capsule keeps the owner. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static void
jm_capsule_lend_release (PyObject *cap)
{
  Py_XDECREF ((PyObject *)PyCapsule_GetContext (cap));
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static PyObject *
jm_capsule_lend (void *ptr, const char *name, PyObject *owner)
{
  PyObject *cap = PyCapsule_New (ptr, name, jm_capsule_lend_release);
  if (!cap)
    return NULL;
  Py_INCREF (owner);
  if (PyCapsule_SetContext (cap, owner) < 0)
    {
      Py_DECREF (owner);
      Py_DECREF (cap);
      return NULL;
    }
  return cap;
}
#endif /* JM_CAPSULE_LEND_DEFINED */

#ifndef JM_OSERROR_DEFINED
#define JM_OSERROR_DEFINED
/* gh-3208: raise OSError(err, "<text>: <the system's reason>", filename).
 * Steals `text`, which may be NULL for the reason alone; `filename` is
 * borrowed and may be NULL. OSError picks its subclass from `err`. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static void
jm_oserror (int err, PyObject *text, PyObject *filename)
{
  if (!text && PyErr_Occurred ())
    return; /* the text could not be made */
#ifdef _MSC_VER
#pragma warning(suppress : 4996) /* strerror: read at once, GIL held */
#endif
  const char *reason = strerror (err);
  PyObject   *msg    = PyUnicode_DecodeLocale (reason, "surrogateescape");
  if (msg && text)
    {
      PyObject *why = msg;
      msg           = PyUnicode_FromFormat ("%U: %U", text, why);
      Py_DECREF (why);
    }
  Py_XDECREF (text);
  if (!msg)
    return;
  PyObject *exc = PyObject_CallFunction (PyExc_OSError, "iOO", err, msg,
                                         filename ? filename : Py_None);
  Py_DECREF (msg);
  if (!exc)
    return;
  PyErr_SetObject ((PyObject *)Py_TYPE (exc), exc);
  Py_DECREF (exc);
}
#endif /* JM_OSERROR_DEFINED */

#include "ber_ext_ber_meter.c"
#include "ber_ext_frame_meter.c"

static PyObject *
_bind_ber_theory_ser (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "m", "esn0", NULL };
  int          m         = 0;
  double       esn0      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "id", _kwlist, &m, &esn0))
    return NULL;
  return PyFloat_FromDouble (dp_ber_theory_ser (m, esn0));
}

static PyObject *
_bind_ber_theory_ber (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "m", "esn0", NULL };
  int          m         = 0;
  double       esn0      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "id", _kwlist, &m, &esn0))
    return NULL;
  return PyFloat_FromDouble (dp_ber_theory_ber (m, esn0));
}

static PyObject *
_bind_ber_esn0_db_for_ser (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "m", "ser", NULL };
  int          m         = 0;
  double       ser       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "id", _kwlist, &m, &ser))
    return NULL;
  return PyFloat_FromDouble (dp_ber_esn0_db_for_ser (m, ser));
}

static PyObject *
_bind_ber_evm_scatter_floor_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "m", NULL };
  int          m         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &m))
    return NULL;
  return PyFloat_FromDouble (dp_ber_evm_scatter_floor_db (m));
}

static PyObject *
_bind_ber_evm_ideal_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "esn0_db", NULL };
  double       esn0_db   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &esn0_db))
    return NULL;
  return PyFloat_FromDouble (dp_ber_evm_ideal_db (esn0_db));
}

static PyObject *
_bind_ber_settle_syms (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]  = { "bn_timing", "bn_carrier", NULL };
  double       bn_timing  = 0.0;
  double       bn_carrier = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &bn_timing,
                                    &bn_carrier))
    return NULL;
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_settle_syms (bn_timing, bn_carrier));
}

static PyObject *
_bind_ber_lock_symbol (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[]   = { "flags", "sustain", "min_frac", NULL };
  PyObject          *flags_obj   = NULL;
  PyObject          *sustain_obj = NULL;
  unsigned long long sustain_raw = 200;
  double             min_frac    = 0.9;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|Od", _kwlist, &flags_obj,
                                    &sustain_obj, &min_frac))
    return NULL;
  if (sustain_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (sustain_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      sustain_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((sustain_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || sustain_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "sustain: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         sustain   = (size_t)sustain_raw;
  PyArrayObject *flags_arr = (PyArrayObject *)jm_array_arg (
      flags_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "flags");
  if (!flags_arr)
    {
      return NULL;
    }
  const uint8_t *flags     = (const uint8_t *)PyArray_DATA (flags_arr);
  size_t         flags_len = (size_t)PyArray_SIZE (flags_arr);
  int64_t        _r = dp_ber_lock_symbol (flags, flags_len, sustain, min_frac);
  Py_DECREF (flags_arr);
  return PyLong_FromLongLong ((long long)_r);
}

static PyObject *
_bind_ber_evm_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "rx", "lo", "hi", "m", NULL };
  PyObject          *rx_obj    = NULL;
  PyObject          *lo_obj    = NULL;
  unsigned long long lo_raw    = 0;
  PyObject          *hi_obj    = NULL;
  unsigned long long hi_raw    = 0;
  int                m         = 4;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OOi", _kwlist, &rx_obj,
                                    &lo_obj, &hi_obj, &m))
    return NULL;
  if (lo_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (lo_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      lo_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((lo_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || lo_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "lo: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t lo = (size_t)lo_raw;
  if (hi_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (hi_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      hi_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((hi_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || hi_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "hi: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         hi     = (size_t)hi_raw;
  PyArrayObject *rx_arr = (PyArrayObject *)jm_array_arg (
      rx_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "rx");
  if (!rx_arr)
    {
      return NULL;
    }
  const float _Complex *rx     = (const float _Complex *)PyArray_DATA (rx_arr);
  size_t                rx_len = (size_t)PyArray_SIZE (rx_arr);
  double                _r     = dp_ber_evm_db (rx, rx_len, lo, hi, m);
  Py_DECREF (rx_arr);
  return PyFloat_FromDouble (_r);
}

static PyObject *
_bind_ber_settle_from (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]  = { "budget", "timing_lock", "carrier_lock", NULL };
  PyObject    *budget_obj = NULL;
  unsigned long long budget_raw       = 0ULL;
  long long          timing_lock_raw  = -1;
  long long          carrier_lock_raw = -1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|LL", _kwlist, &budget_obj,
                                    &timing_lock_raw, &carrier_lock_raw))
    return NULL;
  if (budget_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (budget_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      budget_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((budget_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || budget_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "budget: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t  budget       = (size_t)budget_raw;
  int64_t timing_lock  = (int64_t)timing_lock_raw;
  int64_t carrier_lock = (int64_t)carrier_lock_raw;
  return PyLong_FromUnsignedLongLong ((unsigned long long)dp_ber_settle_from (
      budget, timing_lock, carrier_lock));
}

static PyObject *
_bind_ber_qfunc (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "x", NULL };
  double       x         = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &x))
    return NULL;
  return PyFloat_FromDouble (dp_ber_qfunc (x));
}

static PyObject *
_bind_ber_loss_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "m", "esn0_db", "ser", NULL };
  int          m         = 0;
  double       esn0_db   = 0.0;
  double       ser       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "idd", _kwlist, &m, &esn0_db,
                                    &ser))
    return NULL;
  return PyFloat_FromDouble (dp_ber_loss_db (m, esn0_db, ser));
}

static PyStructSequence_Field _jm_fnrec_ber_confidence_fields[] = {
  { "p_hat", "Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = "
             "1, 0 at r = 0, NAN when N = 0." },
  { "lo", "Lower confidence limit." },
  { "hi", "Upper confidence limit." },
  { "rel", "Relative standard error `1/sqrt(r)`." },
  { "conf", "Confidence level used." },
  { "errors", "`r`." },
  { "symbols", "`N` (or bits, for a BER)." },
  { NULL, NULL },
};
static PyStructSequence_Desc _jm_fnrec_ber_confidence_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        _jm_fnrec_ber_confidence_fields, 7 };
static PyTypeObject *_jm_fnrec_ber_confidence_type = NULL;
static PyObject *
_bind_ber_confidence (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[]   = { "errors", "symbols", "conf", NULL };
  PyObject          *errors_obj  = NULL;
  unsigned long long errors_raw  = 0ULL;
  PyObject          *symbols_obj = NULL;
  unsigned long long symbols_raw = 0ULL;
  double             conf        = 0.99;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO|d", _kwlist, &errors_obj,
                                    &symbols_obj, &conf))
    return NULL;
  if (errors_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (errors_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      errors_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((errors_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || errors_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "errors: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t errors = (size_t)errors_raw;
  if (symbols_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (symbols_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      symbols_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((symbols_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || symbols_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "symbols: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t symbols = (size_t)symbols_raw;
  if (!_jm_fnrec_ber_confidence_type)
    {
      _jm_fnrec_ber_confidence_type
          = PyStructSequence_NewType (&_jm_fnrec_ber_confidence_desc);
      if (!_jm_fnrec_ber_confidence_type)
        {
          return NULL;
        }
    }
  dp_rate_interval_t _r = dp_ber_confidence (errors, symbols, conf);
  PyObject          *_o = PyStructSequence_New (_jm_fnrec_ber_confidence_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_hat));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.rel));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.conf));
  PyStructSequence_SET_ITEM (
      _o, 5, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  return _o;
}

static PyStructSequence_Field _jm_fnrec_ber_lock_window_fields[] = {
  { "at", "Index every flag is sustained from, or -1." },
  { "which", "The flag that decided at." },
  { "changes", "Changes of any flag after at." },
  { "first_change", "Index of the first of them, or -1." },
  { NULL, NULL },
};
static PyStructSequence_Desc _jm_fnrec_ber_lock_window_desc
    = { "doppler.ber.BerLockWindow",
        "When every lock flag came up and stayed up, and how often one "
        "changed after that. `at` is -1 when the link did not lock.",
        _jm_fnrec_ber_lock_window_fields, 4 };
static PyTypeObject *_jm_fnrec_ber_lock_window_type = NULL;
static PyObject *
_bind_ber_lock_window (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "flags", "n_flags", "limit", "sustain", "min_frac", NULL };
  PyObject          *flags_obj   = NULL;
  PyObject          *n_flags_obj = NULL;
  unsigned long long n_flags_raw = 0ULL;
  PyObject          *limit_obj   = NULL;
  unsigned long long limit_raw   = 0;
  PyObject          *sustain_obj = NULL;
  unsigned long long sustain_raw = 200;
  double             min_frac    = 0.9;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO|OOd", _kwlist, &flags_obj,
                                    &n_flags_obj, &limit_obj, &sustain_obj,
                                    &min_frac))
    return NULL;
  if (n_flags_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_flags_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_flags_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_flags_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_flags_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_flags: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n_flags = (size_t)n_flags_raw;
  if (limit_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (limit_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      limit_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((limit_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || limit_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "limit: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t limit = (size_t)limit_raw;
  if (sustain_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (sustain_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      sustain_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((sustain_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || sustain_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "sustain: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         sustain   = (size_t)sustain_raw;
  PyArrayObject *flags_arr = (PyArrayObject *)jm_array_arg (
      flags_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "flags");
  if (!flags_arr)
    {
      return NULL;
    }
  const uint8_t *flags     = (const uint8_t *)PyArray_DATA (flags_arr);
  size_t         flags_len = (size_t)PyArray_SIZE (flags_arr);
  if (!_jm_fnrec_ber_lock_window_type)
    {
      _jm_fnrec_ber_lock_window_type
          = PyStructSequence_NewType (&_jm_fnrec_ber_lock_window_desc);
      if (!_jm_fnrec_ber_lock_window_type)
        {
          Py_DECREF (flags_arr);
          return NULL;
        }
    }
  dp_ber_lock_window_t _r = dp_ber_lock_window (flags, flags_len, n_flags,
                                                limit, sustain, min_frac);
  Py_DECREF (flags_arr);
  PyObject *_o = PyStructSequence_New (_jm_fnrec_ber_lock_window_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyLong_FromLongLong ((long long)_r.at));
  PyStructSequence_SET_ITEM (
      _o, 1, PyLong_FromUnsignedLongLong ((unsigned long long)_r.which));
  PyStructSequence_SET_ITEM (
      _o, 2, PyLong_FromUnsignedLongLong ((unsigned long long)_r.changes));
  PyStructSequence_SET_ITEM (_o, 3,
                             PyLong_FromLongLong ((long long)_r.first_change));
  return _o;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef ber_module_methods[] = {
  { "ber_theory_ser", (PyCFunction)(void *)_bind_ber_theory_ser,
    METH_VARARGS | METH_KEYWORDS,
    "Coherent M-PSK symbol error rate at matched-filter Es/N0 (LINEAR, not "
    "dB). BPSK Q(sqrt(2 Es/N0)); QPSK 2Q(sqrt(Es/N0)); 8PSK 2Q(sqrt(2 Es/N0) "
    "sin(pi/8)). This is a COHERENT bound: a differentially-decoded rate is "
    "~2x it, so pairing a differential measurement with this curve invents a "
    "factor of two of implementation loss. An M outside {2, 4, 8} returns "
    "NaN: there is no closed form for it here, and another M's rate would be "
    "a fabricated answer.\n"
    "\n"
    "`BPSK: Q(sqrt(2 Es/N0))`, `QPSK: 2 Q(sqrt(Es/N0))`, `8PSK: 2 Q(sqrt(2\n"
    "Es/N0) sin(pi/8))` — the nearest-neighbour union bound, tight to well\n"
    "under a percent at any Es/N0 worth testing at.\n"
    "\n"
    "**This is a COHERENT bound.** A differentially-decoded rate is ~2x it,\n"
    "because a differential decision fails when either of its two symbols is\n"
    "wrong (measured 1.88-2.11 across M and both receiver paths). Pairing a\n"
    "differential measurement with this curve invents a factor of two of\n"
    "\"implementation loss\".\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int\n"
    "    Constellation order: 2, 4 or 8.\n"
    "esn0 : float\n"
    "    Matched-filter Es/N0 as a LINEAR ratio (not dB). At or below 0 the\n"
    "    chance rate is returned: 0.5 for BPSK, `1 - 1/M` otherwise.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The rate, or NAN for an M outside {2, 4, 8}: there is no closed\n"
    "    form for it here, and another M's rate would be a fabricated\n"
    "    answer.\n" },
  { "ber_theory_ber", (PyCFunction)(void *)_bind_ber_theory_ber,
    METH_VARARGS | METH_KEYWORDS,
    "Coherent GRAY-coded M-PSK bit error rate at Es/N0 (LINEAR). BPSK and "
    "Gray QPSK are exactly Q(sqrt(2 Eb/N0)); 8PSK uses SER/log2(M). An M "
    "outside {2, 4, 8} returns NaN.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int\n"
    "    Constellation order: 2, 4 or 8.\n"
    "esn0 : float\n"
    "    Es/N0 as a LINEAR ratio (not dB), >= 0. A value <= 0 (no signal)\n"
    "    gives the chance rate 0.5, as dp_ber_theory_ser() gives its own\n"
    "    chance rate there; a negative ratio no longer reaches `sqrt` and\n"
    "    returns NaN. 0.5 is a chosen value, not the formulas' limit: BPSK\n"
    "    and QPSK reach it as esn0 -> 0+, but 8PSK's `SER/log2 M` reaches\n"
    "    1/3, so its curve steps from 0.5 to 1/3 just above 0.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The bit error rate, or NAN for an unsupported M.\n" },
  { "ber_esn0_db_for_ser", (PyCFunction)(void *)_bind_ber_esn0_db_for_ser,
    METH_VARARGS | METH_KEYWORDS,
    "Es/N0 (dB) at which the coherent bound equals `ser`. How an "
    "implementation loss is quoted honestly: convert the MEASURED rate to the "
    "Es/N0 theory would need to produce it, and subtract. A loss in dB is "
    "comparable across M and across operating points; a ratio of rates is "
    "not. Returns NAN when no Es/N0 from -10 to 40 dB produces the rate: ser "
    "<= 0, ser above the bound at -10 dB, or ser below the bound at 40 dB. "
    "Those are NOT clamped to -10 or 40 dB, so test with isnan() and write "
    "gates as !(loss <= limit), since a loss > limit comparison is false for "
    "NaN. An M outside {2, 4, 8} also returns NaN.\n"
    "\n"
    "How an implementation loss is quoted honestly: convert the MEASURED\n"
    "rate to the Es/N0 theory would need to produce it, and subtract. A loss\n"
    "in dB is comparable across M and across operating points; a ratio of\n"
    "rates is not.\n"
    "\n"
    "Bisects dp_ber_theory_ser(), which is monotone decreasing, over -10 to\n"
    "40 dB. The endpoints are in-bracket: a rate equal to the bound at\n"
    "either end returns that end.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int\n"
    "    Constellation order: 2, 4 or 8.\n"
    "ser : float\n"
    "    Measured symbol error rate, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The Es/N0 in dB, or NAN when no Es/N0 from -10 to 40 dB produces\n"
    "    the rate: `ser <= 0` (a zero SER is a perfect link, which no finite\n"
    "    Es/N0 yields), `ser` above the bound at -10 dB (a rate the link\n"
    "    cannot reach even at -10 dB), and `ser` below the bound at 40 dB,\n"
    "    and an M outside {2, 4, 8}. Those are NOT clamped to -10 or 40: a\n"
    "    bracket value reads like a measurement, so an out-of-range rate\n"
    "    would fabricate an answer. Test for it with isnan(), and write\n"
    "    gates as `!(loss <= limit)`: a `loss > limit` comparison is false\n"
    "    for NaN and passes silently. `dp_ber_esn0_db_for_ser (2, 0.0)` is\n"
    "    NAN; `dp_ber_esn0_db_for_ser (2, 1e-3)` is 6.79 dB, the BPSK\n"
    "    SER=1e-3 anchor.\n" },
  { "ber_evm_scatter_floor_db",
    (PyCFunction)(void *)_bind_ber_evm_scatter_floor_db,
    METH_VARARGS | METH_KEYWORDS,
    "EVM (dB) of an M-PSK constellation at a UNIFORMLY RANDOM rotation -- the "
    "FLOOR of a self-referenced EVM, i.e. what a completely destroyed "
    "constellation reads: -1.4 dB at BPSK, -7.0 at QPSK, -12.9 at 8PSK. ANY "
    "fixed EVM threshold must be stated against this, never against 0 dB: "
    "'scattered reads ~0 dB' is the BPSK limit only, and at 8PSK a stream "
    "with no carrier recovery reads the same -12.9 dB a healthy 13 dB link "
    "does, so a `< -12.0` assertion is satisfied by pure noise. The room "
    "between 'on the bound at the SER=1e-3 anchor' and 'completely broken' "
    "collapses as M grows (5.4 / 3.3 / 2.8 dB), so at high M the EVM cannot "
    "carry a verdict alone. Not to be confused with the NOISE floor -(Es/N0). "
    "M < 2 returns NaN.\n"
    "\n"
    "The FLOOR of a self-referenced EVM: what a completely destroyed\n"
    "constant-modulus constellation reads. Slicing a unit-modulus point at a\n"
    "uniformly random phase to its nearest of M neighbours leaves `E|e|^2 =\n"
    "2 - 2 sin(pi/M)/(pi/M)`: **-1.4 dB at BPSK, -7.0 at QPSK, -12.9 at\n"
    "8PSK**.\n"
    "\n"
    "**Any fixed EVM threshold must be stated against this, never against 0\n"
    "dB.** \"Scattered reads ~0 dB\" is the BPSK limit only. At 8PSK a "
    "stream\n"
    "with no carrier recovery at all reads -12.9 dB — which is also what a\n"
    "perfectly healthy 13 dB link reads — so a `< -12.0` assertion is\n"
    "satisfied by pure noise. That was live in this repo's own receiver\n"
    "tests until 2026-07-27. The room between \"on the bound at the SER=1e-3\n"
    "anchor\" and \"completely broken\" collapses as M grows: 5.4 dB at "
    "BPSK,\n"
    "3.3 at QPSK, 2.8 at 8PSK, so at high M the EVM cannot carry a verdict\n"
    "by itself.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int\n"
    "    Constellation order; any M >= 2.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The floor in dB, or NAN for M < 2, which is no constellation.\n" },
  { "ber_evm_ideal_db", (PyCFunction)(void *)_bind_ber_evm_ideal_db,
    METH_VARARGS | METH_KEYWORDS,
    "What dp_ber_evm_db() reads on an ideal stream at esn0_db.\n"
    "\n"
    "The meter's NOISE floor, the counterpart of the scatter floor above: a\n"
    "perfectly synchronised stream at Es/N0 with no decision errors. The\n"
    "meter scales its window to unit TOTAL power, signal plus noise, so with\n"
    "`r = Es/N0` the error against the unit decision is `E|e|^2 = 2 - 2\n"
    "sqrt(r/(1+r))`, which is NOT `1/r`: at 20 dB it reads -20.03 dB, at 10\n"
    "dB -10.31 dB, at 5 dB -5.91 dB. A receiver's implementation loss is its\n"
    "EVM minus this, never its EVM plus Es/N0: against -Es/N0 an ideal\n"
    "receiver already reads 0.9 dB better at 5 dB, so that reference hides\n"
    "that much loss. Decision errors (below about 5 dB at BPSK) pull a real\n"
    "reading under this; it is the noise-only ideal, the same for every M.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "esn0_db : float\n"
    "    Es/N0, dB.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The ideal reading in dB.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ber import ber_evm_ideal_db\n"
    ">>> [round(ber_evm_ideal_db(e), 2) for e in (20.0, 10.0, 5.0)]\n"
    "[-20.03, -10.31, -5.91]\n" },
  { "ber_settle_syms", (PyCFunction)(void *)_bind_ber_settle_syms,
    METH_VARARGS | METH_KEYWORDS,
    "Symbols to discard before a steady-state measurement means anything: "
    "2*(5/bn_timing + 5/bn_carrier). Three factors, and skipping any produces "
    "a confident wrong number -- 5/Bn per loop is the standard second-order "
    "settling time (in SYMBOLS, since both bn are symbol-rate normalised); "
    "the two budgets ADD because the loops are cascaded (the carrier "
    "discriminator reads the on-time strobe, so it cannot converge until "
    "timing has); and the sum DOUBLES for joint tracking. This is a FLOOR, "
    "not the answer: take the max of it and every lock indicator the receiver "
    "publishes. Pass a loop's bn as 0 if it is not running.\n"
    "\n"
    "`2 * (5/bn_timing + 5/bn_carrier)`. Three factors, and skipping any of\n"
    "them produces a confident wrong number: 5/Bn per loop is the standard\n"
    "second-order settling time (in symbols, because both `bn` are\n"
    "normalised to the SYMBOL rate); the two budgets ADD because the loops\n"
    "are CASCADED (the carrier discriminator reads the on-time strobe, so it\n"
    "cannot converge until timing has); and the sum DOUBLES for joint\n"
    "tracking, where each loop sees the other's transient as a disturbance.\n"
    "\n"
    "This is a floor, not the answer — take the max of it and every lock\n"
    "indicator the receiver publishes, plus the handover instant again if\n"
    "one is enabled. Pass a loop's `bn` as 0 if it is not running.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bn_timing : float\n"
    "    Timing-loop noise bandwidth, normalized to the symbol rate; <= 0\n"
    "    drops that loop's term.\n"
    "bn_carrier : float\n"
    "    Carrier-loop noise bandwidth, normalized to the symbol rate; <= 0\n"
    "    drops that loop's term.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The budget in symbols, truncated to an integer; 0 when neither loop\n"
    "    runs.\n" },
  { "ber_lock_symbol", (PyCFunction)(void *)_bind_ber_lock_symbol,
    METH_VARARGS | METH_KEYWORDS,
    "First symbol from which a verify-counted lock flag is SUSTAINED, or -1 "
    "for 'never locked'. Sustained means `sustain` consecutive symbols high "
    "AND at least `min_frac` of everything after that point high too: the run "
    "rejects a single lucky decision, the fraction rejects a detector that "
    "declares early then flaps. Dating the lock by the FINAL contiguous run "
    "instead is right with no noise and badly wrong with it -- one late dip "
    "once moved a reported lock from 415 to 2286 and left no measurement "
    "window at all. The -1 is deliberate: it forces the caller to say 'never "
    "locked' rather than quietly measure a transient.\n"
    "\n"
    "\"Sustained\" is sustain consecutive symbols high AND at least min_frac\n"
    "of everything after that point high too. Both halves carry weight: the\n"
    "run rejects a single lucky decision, the fraction rejects a detector\n"
    "that declares early then flaps. Dating the lock by the FINAL contiguous\n"
    "run instead is right with no noise and badly wrong with it — one late\n"
    "dip once moved a reported lock from 415 to 2286 and left no measurement\n"
    "window.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "flags : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Per-symbol lock flags, nonzero = locked; NULL gives -1.\n"
    "sustain : int, default 200\n"
    "    Consecutive locked symbols required; 0 selects 200.\n"
    "min_frac : float, default 0.9\n"
    "    Fraction of the remaining record that must be locked, in (0, 1]; a\n"
    "    value <= 0 (or NaN) selects 0.9.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The symbol index, or -1 for \"never locked\" — the honest answer,\n"
    "    which forces the caller to say so rather than measure a transient.\n"
    "    64-bit, so an index past 2^31 symbols is returned whole rather than\n"
    "    truncated.\n" },
  { "ber_evm_db", (PyCFunction)(void *)_bind_ber_evm_db,
    METH_VARARGS | METH_KEYWORDS,
    "Self-referenced EVM (dB) over an EXPLICIT window [lo, hi): each symbol "
    "against the stream's OWN hard decision, with the constellation rotation "
    "estimated from the data. References neither the transmitted symbols nor "
    "a lag, so it cannot be fooled by an alignment search. A locked "
    "matched-filter output reads near -(Es/N0) -- exactly "
    "ber_evm_ideal_db(esn0_db), the window being scaled to unit total power "
    "(an I/Q-plane quantity -- no factor of two; quoting one flatters the "
    "result by 3 dB). Read it against ber_evm_scatter_floor_db(m), NEVER "
    "against 0 dB. The window is explicit because BER and EVM must be "
    "measured on the SAME one: a convenience back-half default scores a "
    "different window than the error rate did, and the two eventually "
    "disagree in a way that reads as a receiver defect rather than the "
    "harness bug it is. Returns 0.0 for a window under 20 symbols. M < 2 "
    "returns NaN.\n"
    "\n"
    "Scores each symbol against the stream's OWN hard decision, with the\n"
    "constellation rotation estimated from the data — so it references\n"
    "neither the transmitted symbols nor a lag, and cannot be fooled by an\n"
    "alignment search. At a matched-filter output the error vector IS the\n"
    "complex noise, so a locked stream reads near -(Es/N0) -- exactly, the\n"
    "window being scaled to unit total power, dp_ber_evm_ideal_db(). EVM is\n"
    "an I/Q-plane quantity: there is no factor of two — that belongs to an\n"
    "I-only measurement, and quoting it flatters the result by 3 dB.\n"
    "\n"
    "**Pass the real `m`**, and read the result against\n"
    "ber_evm_scatter_floor_db(m), never against 0 dB.\n"
    "\n"
    "The window is EXPLICIT because BER and EVM must be measured on the SAME\n"
    "one. A convenience \"back half\" default silently scores a different\n"
    "window than the error rate did, and the two eventually disagree in a\n"
    "way that reads as a receiver defect rather than the harness bug it is.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx : npt.NDArray[np.complex64]\n"
    "    Symbol-rate complex samples (matched-filter output). NULL gives\n"
    "    0.0.\n"
    "lo : int, default 0\n"
    "    First symbol of the window (inclusive).\n"
    "hi : int, default 0\n"
    "    One past the last symbol; clamped to rx_len.\n"
    "m : int, default 4\n"
    "    Constellation order the stream carries (2, 4, 8, ...).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    EVM in dB, 0.0 (\"no lock\") for a window under 20 symbols, or NAN\n"
    "    for M < 2, which is no constellation.\n" },
  { "ber_settle_from", (PyCFunction)(void *)_bind_ber_settle_from,
    METH_VARARGS | METH_KEYWORDS,
    "Where a steady-state measurement may start: max(budget, timing lock, "
    "carrier lock). The analytic budget and the receiver's own indicators are "
    "both fallible in the SAME direction, so whichever settles last decides. "
    "There was a fourth term until doppler#877: a receiver that handed the "
    "carrier from an NDA discriminator to a decision-directed one settled "
    "last of all, contributing its instant PLUS the budget again (measured on "
    "8PSK: handover at symbol 2525 against a 2000-symbol budget, and 5.95x "
    "the coherent bound if the window started at 2000 rather than 4525). No "
    "receiver in this library hands over any more, so the term went with the "
    "handover rather than remaining as an argument that could only be passed "
    "-1. Pass -1 for an indicator the receiver does not publish, which is "
    "what ber_lock_symbol() returns for 'never locked'. A -1 timing or "
    "carrier lock means there is NO valid steady-state window -- check that "
    "yourself before trusting the return.\n"
    "\n"
    "The POLICY for where a steady-state window may start, in one place:\n"
    "`max(budget, timing lock, carrier lock)`. The analytic budget and the\n"
    "receiver's own indicators are both fallible in the SAME direction, so\n"
    "whichever settles last decides.\n"
    "\n"
    "There was a fourth term until doppler#877. A receiver that handed the\n"
    "carrier from an NDA discriminator to a decision-directed one settled\n"
    "last of all — the handover fired after every lock indicator and the new\n"
    "loop then had its own transient, so it contributed `its instant + the\n"
    "budget again` (measured on 8PSK at its SER=1e-3 anchor: handover at\n"
    "symbol 2525 against a 2000-symbol budget, and 5.95x the coherent bound\n"
    "if the window started at 2000 rather than 4525). No receiver in this\n"
    "library hands over any more, so the term went with the handover rather\n"
    "than remaining as an argument that could only be passed -1.\n"
    "\n"
    "Pass -1 for any indicator the receiver does not publish (which is what\n"
    "dp_ber_lock_symbol() returns for \"never locked\"). **A -1 timing or\n"
    "carrier lock means there is NO valid steady-state window** — check that\n"
    "yourself before trusting the return.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "budget : int\n"
    "    dp_ber_settle_syms() of the loops in use.\n"
    "timing_lock : int, default -1\n"
    "    dp_ber_lock_symbol() of the timing flag, or -1.\n"
    "carrier_lock : int, default -1\n"
    "    dp_ber_lock_symbol() of the carrier flag, or -1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    First symbol of the measurement window.\n" },
  { "ber_qfunc", (PyCFunction)(void *)_bind_ber_qfunc,
    METH_VARARGS | METH_KEYWORDS,
    "Gaussian tail `Q(x) = P(N(0,1) > x)`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    Threshold in standard deviations; any real value.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    `0.5 * erfc(x / sqrt(2))`, between 0 and 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ber import ber_qfunc\n"
    ">>> ber_qfunc(0.0), round(ber_qfunc(1.959964), 4)\n"
    "(0.5, 0.025)\n" },
  { "ber_loss_db", (PyCFunction)(void *)_bind_ber_loss_db,
    METH_VARARGS | METH_KEYWORDS,
    "Implementation loss: the dB a receiver gives away against theory.\n"
    "\n"
    "`esn0_db - dp_ber_esn0_db_for_ser(m, ser)`: how much less Es/N0 the\n"
    "coherent bound needs for the rate measured. Positive is a loss. A loss\n"
    "in dB is comparable across constellations and operating points; a ratio\n"
    "of rates is not. BerMeter.loss() gives the same with its interval.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int\n"
    "    Constellation order: 2, 4 or 8.\n"
    "esn0_db : float\n"
    "    Matched-filter Es/N0 of the measurement, dB.\n"
    "ser : float\n"
    "    Measured SYMBOL error rate. For BPSK it is the bit error rate too.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The loss in dB, or NAN wherever dp_ber_esn0_db_for_ser() is: a rate\n"
    "    of 0 is not a loss of 0 dB, it is no measurement of one.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ber import ber_loss_db, ber_theory_ser\n"
    ">>> round(ber_loss_db(4, 10.0, ber_theory_ser(4, 10 ** 0.9)), 6)\n"
    "1.0\n"
    ">>> ber_loss_db(4, 10.0, 0.0)\n"
    "nan\n" },
  { "ber_confidence", (PyCFunction)(void *)_bind_ber_confidence,
    METH_VARARGS | METH_KEYWORDS,
    "Confidence interval for a run stopped on an ERROR count.\n"
    "\n"
    "Both quantiles come from doppler's own inverse regularized incomplete\n"
    "gamma rather than a second copy of one: `det_threshold_noncoherent(q,\n"
    "r)` returns the `b` with `marcum_q(r, 0, b) = q`, and `marcum_q(r, 0,\n"
    "b) = Q(r, b^2/2)`, so `chi2_q(2r)/2 = 0.5 *\n"
    "det_threshold_noncoherent(1-q, r)^2`. At `r = 1` that reduces to the\n"
    "closed form and the interval is `[-ln(1-a/2)/N, -ln(a/2)/N]` — no\n"
    "normal approximation anywhere, so it stays honest at the small error\n"
    "counts where a Wald interval is worst. Verified bit-identical to\n"
    "SciPy's `chi2.ppf` at r = 1, 2, 20, 200 and 1000.\n"
    "\n"
    "With `r = 0` there is no point estimate, but the one-sided upper limit\n"
    "`-ln(alpha)/N` still holds and is returned — the honest way to report\n"
    "\"no errors in N symbols\".\n"
    "\n"
    "The Gamma law is exact as errors become rare. Where they are not, as in\n"
    "a handful of frames, the interval is wider than it need be, and its\n"
    "upper limit is held at 1, which no rate exceeds (doppler#4120). For a\n"
    "rate over a FIXED number of trials use dp_det_rate_interval() instead.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "errors : int\n"
    "    Errors counted, r.\n"
    "symbols : int\n"
    "    Trials counted, N (symbols, or bits for a BER).\n"
    "conf : float, default 0.99\n"
    "    Two-sided confidence level in (0, 1); anything else selects\n"
    "    #DP_BER_CONF (0.99).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    The interval. `p_hat` is `(r-1)/(N-1)` for r >= 2 and the naive\n"
    "    `r/N` at r = 1; at r = 0 it is 0 with `lo` 0 and `hi` the one-sided\n"
    "    limit; with N = 0 it is NAN, `lo` 0, `hi` 1 and `rel` infinite.\n"
    "    `rel` is `1/sqrt(r)` (infinite at r = 0). No limit is above 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ber import ber_confidence\n"
    ">>> r = ber_confidence(200, 100_000)\n"
    ">>> round(r.p_hat, 5), round(r.lo, 5), round(r.hi, 5)\n"
    "(0.00199, 0.00165, 0.00238)\n"
    ">>> ber_confidence(1, 3).hi\n"
    "1.0\n" },
  { "ber_lock_window", (PyCFunction)(void *)_bind_ber_lock_window,
    METH_VARARGS | METH_KEYWORDS,
    "When a link locked, and whether it stayed locked, in one call.\n"
    "\n"
    "dp_ber_lock_all() over a table of flags, then dp_ber_lock_transitions()\n"
    "of each flag from the window's start. Score from at; changes above 0\n"
    "means the lock did not hold through the record.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "flags : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    The flags one after another, flags_len / n_flags entries each,\n"
    "    nonzero = up. In Python, a 2-D array with one row a flag, and its\n"
    "    row count as n_flags.\n"
    "n_flags : int\n"
    "    How many flags; 0 selects 1.\n"
    "limit : int, default 0\n"
    "    The last index the window may open at; 0 selects the whole record.\n"
    "sustain : int, default 200\n"
    "    Indices up in a row that open a sustained run; 0 selects 200, as\n"
    "    dp_ber_lock_symbol().\n"
    "min_frac : float, default 0.9\n"
    "    Fraction of the rest that must stay up; <= 0 selects 0.9, as\n"
    "    dp_ber_lock_symbol().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BerLockWindow\n"
    "    The window. When the link did not lock, at is -1, which is the\n"
    "    first flag that never sustained or was late, and there are no\n"
    "    changes to count. A length that is not a whole number of flags is\n"
    "    refused the same way.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import ber_lock_window\n"
    ">>> flags = np.zeros((2, 1000), np.uint8)\n"
    ">>> flags[0, 100:] = 1                  # timing, up from 100\n"
    ">>> flags[1, 300:] = 1                  # carrier, up from 300\n"
    ">>> flags[1, 600:610] = 0               # and lost for ten symbols\n"
    ">>> w = ber_lock_window(flags, n_flags=2)\n"
    ">>> w.at, w.which, w.changes, w.first_change\n"
    "(300, 1, 2, 600)\n"
    ">>> ber_lock_window(flags, n_flags=2, limit=250).at\n"
    "-1\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef ber_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "ber",
  .m_doc  = "Bit-error-rate measurement: a BerMeter that aligns a recovered "
            "bit stream to a reference and scores errors.\n"
            "\n"
            "Examples\n"
            "--------\n"
            ">>> import numpy as np\n"
            ">>> from doppler.ber import BerMeter\n"
            ">>> truth = np.random.default_rng(1).integers(0, 2, 1000, "
            "dtype=np.uint8)\n"
            ">>> rx = (1.0 - 2.0 * truth).astype(np.complex64)\n"
            ">>> m = BerMeter(m=2)\n"
            ">>> m.set_truth(truth)\n"
            ">>> m.align(rx)\n"
            "1\n"
            ">>> m.score(rx)  # all but the 256 that fixed the alignment\n"
            "744\n"
            ">>> m.errors\n"
            "0\n",
  .m_size = -1,
  .m_methods = ber_module_methods,
};

PyMODINIT_FUNC
PyInit_ber (void)
{
  import_array ();
  if (PyType_Ready (&BerMeterObjType) < 0)
    return NULL;
  if (!BerMeterObj_ser_type)
    {
      BerMeterObj_ser_type = PyStructSequence_NewType (&BerMeterObj_ser_desc);
      if (!BerMeterObj_ser_type)
        return NULL;
    }
  BerMeterObj_ber_type
      = BerMeterObj_ser_type; /* RateInterval: one public name, one type */
  if (!BerMeterObj_measure_type)
    {
      BerMeterObj_measure_type
          = PyStructSequence_NewType (&BerMeterObj_measure_desc);
      if (!BerMeterObj_measure_type)
        return NULL;
    }
  BerMeterObj_report_type
      = BerMeterObj_measure_type; /* BerReport: one public name, one type */
  BerMeterObj_interval_type
      = BerMeterObj_ser_type; /* RateInterval: one public name, one type */
  if (!BerMeterObj_loss_type)
    {
      BerMeterObj_loss_type
          = PyStructSequence_NewType (&BerMeterObj_loss_desc);
      if (!BerMeterObj_loss_type)
        return NULL;
    }
  if (PyType_Ready (&FrameMeterObjType) < 0)
    return NULL;
  FrameMeterObj_fer_type
      = BerMeterObj_ser_type; /* RateInterval: one public name, one type */
  FrameMeterObj_sync_miss_type
      = BerMeterObj_ser_type; /* RateInterval: one public name, one type */
  _jm_fnrec_ber_confidence_type
      = BerMeterObj_ser_type; /* RateInterval: one public name, one type */
  if (!_jm_fnrec_ber_lock_window_type)
    {
      _jm_fnrec_ber_lock_window_type
          = PyStructSequence_NewType (&_jm_fnrec_ber_lock_window_desc);
      if (!_jm_fnrec_ber_lock_window_type)
        return NULL;
    }
  PyObject *m = PyModule_Create (&ber_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&BerMeterObjType);
  if (PyModule_AddObject (m, "BerMeter", (PyObject *)&BerMeterObjType) < 0)
    {
      Py_DECREF (&BerMeterObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "RateInterval", (PyObject *)BerMeterObj_ser_type)
      < 0)
    {
      Py_DECREF (BerMeterObj_ser_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "BerReport", (PyObject *)BerMeterObj_measure_type)
      < 0)
    {
      Py_DECREF (BerMeterObj_measure_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "BerLoss", (PyObject *)BerMeterObj_loss_type) < 0)
    {
      Py_DECREF (BerMeterObj_loss_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&FrameMeterObjType);
  if (PyModule_AddObject (m, "FrameMeter", (PyObject *)&FrameMeterObjType) < 0)
    {
      Py_DECREF (&FrameMeterObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "BerLockWindow",
                          (PyObject *)_jm_fnrec_ber_lock_window_type)
      < 0)
    {
      Py_DECREF (_jm_fnrec_ber_lock_window_type);
      Py_DECREF (m);
      return NULL;
    }
  { /* gh-2344: [[enum]] ber_verdict -> BER_VERDICT */
    PyObject *_e = PyDict_New ();
    for (Py_ssize_t _i = 0; _e && _i < 9; _i++)
      {
        PyObject *_k = PyLong_FromLong (_enumval_8_BerMeter_ber_verdict[_i]);
        PyObject *_v = PyUnicode_FromString (_enum_8_BerMeter_ber_verdict[_i]);
        if (!_k || !_v || PyDict_SetItem (_e, _k, _v) < 0)
          Py_CLEAR (_e);
        Py_XDECREF (_k);
        Py_XDECREF (_v);
      }
    if (!_e || PyModule_AddObject (m, "BER_VERDICT", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] ber_align_refusal -> BER_ALIGN_REFUSAL */
    PyObject *_e = PyDict_New ();
    for (Py_ssize_t _i = 0; _e && _i < 8; _i++)
      {
        PyObject *_k
            = PyLong_FromLong (_enumval_8_BerMeter_ber_align_refusal[_i]);
        PyObject *_v
            = PyUnicode_FromString (_enum_8_BerMeter_ber_align_refusal[_i]);
        if (!_k || !_v || PyDict_SetItem (_e, _k, _v) < 0)
          Py_CLEAR (_e);
        Py_XDECREF (_k);
        Py_XDECREF (_v);
      }
    if (!_e || PyModule_AddObject (m, "BER_ALIGN_REFUSAL", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }

  return m;
}
