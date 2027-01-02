/*
 * detection_ext.c — Python extension module detection
 *
 * Objects: LockDet, SyncFinder, LockCombine
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/detection/detection_core.h"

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

#include "detection_ext_lock_combine.c"
#include "detection_ext_lockdet.c"
#include "detection_ext_syncword.c"

static PyObject *
_bind_marcum_q (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "m", "a", "b", NULL };
  int          m         = 0;
  double       a         = 0.0;
  double       b         = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "idd", _kwlist, &m, &a, &b))
    return NULL;
  return PyFloat_FromDouble (dp_marcum_q (m, a, b));
}

static PyObject *
_bind_det_threshold (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", NULL };
  double       pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &pfa))
    return NULL;
  return PyFloat_FromDouble (dp_det_threshold (pfa));
}

static PyObject *
_bind_det_pd (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "snr", "dwell", "threshold", NULL };
  double       snr       = 0.0;
  int          dwell     = 0;
  double       threshold = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "did", _kwlist, &snr, &dwell,
                                    &threshold))
    return NULL;
  return PyFloat_FromDouble (dp_det_pd (snr, dwell, threshold));
}

static PyObject *
_bind_det_dwell (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "snr", "pd_min", "pfa", "max_dwell", NULL };
  double       snr       = 0.0;
  double       pd_min    = 0.0;
  double       pfa       = 0.0;
  int          max_dwell = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddi", _kwlist, &snr, &pd_min,
                                    &pfa, &max_dwell))
    return NULL;
  return PyLong_FromLong ((long)dp_det_dwell (snr, pd_min, pfa, max_dwell));
}

static PyObject *
_bind_det_snr (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "dwell", "pd_min", "pfa", NULL };
  int          dwell     = 0;
  double       pd_min    = 0.0;
  double       pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "idd", _kwlist, &dwell,
                                    &pd_min, &pfa))
    return NULL;
  return PyFloat_FromDouble (dp_det_snr (dwell, pd_min, pfa));
}

static PyObject *
_bind_det_threshold_noncoherent (PyObject *self, PyObject *args,
                                 PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", "n_noncoh", NULL };
  double       pfa       = 0.0;
  int          n_noncoh  = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "di", _kwlist, &pfa,
                                    &n_noncoh))
    return NULL;
  return PyFloat_FromDouble (dp_det_threshold_noncoherent (pfa, n_noncoh));
}

static PyObject *
_bind_det_q_inv (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "p", NULL };
  double       p         = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &p))
    return NULL;
  return PyFloat_FromDouble (dp_det_q_inv (p));
}

static PyObject *
_bind_det_dwell_gauss (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "mean", "var", "pd", "pfa", NULL };
  double       mean      = 0.0;
  double       var       = 0.0;
  double       pd        = 0.0;
  double       pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddd", _kwlist, &mean, &var,
                                    &pd, &pfa))
    return NULL;
  return PyLong_FromLong ((long)dp_det_dwell_gauss (mean, var, pd, pfa));
}

static PyObject *
_bind_det_threshold_gauss (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "mean", "pd", "pfa", NULL };
  double       mean      = 0.0;
  double       pd        = 0.0;
  double       pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddd", _kwlist, &mean, &pd,
                                    &pfa))
    return NULL;
  return PyFloat_FromDouble (dp_det_threshold_gauss (mean, pd, pfa));
}

static PyObject *
_bind_det_ema_alpha (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]  = { "snr_in_db", "snr_out_db", NULL };
  double       snr_in_db  = 0.0;
  double       snr_out_db = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &snr_in_db,
                                    &snr_out_db))
    return NULL;
  return PyFloat_FromDouble (dp_det_ema_alpha (snr_in_db, snr_out_db));
}

static PyObject *
_bind_det_verify_count (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "p_look", "p_target", NULL };
  double       p_look    = 0.0;
  double       p_target  = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &p_look,
                                    &p_target))
    return NULL;
  return PyLong_FromLong ((long)dp_det_verify_count (p_look, p_target));
}

static PyObject *
_bind_det_verify_delay (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "p_look", "n", NULL };
  double       p_look    = 0.0;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "di", _kwlist, &p_look, &n))
    return NULL;
  return PyFloat_FromDouble (dp_det_verify_delay (p_look, n));
}

static PyObject *
_bind_det_threshold_f (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", "n", NULL };
  double       pfa       = 0.0;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "di", _kwlist, &pfa, &n))
    return NULL;
  return PyFloat_FromDouble (dp_det_threshold_f (pfa, n));
}

static PyObject *
_bind_det_threshold_f_dof (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", "d1", "d2", NULL };
  double       pfa       = 0.0;
  int          d1        = 0;
  int          d2        = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dii", _kwlist, &pfa, &d1,
                                    &d2))
    return NULL;
  return PyFloat_FromDouble (dp_det_threshold_f_dof (pfa, d1, d2));
}

static PyObject *
_bind_det_ratio_threshold (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", "n", NULL };
  double       pfa       = 0.0;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "di", _kwlist, &pfa, &n))
    return NULL;
  return PyFloat_FromDouble (dp_det_ratio_threshold (pfa, n));
}

static PyObject *
_bind_det_ratio_pd (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "n", "pfa", "gamma", "phase_var", NULL };
  int          n         = 0;
  double       pfa       = 0.0;
  double       gamma     = 0.0;
  double       phase_var = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "iddd", _kwlist, &n, &pfa,
                                    &gamma, &phase_var))
    return NULL;
  return PyFloat_FromDouble (dp_det_ratio_pd (n, pfa, gamma, phase_var));
}

static PyObject *
_bind_det_ratio_block_len (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "gamma", "phase_var", "pfa", "pd", "max_n", NULL };
  double gamma     = 0.0;
  double phase_var = 0.0;
  double pfa       = 0.0;
  double pd        = 0.0;
  int    max_n     = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddddi", _kwlist, &gamma,
                                    &phase_var, &pfa, &pd, &max_n))
    return NULL;
  return PyLong_FromLong (
      (long)dp_det_ratio_block_len (gamma, phase_var, pfa, pd, max_n));
}

static PyObject *
_bind_det_ratio_lock_len (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "gamma", "phase_var", "pfa", "pd", "max_threshold", "max_n", NULL };
  double gamma         = 0.0;
  double phase_var     = 0.0;
  double pfa           = 0.0;
  double pd            = 0.0;
  double max_threshold = 0.0;
  int    max_n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddddi", _kwlist, &gamma,
                                    &phase_var, &pfa, &pd, &max_threshold,
                                    &max_n))
    return NULL;
  return PyLong_FromLong ((long)dp_det_ratio_lock_len (
      gamma, phase_var, pfa, pd, max_threshold, max_n));
}

static PyObject *
_bind_det_pd_noncoherent (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "snr", "n_coh", "n_noncoh", "threshold", NULL };
  double       snr       = 0.0;
  int          n_coh     = 0;
  int          n_noncoh  = 0;
  double       threshold = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "diid", _kwlist, &snr, &n_coh,
                                    &n_noncoh, &threshold))
    return NULL;
  return PyFloat_FromDouble (
      dp_det_pd_noncoherent (snr, n_coh, n_noncoh, threshold));
}

static PyObject *
_bind_det_n_noncoh (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "snr", "n_coh", "pd_min", "pfa", "max_n_noncoh", NULL };
  double snr          = 0.0;
  int    n_coh        = 0;
  double pd_min       = 0.0;
  double pfa          = 0.0;
  int    max_n_noncoh = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "diddi", _kwlist, &snr, &n_coh,
                                    &pd_min, &pfa, &max_n_noncoh))
    return NULL;
  return PyLong_FromLong (
      (long)dp_det_n_noncoh (snr, n_coh, pd_min, pfa, max_n_noncoh));
}

static PyObject *
_bind_det_threshold_power (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", NULL };
  double       pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &pfa))
    return NULL;
  return PyFloat_FromDouble (dp_det_threshold_power (pfa));
}

static PyObject *
_bind_det_pd_power (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "snr_power", "dwell", "power_threshold", NULL };
  double       snr_power = 0.0;
  int          dwell     = 0;
  double       power_threshold = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "did", _kwlist, &snr_power,
                                    &dwell, &power_threshold))
    return NULL;
  return PyFloat_FromDouble (
      dp_det_pd_power (snr_power, dwell, power_threshold));
}

static PyObject *
_bind_det_dwell_power (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "snr_power", "pd_min", "pfa", "max_dwell", NULL };
  double       snr_power = 0.0;
  double       pd_min    = 0.0;
  double       pfa       = 0.0;
  int          max_dwell = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddi", _kwlist, &snr_power,
                                    &pd_min, &pfa, &max_dwell))
    return NULL;
  return PyLong_FromLong (
      (long)dp_det_dwell_power (snr_power, pd_min, pfa, max_dwell));
}

static PyObject *
_bind_det_snr_power (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "dwell", "pd_min", "pfa", NULL };
  int          dwell     = 0;
  double       pd_min    = 0.0;
  double       pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "idd", _kwlist, &dwell,
                                    &pd_min, &pfa))
    return NULL;
  return PyFloat_FromDouble (dp_det_snr_power (dwell, pd_min, pfa));
}

static PyObject *
_bind_det_pfa_cell (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pfa", "n_cells", NULL };
  double       pfa       = 0.0;
  double       n_cells   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &pfa, &n_cells))
    return NULL;
  return PyFloat_FromDouble (dp_det_pfa_cell (pfa, n_cells));
}

static PyObject *
_bind_det_cn0_to_snr (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "cn0_dbhz", "fs", NULL };
  double       cn0_dbhz  = 0.0;
  double       fs        = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &cn0_dbhz, &fs))
    return NULL;
  return PyFloat_FromDouble (dp_det_cn0_to_snr (cn0_dbhz, fs));
}

static PyObject *
_bind_det_snr_to_cn0 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "snr", "fs", NULL };
  double       snr       = 0.0;
  double       fs        = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &snr, &fs))
    return NULL;
  return PyFloat_FromDouble (dp_det_snr_to_cn0 (snr, fs));
}

static PyObject *
_bind_det_pd_cfar (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "snr", "dwell", "threshold", "k", "leak", "leak_cells", NULL };
  double snr        = 0.0;
  int    dwell      = 0;
  double threshold  = 0.0;
  double k          = 0.0;
  double leak       = 0.0;
  double leak_cells = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "didddd", _kwlist, &snr,
                                    &dwell, &threshold, &k, &leak,
                                    &leak_cells))
    return NULL;
  return PyFloat_FromDouble (
      dp_det_pd_cfar (snr, dwell, threshold, k, leak, leak_cells));
}

static PyStructSequence_Field _jm_fnrec_det_size_onmid_fields[] = {
  { "avgs", "looks (symbols) per block" },
  { "threshold", "block-mean threshold" },
  { "n_up", "consecutive blocks over threshold to declare" },
  { "n_down", "consecutive blocks under threshold to drop" },
  { NULL, NULL },
};
static PyStructSequence_Desc _jm_fnrec_det_size_onmid_desc = {
  "doppler.detection.DetOnmid",
  "A two-sample on-time and mid lock's sizing, one record per operating "
  "point. The block is `avgs` looks, each a per-symbol statistic averaged "
  "over the block; `threshold` is the block mean the lock compares against. A "
  "block over threshold counts toward a declare and a block under it toward a "
  "drop: `n_up` consecutive blocks over declare the lock, and `n_down` "
  "consecutive blocks under drop it. A refused operating point returns avgs "
  "== 0 with the other fields zero.",
  _jm_fnrec_det_size_onmid_fields, 4
};
static PyTypeObject *_jm_fnrec_det_size_onmid_type = NULL;
static PyObject *
_bind_det_size_onmid (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "mean", "var", "pfa", "pd", "budget", NULL };
  double       mean      = 0.0;
  double       var       = 0.0;
  double       pfa       = 0.0;
  double       pd        = 0.0;
  double       budget    = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddddd", _kwlist, &mean, &var,
                                    &pfa, &pd, &budget))
    return NULL;
  if (!_jm_fnrec_det_size_onmid_type)
    {
      _jm_fnrec_det_size_onmid_type
          = PyStructSequence_NewType (&_jm_fnrec_det_size_onmid_desc);
      if (!_jm_fnrec_det_size_onmid_type)
        {
          return NULL;
        }
    }
  dp_det_onmid_t _r = dp_det_size_onmid (mean, var, pfa, pd, budget);
  PyObject      *_o = PyStructSequence_New (_jm_fnrec_det_size_onmid_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (
      _o, 0, PyLong_FromUnsignedLongLong ((unsigned long long)_r.avgs));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.threshold));
  PyStructSequence_SET_ITEM (_o, 2,
                             PyLong_FromUnsignedLong ((unsigned long)_r.n_up));
  PyStructSequence_SET_ITEM (
      _o, 3, PyLong_FromUnsignedLong ((unsigned long)_r.n_down));
  return _o;
}

static PyObject *
_bind_det_transition_tail (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "B", "pe", "k", "model", NULL };
  PyObject          *B_obj     = NULL;
  unsigned long long B_raw     = 0ULL;
  double             pe        = 0.0;
  long long          k_raw     = 0LL;
  int                model     = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OdLi", _kwlist, &B_obj, &pe,
                                    &k_raw, &model))
    return NULL;
  if (B_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (B_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      B_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((B_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || B_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "B: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t B = (size_t)B_raw;
  if (k_raw < 0 || k_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "k: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)k_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t k = (uint32_t)k_raw;
  return PyFloat_FromDouble (dp_det_transition_tail (B, pe, k, model));
}

static PyObject *
_bind_det_transition_threshold (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "B", "pe", "target", NULL };
  PyObject          *B_obj     = NULL;
  unsigned long long B_raw     = 0ULL;
  double             pe        = 0.0;
  double             target    = 0.0;
  uint32_t           k_out     = 0U;
  double             miss      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Odd", _kwlist, &B_obj, &pe,
                                    &target))
    return NULL;
  if (B_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (B_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      B_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((B_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || B_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "B: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t B   = (size_t)B_raw;
  int    _rc = dp_det_transition_threshold (B, pe, target, &k_out, &miss);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_RuntimeError,
                    "dp_det_transition_threshold failed (rc=%d)", (int)_rc);
      return NULL;
    }
  PyObject *_jm_outs = PyTuple_New (2);
  if (!_jm_outs)
    {
      return NULL;
    }
  PyObject *_jm_out0 = PyLong_FromUnsignedLong ((unsigned long)k_out);
  if (!_jm_out0)
    {
      Py_DECREF (_jm_outs);
      return NULL;
    }
  PyTuple_SET_ITEM (_jm_outs, 0, _jm_out0);
  PyObject *_jm_out1 = PyFloat_FromDouble (miss);
  if (!_jm_out1)
    {
      Py_DECREF (_jm_outs);
      return NULL;
    }
  PyTuple_SET_ITEM (_jm_outs, 1, _jm_out1);
  return _jm_outs;
}

static PyStructSequence_Field _jm_fnrec_det_rate_interval_fields[] = {
  { "p_hat", "successes / trials; NAN with no trials" },
  { "lo", "lower limit, never below 0" },
  { "hi", "upper limit, never above 1" },
  { "conf", "two-sided confidence used" },
  { "successes", "as given" },
  { "trials", "as given" },
  { NULL, NULL },
};
static PyStructSequence_Desc _jm_fnrec_det_rate_interval_desc
    = { "doppler.detection.DetRate",
        "A rate from a fixed number of trials, with its two-sided interval. "
        "With no trials `p_hat` is NaN and the limits are 0 and 1.",
        _jm_fnrec_det_rate_interval_fields, 6 };
static PyTypeObject *_jm_fnrec_det_rate_interval_type = NULL;
static PyObject *
_bind_det_rate_interval (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "successes", "trials", "conf", NULL };
  double       successes = 0.0;
  double       trials    = 0.0;
  double       conf      = 0.95;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd|d", _kwlist, &successes,
                                    &trials, &conf))
    return NULL;
  if (!_jm_fnrec_det_rate_interval_type)
    {
      _jm_fnrec_det_rate_interval_type
          = PyStructSequence_NewType (&_jm_fnrec_det_rate_interval_desc);
      if (!_jm_fnrec_det_rate_interval_type)
        {
          return NULL;
        }
    }
  dp_det_rate_t _r = dp_det_rate_interval (successes, trials, conf);
  PyObject     *_o = PyStructSequence_New (_jm_fnrec_det_rate_interval_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_hat));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.conf));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.successes));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.trials));
  return _o;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef detection_module_methods[] = {
  { "marcum_q", (PyCFunction)(void *)_bind_marcum_q,
    METH_VARARGS | METH_KEYWORDS,
    "Marcum Q function Q_M(a, b) for integer M >= 1.\n"
    "\n"
    "Probability that a Rice(a, sigma=1) random variable exceeds b. For M=1:\n"
    "Q_1(a, b) = P(Rice(a,1) > b). General integer M relates to the\n"
    "noncentral chi-squared CDF with 2M degrees of freedom.\n"
    "\n"
    "Computed via the Poisson-weighted chi-squared series (exact for M=1):\n"
    "\n"
    "Q_M(a, b) = sum_{k=0}^inf w_k * Q_{M+k}(0, b)\n"
    "\n"
    "where: w_k = exp(-u) * u^k/k! (u = a^2/2) Q_n(0,b) = exp(-v) *\n"
    "sum_{j=0}^{n-1} v^j/j! (v = b^2/2)\n"
    "\n"
    "Each iteration advances both the Poisson weight and the chi-sum in O(1)\n"
    "using the recurrences w_{k+1} = w_k * u/(k+1) and Q_{n+1}(0,b) =\n"
    "Q_n(0,b) + exp(-v)*v^n/n!.\n"
    "\n"
    "The window is CENTRED on the Poisson mode k ~ u = a^2/2 and its\n"
    "half-width scales as 12*sqrt(u+1) + 60 terms, so the term count grows\n"
    "with `a` rather than being the fixed ~60 this comment used to claim:\n"
    "about 60 terms at a = 0, but ~187 at a = 15. That scaling is the whole\n"
    "point -- a Poisson(u) distribution's mass sits at k ~ u with spread\n"
    "~sqrt(u), so a fixed window anchored at k = 0 misses it entirely once\n"
    "`a` is large, which is a real bug this code already carries a comment\n"
    "about (see marcum_q.c). Total cost: O(sqrt(u) + M).\n"
    "\n"
    "Special cases:\n"
    "\n"
    "- a = 0:   Q_M(0, b) = exp(-b^2/2) * sum_{j=0}^{M-1} (b^2/2)^j/j!\n"
    "- b <= 0:  Q_M(a, b) = 1.0\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int\n"
    "    Integration order; must be >= 1.\n"
    "a : float\n"
    "    Non-centrality parameter (signal strength). a = 0 for H0.\n"
    "b : float\n"
    "    Threshold (same units as test_stat).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Q_M(a, b) in &#91;0, 1&#93;.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import marcum_q\n"
    ">>> round(marcum_q(m=1, a=0.0, b=1.0), 5)  # P(Rayleigh>1) = exp(-.5)\n"
    "0.60653\n"
    ">>> round(marcum_q(m=1, a=0.0, b=2.0), 5)   # exp(-2)\n"
    "0.13534\n"
    ">>> round(marcum_q(m=2, a=0.0, b=2.0), 5)   # 3*exp(-2)\n"
    "0.40601\n"
    ">>> round(marcum_q(m=1, a=2.0, b=1.0), 5)   # signal present (a=2)\n"
    "0.91811\n" },
  { "det_threshold", (PyCFunction)(void *)_bind_det_threshold,
    METH_VARARGS | METH_KEYWORDS,
    "Threshold eta for a given false-alarm probability.\n"
    "\n"
    "Exact closed-form inversion of Pfa = exp(-eta^2/2):\n"
    "\n"
    "eta = sqrt(-2 * ln(pfa))\n"
    "\n"
    "The threshold is independent of dwell and SNR; it depends only on the\n"
    "desired Pfa.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Desired false-alarm probability, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Threshold eta > 0; NaN for pfa outside (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_threshold\n"
    ">>> round(det_threshold(pfa=1e-6), 4)\n"
    "5.2565\n" },
  { "det_pd", (PyCFunction)(void *)_bind_det_pd, METH_VARARGS | METH_KEYWORDS,
    "Detection probability for given per-sample amplitude SNR and dwell.\n"
    "\n"
    "Computes Pd = Q_1(a, eta) where a = sqrt(2 * dwell) * snr.\n"
    "\n"
    "At snr = 0, det_pd returns Pfa (the false-alarm rate, as expected for a\n"
    "noise-only input). As snr or dwell increase, Pd approaches 1.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    Per-sample amplitude SNR (signal / noise amplitude, linear). snr =\n"
    "    0 gives Pd = Pfa.\n"
    "dwell : int\n"
    "    Coherent integration depth; must be >= 1.\n"
    "threshold : float\n"
    "    Test-stat threshold eta, e.g. from dp_det_threshold().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Detection probability in &#91;0, 1&#93;.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_pd, det_threshold\n"
    ">>> thr = det_threshold(pfa=1e-6)\n"
    ">>> round(det_pd(snr=1.613, dwell=8, threshold=thr), 2)  # Pd 0.9\n"
    "0.9\n"
    ">>> round(det_pd(snr=0.0, dwell=8, threshold=thr), 6)    # Pd = Pfa\n"
    "1e-06\n" },
  { "det_dwell", (PyCFunction)(void *)_bind_det_dwell,
    METH_VARARGS | METH_KEYWORDS,
    "Minimum dwell such that Pd >= pd_min for the given SNR and Pfa.\n"
    "\n"
    "Iterates dwell = 1, 2, ..., max_dwell, computing dp_det_pd() at each\n"
    "step. Returns the first dwell that satisfies the Pd requirement, or -1\n"
    "if none is found within max_dwell iterations.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    Per-sample amplitude SNR (linear).\n"
    "pd_min : float\n"
    "    Required detection probability, in (0, 1), e.g. 0.9.\n"
    "pfa : float\n"
    "    False-alarm probability, in (0, 1); used to derive eta.\n"
    "max_dwell : int\n"
    "    Search upper bound; prevents infinite loops for low SNR.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Minimum dwell >= 1, or -1 if not achievable or if either\n"
    "    probability is outside (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_dwell\n"
    ">>> det_dwell(snr=0.5, pd_min=0.9, pfa=1e-6, max_dwell=256)\n"
    "84\n" },
  { "det_snr", (PyCFunction)(void *)_bind_det_snr,
    METH_VARARGS | METH_KEYWORDS,
    "Minimum per-sample amplitude SNR achieving Pd >= pd_min.\n"
    "\n"
    "Binary search over SNR in &#91;0, hi&#93; where hi is doubled from 1.0\n"
    "until det_pd(hi, dwell, threshold) >= pd_min. 64 bisection iterations\n"
    "yield ~1e-19 relative precision on the final interval.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "dwell : int\n"
    "    Coherent integration depth; must be >= 1.\n"
    "pd_min : float\n"
    "    Required detection probability, in (0, 1).\n"
    "pfa : float\n"
    "    False-alarm probability, in (0, 1); used to derive eta.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Minimum amplitude SNR >= 0; NaN if either probability is outside\n"
    "    (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_snr, det_pd, det_threshold\n"
    ">>> snr = det_snr(dwell=8, pd_min=0.9, pfa=1e-6)\n"
    ">>> round(snr, 3)\n"
    "1.613\n"
    ">>> pd = det_pd(snr=snr, dwell=8, threshold=det_threshold(pfa=1e-6))\n"
    ">>> abs(pd - 0.9) < 1e-9   # det_snr inverts det_pd, to tolerance\n"
    "True\n" },
  { "det_threshold_noncoherent",
    (PyCFunction)(void *)_bind_det_threshold_noncoherent,
    METH_VARARGS | METH_KEYWORDS,
    "CFAR threshold eta_nc for a non-coherent detector of n_noncoh looks.\n"
    "\n"
    "Solves marcum_q(n_noncoh, 0, eta_nc) = pfa (the order-M central tail,\n"
    "monotone decreasing in eta_nc) by bisection. For n_noncoh = 1 this is\n"
    "the exact closed form sqrt(-2 ln pfa) (== det_threshold).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Per-test false-alarm probability in (0, 1).\n"
    "n_noncoh : int\n"
    "    Number of non-coherent looks; must be >= 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Threshold eta_nc on the normalized statistic R; NaN for pfa outside\n"
    "    (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_threshold_noncoherent\n"
    ">>> from doppler.detection import det_threshold\n"
    ">>> round(det_threshold_noncoherent(pfa=1e-3, n_noncoh=4), 3)\n"
    "5.111\n"
    ">>> det_threshold_noncoherent(pfa=1e-6, n_noncoh=1) == det_threshold(\n"
    "...     pfa=1e-6)\n"
    "True\n" },
  { "det_q_inv", (PyCFunction)(void *)_bind_det_q_inv,
    METH_VARARGS | METH_KEYWORDS,
    "Upper-tail quantile of the standard normal: the eta with Q(eta) = p.\n"
    "\n"
    "`Q(eta) = 0.5*erfc(eta/sqrt(2))`, so this is `sqrt(2)*erfcinv(2p)`.\n"
    "Everything below is expressed in it, and a caller thresholding its own\n"
    "zero-mean Gaussian statistic wants `det_q_inv(pfa) * sd_H0`.\n"
    "\n"
    "**Signed, and that matters.** Above the median the quantile is\n"
    "negative, which is exactly why dp_det_dwell_gauss()'s `Q_inv(pfa) -\n"
    "Q_inv(pd)` is a sum of two tails rather than a difference: every\n"
    "caller's `pd` is above 0.5. Clamping it to zero there halves the dwell\n"
    "without failing anything.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "p : float\n"
    "    Tail probability in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Quantile in H0 sigmas -- positive below the median, exactly 0 at\n"
    "    it, negative above. NaN for p outside (0, 1) -- not 0.0, which is\n"
    "    the median's quantile.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_q_inv, det_threshold\n"
    ">>> round(det_q_inv(p=5e-6), 4)     # the carrier lock metric's 4.42 "
    "sigma\n"
    "4.4172\n"
    ">>> round(det_q_inv(p=0.5), 4)      # the median\n"
    "0.0\n"
    ">>> round(det_q_inv(p=0.99), 4)     # above it: NEGATIVE, by design\n"
    "-2.3263\n"
    ">>> round(det_threshold(pfa=5e-6), 4)   # the OTHER law -- not this one\n"
    "4.9409\n" },
  { "det_dwell_gauss", (PyCFunction)(void *)_bind_det_dwell_gauss,
    METH_VARARGS | METH_KEYWORDS,
    "Looks a Gaussian statistic must average to separate H1 from H0.\n"
    "\n"
    "The classic sizing: with a per-look H0 variance var and an H1 mean mean\n"
    "(H0 mean zero), block-averaging `n` looks shrinks the H0 spread as\n"
    "`1/n`, and the smallest `n` whose H0 and H1 tails clear both budgets is\n"
    "\n"
    "`n = var * ((Q_inv(pfa) - Q_inv(pd)) / mean)^2`\n"
    "\n"
    "`Q_inv(pd)` is negative for `pd > 0.5`, so the difference is the total\n"
    "separation both tails must fit inside.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "mean : float\n"
    "    H1 mean of one look, > 0 (H0 mean is taken as zero).\n"
    "var : float\n"
    "    H0 variance of one look, > 0.\n"
    "pd : float\n"
    "    Required detection probability, in (0, 1).\n"
    "pfa : float\n"
    "    Allowed false-alarm probability, in (0, 1) and below pd.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Looks needed, rounded up and clamped to >= 1; -1 on invalid input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_dwell_gauss\n"
    ">>> det_dwell_gauss(mean=0.4, var=0.5, pd=0.99, pfa=1e-5)\n"
    "136\n"
    ">>> det_dwell_gauss(mean=0.8, var=0.5, pd=0.99, pfa=1e-5)   # 2x mean\n"
    "34\n"
    ">>> det_dwell_gauss(mean=0.0, var=0.5, pd=0.99, pfa=1e-5)   # no signal\n"
    "-1\n" },
  { "det_threshold_gauss", (PyCFunction)(void *)_bind_det_threshold_gauss,
    METH_VARARGS | METH_KEYWORDS,
    "Declare threshold for a Gaussian statistic sized by det_dwell_gauss.\n"
    "\n"
    "The crossover point that meets both budgets at once, in the statistic's\n"
    "own units:\n"
    "\n"
    "`thresh = Q_inv(pfa) * mean / (Q_inv(pfa) - Q_inv(pd))`\n"
    "\n"
    "Independent of the variance and of the look count -- those set how many\n"
    "looks are needed to reach this point, not where it is.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "mean : float\n"
    "    H1 mean of one look, > 0.\n"
    "pd : float\n"
    "    Required detection probability, in (0, 1).\n"
    "pfa : float\n"
    "    Allowed false-alarm probability, in (0, 1) and below pd.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Threshold in the statistic's units; NaN on invalid input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_threshold_gauss\n"
    ">>> round(det_threshold_gauss(mean=0.4, pd=0.99, pfa=1e-5), 4)\n"
    "0.2588\n"
    ">>> round(det_threshold_gauss(mean=0.8, pd=0.99, pfa=1e-5), 4)  # "
    "scales\n"
    "0.5176\n" },
  { "det_ema_alpha", (PyCFunction)(void *)_bind_det_ema_alpha,
    METH_VARARGS | METH_KEYWORDS,
    "EMA coefficient for a target estimator SNR (DC level in noise).\n"
    "\n"
    "Sizes a first-order EMA `y = (1-alpha)*y + alpha*x` that estimates a DC\n"
    "level from noisy i.i.d. measurements x. Per sample the estimator SNR\n"
    "(mean^2 / variance) is `snr_in`; the EMA improves it by its variance\n"
    "reduction `(2-alpha)/alpha`, so the output SNR is `snr_out = snr_in *\n"
    "(2-alpha)/alpha`. Solving for the coefficient:\n"
    "\n"
    "alpha = 2 * snr_in / (snr_in + snr_out) (SNRs linear)\n"
    "\n"
    "Returns 1.0 (no averaging) when snr_out_db <= snr_in_db. Typical\n"
    "inputs: a signal-free power reference |n|^2 is exponential (0 dB per\n"
    "sample); a lock signal at known C/N0 has per-look SNR from its coherent\n"
    "integration (minus squaring loss), and this picks the smoothing\n"
    "bandwidth that makes the lock decision variable meet a chosen decision\n"
    "SNR.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr_in_db : float\n"
    "    Per-sample estimator SNR, dB (mean^2 / variance).\n"
    "snr_out_db : float\n"
    "    Desired EMA-output estimator SNR, dB.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    EMA coefficient alpha in (0, 1].\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_ema_alpha\n"
    ">>> det_ema_alpha(0.0, 0.0)      # no gain requested -> no averaging\n"
    "1.0\n"
    ">>> round(1 / det_ema_alpha(0.0, 20.0), 1)   # 20 dB gain ~ 50 looks\n"
    "50.5\n"
    ">>> round(1 / det_ema_alpha(10.0, 30.0), 1)  # same 20 dB gain, shifted\n"
    "50.5\n" },
  { "det_verify_count", (PyCFunction)(void *)_bind_det_verify_count,
    METH_VARARGS | METH_KEYWORDS,
    "Verify count: consecutive looks needed to compound to a budget.\n"
    "\n"
    "n consecutive independent looks at per-look probability p compound to\n"
    "~p^n, so the smallest n with `p_look^n <= p_target` is `ceil(ln\n"
    "p_target / ln p_look)` (clamped to >= 1).\n"
    "\n"
    "That `~` is a BUDGET, and deliberately the conservative side of one: a\n"
    "consecutive-run detector's exact declare rate is `p^n (1-p)/(1-p^n)`\n"
    "(lockdet_core.h), which is lower, so sizing on p^n over-provisions n\n"
    "rather than under. The gap is ~p -- negligible where a detector is\n"
    "really sized, 10% at p = 0.1 -- so pick n here and predict what a\n"
    "caller will observe with dp_det_verify_delay().\n"
    "\n"
    "One function serves both sides of a lock detector (lockdet_core.h): the\n"
    "declare count from (per-look pfa, false-declare budget) and the drop\n"
    "count from (per-look miss rate 1 - pd, false-drop budget). Degenerate\n"
    "inputs resolve naturally: a target already met by one look returns 1;\n"
    "p_look >= 1 can never compound below a smaller target and returns\n"
    "INT_MAX.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "p_look : float\n"
    "    Per-look probability (pfa or 1 - pd), in &#91;0, 1&#93;.\n"
    "p_target : float\n"
    "    Compound probability budget, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Smallest verify count n with p_look^n <= p_target, saturating at\n"
    "    INT_MAX when n exceeds an int (when 1 - p_look < -ln(p_target) /\n"
    "    INT_MAX); -1 for a probability outside its range.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_verify_count\n"
    ">>> det_verify_count(1e-3, 1e-6)   # two 1e-3 looks reach 1e-6\n"
    "2\n"
    ">>> det_verify_count(1e-3, 1e-9)\n"
    "3\n"
    ">>> det_verify_count(0.5, 1e-3)    # drop side: pd = 0.5 per look\n"
    "10\n"
    ">>> det_verify_count(1e-3, 0.5)    # budget already met -> 1\n"
    "1\n" },
  { "det_verify_delay", (PyCFunction)(void *)_bind_det_verify_delay,
    METH_VARARGS | METH_KEYWORDS,
    "Expected looks until a run of n consecutive successes completes.\n"
    "\n"
    "The mean waiting time of the consecutive-run process a lockdet verify\n"
    "counter implements: at per-look success probability p, the first run of\n"
    "n straight successes takes on average\n"
    "\n"
    "`E[T]` = (1 - p^n) / (p^n * (1 - p)) looks,\n"
    "\n"
    "which is the declare latency bought by a verify count of n (multiply by\n"
    "the look period for time). Limits are handled exactly: p = 1 gives n\n"
    "(the run completes immediately), p = 0 gives infinity.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "p_look : float\n"
    "    Per-look success probability (e.g. pd), in &#91;0, 1&#93;.\n"
    "n : int\n"
    "    Run length (the verify count); clamped to >= 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Expected number of looks to the first length-n run; NaN for p_look\n"
    "    outside &#91;0, 1&#93;.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_verify_delay\n"
    ">>> det_verify_delay(1.0, 8)             # certain hits: exactly n\n"
    "8.0\n"
    ">>> round(det_verify_delay(0.5, 2), 6)   # 2 straight coin heads: 6\n"
    "6.0\n"
    ">>> round(det_verify_delay(0.9, 8), 1)\n"
    "13.2\n" },
  { "det_threshold_f", (PyCFunction)(void *)_bind_det_threshold_f,
    METH_VARARGS | METH_KEYWORDS,
    "Upper quantile of F(n, n) — the exact H0 law for a ratio test whose\n"
    "noise reference is estimated from as many samples as the signal sum.\n"
    "\n"
    "A chi-square threshold (det_threshold_noncoherent) prices a statistic\n"
    "normalised by a KNOWN noise power. When the noise power is instead\n"
    "estimated from n same-burst samples (the BurstDespreader lock test: sum\n"
    "Re^2 against sum Im^2), the ratio's tail fattens to F(n, n) and the\n"
    "chi-square gate realizes tens of times the priced pfa (41x at n = 16,\n"
    "pfa = 1e-3). This helper returns the exact gate: P(chi2_n / chi2_n > g)\n"
    "= I_{1/(1+g)}(n/2, n/2) = pfa, solved on the regularized incomplete\n"
    "beta — valid for every n >= 1, odd included. As n grows the estimate\n"
    "hardens and g approaches the known-noise value. Threshold a\n"
    "BurstDespreader as `lock_stat > sqrt(stat_n * det_threshold_f(pfa,\n"
    "stat_n))`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Tail probability budget, in (0, 1).\n"
    "n : int\n"
    "    Degrees of freedom on each side (>= 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The F(n, n) upper-pfa quantile; NaN on invalid input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_threshold_f\n"
    ">>> round(det_threshold_f(1e-3, 2), 6)  # exact: (1 - pfa)/pfa\n"
    "999.0\n"
    ">>> round(det_threshold_f(1e-3, 4), 4)\n"
    "53.4358\n"
    ">>> round(det_threshold_f(1e-3, 64), 4)  # hardens toward known-noise\n"
    "2.1931\n" },
  { "det_threshold_f_dof", (PyCFunction)(void *)_bind_det_threshold_f_dof,
    METH_VARARGS | METH_KEYWORDS,
    "Threshold for a power over a noise floor ESTIMATED from other cells:\n"
    "the upper-pfa quantile of F(d1, d2).\n"
    "\n"
    "The statistic is a ratio of means: a test power of d1 degrees of\n"
    "freedom over a floor averaged from reference cells holding d2 in all. A\n"
    "complex cell counts 2, a real one 1. For one complex cell against the\n"
    "mean of N others, `d1 = 2` and `d2 = 2 N`; for K of them summed against\n"
    "a floor of the same N lags, `d1 = 2 K` and `d2 = 2 K N`, with the test\n"
    "sum divided by K. The reference cells must be independent of the test\n"
    "cell and of each other, and hold noise alone.\n"
    "\n"
    "det_threshold_noncoherent() prices the same power over a KNOWN floor.\n"
    "With the floor estimated the tail is heavier, and that gate delivers\n"
    "more false alarms than it is asked for: at 1e-6, one real cell against\n"
    "26 needs a power ratio of 40.3, not 23.9. As d2 grows the two agree.\n"
    "`det_threshold_f(pfa, n)` is `det_threshold_f_dof(pfa, n, n)`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Tail probability of ONE test, in (0, 1); for the largest of many\n"
    "    cells pass det_pfa_cell() of the whole search's.\n"
    "d1 : int\n"
    "    Degrees of freedom of the test power (>= 1).\n"
    "d2 : int\n"
    "    Degrees of freedom of the floor (>= 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The threshold on the ratio of means; NaN on invalid input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_threshold_f_dof\n"
    ">>> round(det_threshold_f_dof(1e-3, 2, 2), 6)  # exact: (1 - pfa)/pfa\n"
    "999.0\n"
    ">>> round(det_threshold_f_dof(1e-6, 1, 26), 1)\n"
    "40.3\n"
    ">>> round(det_threshold_f_dof(1e-6, 1, 1000000), 1)  # the floor known\n"
    "23.9\n" },
  { "det_ratio_threshold", (PyCFunction)(void *)_bind_det_ratio_threshold,
    METH_VARARGS | METH_KEYWORDS,
    "The threshold on a block's ratio of sums `R = sum(I^2 - Q^2) /\n"
    "sum(I^2 + Q^2)` at a false-alarm rate, exact on noise.\n"
    "\n"
    "On noise alone (I, Q independent zero-mean Gaussians of one variance)\n"
    "`(R + 1)/2` is exactly `Beta(n/2, n/2)`: the block's own total power is\n"
    "the noise reference, so no noise estimate enters. `R > r` is `X/Y > (1\n"
    "+ r)/(1 - r)` with `X = sum(I^2)` and `Y = sum(Q^2)` chi-square on `n`\n"
    "degrees each, so `r = (g - 1)/(g + 1)` with `g = det_threshold_f(pfa,\n"
    "n)`. It is the lock statistic of an NDA BPSK carrier loop (I and Q of a\n"
    "squared-out phase) and of a symbol lock on the same form.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    The false-alarm rate a block, in (0, 1).\n"
    "n : int\n"
    "    Terms in the block (>= 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The threshold on R, in (-1, 1): positive for pfa under 1/2 (the F\n"
    "    point is above 1), 0 at 1/2, negative above it; NaN on invalid\n"
    "    input. A lock wants pfa well under 1/2.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_ratio_threshold\n"
    ">>> round(det_ratio_threshold(1e-3, 31), 3)\n"
    "0.518\n"
    ">>> round(det_ratio_threshold(1e-3, 34), 3)\n"
    "0.498\n" },
  { "det_ratio_pd", (PyCFunction)(void *)_bind_det_ratio_pd,
    METH_VARARGS | METH_KEYWORDS,
    "The probability that a block's ratio of sums exceeds its threshold\n"
    "under signal, exact for a Gaussian phase jitter.\n"
    "\n"
    "Each term is `z = A d e^{j theta} + noise`, `|d| = 1`, the noise\n"
    "complex Gaussian; gamma is `A^2 / E|noise|^2` and phase_var the jitter\n"
    "`E[theta^2]`, Gaussian and independent from term to term. With `r` the\n"
    "threshold det_ratio_threshold() gives for (n, pfa), `R > r` is `W =\n"
    "sum((1 - r) I^2 - (1 + r) Q^2) > 0`, a sum of independent terms. Its\n"
    "characteristic function is one term's to the power n, and the\n"
    "probability is its inversion (Gil-Pelaez): a quadrature over the jitter\n"
    "at +/-8 sigma and Simpson's rule on the frequency axis, in real\n"
    "arithmetic. At gamma 0 it is the false-alarm rate, pfa.\n"
    "\n"
    "The frequency step is scaled to the integrand's oscillation, `w = |E W|\n"
    "/ sd(W)` a unit of the scaled axis (about `sqrt(n gamma / 2)`), at 32\n"
    "points a period and never under 400 panel pairs. The axis ends at 40,\n"
    "or where a bound on what is left is under 1e-16. Two regions:\n"
    "\n"
    "- **w up to about 9.8e3** (at most 10^6 panel pairs; at n 2, gamma up\n"
    "  to about 10^7.95): the quadrature's value, within 5e-9 from n 34 on,\n"
    "  at a jitter up to 0.5 rad^2. A shorter block's integrand has not died\n"
    "  away at 40, and jitter makes it longer. Without jitter the value is\n"
    "  off by up to 1e-10 at n 13, 2e-7 at n 8, 2.3e-5 at n 5, 1e-3 at n 3\n"
    "  and 0.06 at n 1 (worst at a small pfa); with it, by up to 2.5e-5 at n\n"
    "  13 and 4.3e-4 at n 8\n"
    "  ([#4341](https://github.com/doppler-dsp/doppler/issues/4341)). Near\n"
    "  the top of this region one call takes about 0.13 s, so\n"
    "  det_ratio_block_len()'s few dozen calls take seconds there, against\n"
    "  microseconds at a lock's design point.\n"
    "- **Past it**: the limit, 1 when `E W > 0` and 0 when it is below, not\n"
    "  exact but bounded. Chebyshev on W puts the other side's probability\n"
    "  under `Var W / (E W)^2 = 1 / w^2`; the cap is set where `w` reaches\n"
    "  about 9.8e3 (32 points a period over the axis's 40 sd at 10^6 panel\n"
    "  pairs), so the bound is 1.04e-8 at the boundary and smaller beyond,\n"
    "  and the two regions meet within it (test_detection_core.c). `E W <\n"
    "  0`, the 0 side, occurs at any gamma once `exp(-2 phase_var) < r (1 +\n"
    "  1/gamma)` (a term's mean is `A^2 exp(-2 phase_var) - r (A^2 + 2)`).\n"
    "  Returning 0 there is correct by the same Chebyshev bound: `P(W > 0)\n"
    "  <= 1 / w^2`, at most 1.04e-8 in this region. (Over n 2 to 10^7, gamma\n"
    "  10^-3 to 10^12 and phase_var 10^-4 to 30 rad^2 the largest `w` on\n"
    "  that side is 4.4, searched with this function's own mean and\n"
    "  variance: `|E W|` is then at most about `r` times the terms' spread,\n"
    "  and `r` shrinks as `1/sqrt(n)`.)\n"
    "\n"
    "A Gaussian for the ratio (the delta method) is optimistic in the lower\n"
    "tail, where a detection probability near 1 is read: at `gamma` 2.397\n"
    "and 4.40 deg it gives 0.992 at n = 31, where this gives 0.982, and the\n"
    "measurement 0.982 (test_detection_core.c's ratio section).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Terms in the block (>= 1).\n"
    "pfa : float\n"
    "    The false-alarm rate the threshold is for, in (0, 1).\n"
    "gamma : float\n"
    "    Signal-to-noise ratio a term, linear, >= 0.\n"
    "phase_var : float\n"
    "    Phase jitter, rad^2, >= 0.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The detection probability; NaN on invalid input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import math\n"
    ">>> from doppler.detection import det_ratio_pd\n"
    ">>> s2 = math.radians(4.40) ** 2\n"
    ">>> round(det_ratio_pd(31, 1e-3, 2.397, s2), 3)\n"
    "0.982\n"
    ">>> round(det_ratio_pd(34, 1e-3, 2.397, s2), 3)\n"
    "0.992\n"
    ">>> round(det_ratio_pd(31, 1e-3, 0.0, 0.0), 6)  # noise alone: the pfa\n"
    "0.001\n" },
  { "det_ratio_block_len", (PyCFunction)(void *)_bind_det_ratio_block_len,
    METH_VARARGS | METH_KEYWORDS,
    "The least block whose ratio of sums detects with probability pd at\n"
    "its exact threshold for pfa.\n"
    "\n"
    "Sizes a block lock on R from the operating point: the smallest `n` with\n"
    "det_ratio_pd(n, pfa, gamma, phase_var) >= pd, searched by doubling and\n"
    "then bisection (the probability rises with `n`). Both sides are exact\n"
    "for the model, so the block's decisions have the stated rates, and\n"
    "blocks are disjoint, so verify counts on them count independent\n"
    "decisions. At the 415.1-B-1 floor's window sums (`gamma` 2.397 and\n"
    "1.884) it is 33 at 2.2 GHz and 43 at 2.8 GHz at 1/200 rad^2 (4.05 deg,\n"
    "the unit form at the async receiver's rule bn), and 34 and 43 at 4.40\n"
    "and 4.50 deg; the receiver sizes at its loop's delivered bandwidth\n"
    "(dp_async_dsss_receiver_carrier_phase_var(), 5.295 and 5.219e-3 rad^2),\n"
    "34 and 43.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "gamma : float\n"
    "    Signal-to-noise ratio a term, linear, > 0.\n"
    "phase_var : float\n"
    "    Phase jitter, rad^2, >= 0.\n"
    "pfa : float\n"
    "    The false-alarm rate a block, in (0, 1).\n"
    "pd : float\n"
    "    The detection probability a block, in (0, 1).\n"
    "max_n : int\n"
    "    The longest block to consider (>= 2).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The block length, 2 to max_n; 0 for an argument out of range, or\n"
    "    when no block that long reaches pd.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import math\n"
    ">>> from doppler.detection import det_ratio_block_len\n"
    ">>> det_ratio_block_len(2.397, math.radians(4.40) ** 2, 1e-3, 0.99, "
    "10**7)\n"
    "34\n"
    ">>> det_ratio_block_len(1.884, math.radians(4.50) ** 2, 1e-3, 0.99, "
    "10**7)\n"
    "43\n" },
  { "det_ratio_lock_len", (PyCFunction)(void *)_bind_det_ratio_lock_len,
    METH_VARARGS | METH_KEYWORDS,
    "The least block that detects with probability pd and whose threshold\n"
    "is no higher than max_threshold.\n"
    "\n"
    "Sizes a lock that a strong signal must be able to hold. The least block\n"
    "that detects, det_ratio_block_len(), is a few terms on a strong signal,\n"
    "and a short block needs a high threshold (the first example: 0.935 for\n"
    "five terms), which a steady phase error keeps a good signal under for\n"
    "ever. The ratio of a signal theta radians off is about `cos(2 theta)`,\n"
    "so the threshold you allow says how far off it may sit. A longer block\n"
    "has a lower threshold and detects no worse, so both conditions hold\n"
    "from the returned length up.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "gamma : float\n"
    "    Signal-to-noise ratio a term, linear, > 0.\n"
    "phase_var : float\n"
    "    Phase jitter, rad^2, >= 0.\n"
    "pfa : float\n"
    "    The false-alarm rate a block, in (0, 1).\n"
    "pd : float\n"
    "    The detection probability a block, in (0, 1).\n"
    "max_threshold : float\n"
    "    The highest threshold allowed, > 0. At 1 or more it asks nothing,\n"
    "    and this is det_ratio_block_len().\n"
    "max_n : int\n"
    "    The longest block to consider (>= 2).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The block length, 2 to max_n; 0 for an argument out of range, or\n"
    "    when no block that long does both.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_ratio_block_len, "
    "det_ratio_lock_len\n"
    ">>> from doppler.detection import det_ratio_threshold\n"
    ">>> n = det_ratio_block_len(100.0, 1e-3, 1e-3, 0.99, 10**7)\n"
    ">>> n, round(det_ratio_threshold(1e-3, n), 3)      # a strong signal\n"
    "(5, 0.935)\n"
    ">>> n = det_ratio_lock_len(100.0, 1e-3, 1e-3, 0.99, 0.5, 10**7)\n"
    ">>> n, round(det_ratio_threshold(1e-3, n), 3)\n"
    "(34, 0.498)\n" },
  { "det_pd_noncoherent", (PyCFunction)(void *)_bind_det_pd_noncoherent,
    METH_VARARGS | METH_KEYWORDS,
    "Detection probability for n_noncoh non-coherent looks.\n"
    "\n"
    "Computes Pd = Q_{n_noncoh}(a, threshold) with the non-centrality a =\n"
    "sqrt(2 * n_coh * n_noncoh) * snr. At n_noncoh = 1 this is exactly\n"
    "det_pd(snr, n_coh, threshold); at snr = 0 it returns the per-test Pfa.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    Per-sample amplitude SNR (signal / noise amplitude).\n"
    "n_coh : int\n"
    "    Coherent integration length in samples (dwell * N).\n"
    "n_noncoh : int\n"
    "    Number of non-coherent looks; must be >= 1.\n"
    "threshold : float\n"
    "    Threshold eta_nc, e.g. from dp_det_threshold_noncoherent().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Detection probability in &#91;0, 1&#93;.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_pd_noncoherent, det_pd\n"
    ">>> from doppler.detection import det_threshold_noncoherent\n"
    ">>> from doppler.detection import det_threshold\n"
    ">>> eta = det_threshold(pfa=1e-6)\n"
    ">>> det_pd_noncoherent(snr=0.5, n_coh=8, n_noncoh=1, threshold=eta) \\\n"
    "...     == det_pd(snr=0.5, dwell=8, threshold=eta)  # -> coherent\n"
    "True\n"
    ">>> eta4 = det_threshold_noncoherent(pfa=1e-3, n_noncoh=4)\n"
    ">>> round(det_pd_noncoherent(\n"
    "...     snr=0.3, n_coh=16, n_noncoh=4, threshold=eta4), 2)\n"
    "0.19\n" },
  { "det_n_noncoh", (PyCFunction)(void *)_bind_det_n_noncoh,
    METH_VARARGS | METH_KEYWORDS,
    "Minimum non-coherent looks achieving Pd >= pd_min at fixed n_coh.\n"
    "\n"
    "Iterates n_noncoh = 1, 2, ..., max_n_noncoh, recomputing the threshold\n"
    "(det_threshold_noncoherent, which grows with the look count) at each\n"
    "step. Returns the first look count that meets the Pd requirement, or -1\n"
    "if none does within max_n_noncoh. Used by the acquisition engine's (M,\n"
    "N_nc) split.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    Per-sample amplitude SNR (linear).\n"
    "n_coh : int\n"
    "    Coherent integration length in samples (dwell * N).\n"
    "pd_min : float\n"
    "    Required detection probability, in (0, 1), e.g. 0.9.\n"
    "pfa : float\n"
    "    Per-test false-alarm probability, in (0, 1).\n"
    "max_n_noncoh : int\n"
    "    Search upper bound on the look count.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Minimum n_noncoh >= 1, or -1 if not achievable or if either\n"
    "    probability is outside (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_n_noncoh\n"
    ">>> det_n_noncoh(\n"
    "...     snr=2.0, n_coh=16, pd_min=0.9, pfa=1e-3, max_n_noncoh=64)\n"
    "1\n" },
  { "det_threshold_power", (PyCFunction)(void *)_bind_det_threshold_power,
    METH_VARARGS | METH_KEYWORDS,
    "Power threshold p from Pfa for the power detector.\n"
    "\n"
    "Exact closed-form: P(Exponential(1) > p) = exp(-p) = Pfa, so\n"
    "\n"
    "p = -ln(Pfa)\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Desired false-alarm probability, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Threshold p > 0; NaN for pfa outside (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_threshold_power\n"
    ">>> round(det_threshold_power(pfa=1e-6), 3)   # -ln(1e-6) = 6*ln(10)\n"
    "13.816\n" },
  { "det_pd_power", (PyCFunction)(void *)_bind_det_pd_power,
    METH_VARARGS | METH_KEYWORDS,
    "Detection probability for the power detector.\n"
    "\n"
    "Pd = Q_1(sqrt(2·dwell·snr_power), sqrt(2·power_threshold))\n"
    "\n"
    "The result equals dp_det_pd() at the equivalent amplitude SNR: power\n"
    "SNR `s` corresponds to amplitude SNR `sqrt(s)`, and the Q_1 arguments\n"
    "match.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr_power : float\n"
    "    Per-sample power SNR (signal power / noise power at the correlator\n"
    "    output, linear). 0 gives Pd = Pfa.\n"
    "dwell : int\n"
    "    Coherent integration depth; must be >= 1.\n"
    "power_threshold : float\n"
    "    Threshold p, e.g. from dp_det_threshold_power().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Detection probability in &#91;0, 1&#93;.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_pd_power, det_threshold_power\n"
    ">>> thr = det_threshold_power(pfa=1e-6)\n"
    ">>> round(det_pd_power(\n"
    "...     snr_power=2.6017, dwell=8, power_threshold=thr), 2)\n"
    "0.9\n" },
  { "det_dwell_power", (PyCFunction)(void *)_bind_det_dwell_power,
    METH_VARARGS | METH_KEYWORDS,
    "Minimum dwell such that Pd >= pd_min for the power detector.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr_power : float\n"
    "    Per-sample power SNR (linear).\n"
    "pd_min : float\n"
    "    Required detection probability, in (0, 1).\n"
    "pfa : float\n"
    "    False-alarm probability, in (0, 1); used to derive p.\n"
    "max_dwell : int\n"
    "    Search upper bound.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Minimum dwell >= 1, or -1 if not achievable or if either\n"
    "    probability is outside (0, 1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_dwell_power\n"
    ">>> det_dwell_power(\n"
    "...     snr_power=0.25, pd_min=0.9, pfa=1e-6, max_dwell=256)\n"
    "84\n" },
  { "det_snr_power", (PyCFunction)(void *)_bind_det_snr_power,
    METH_VARARGS | METH_KEYWORDS,
    "Minimum per-sample power SNR achieving Pd >= pd_min.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "dwell : int\n"
    "    Coherent integration depth; must be >= 1.\n"
    "pd_min : float\n"
    "    Required detection probability, in (0, 1).\n"
    "pfa : float\n"
    "    False-alarm probability, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Minimum power SNR >= 0; NaN if either probability is outside (0,\n"
    "    1).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import (det_snr_power, det_pd_power,\n"
    "...                                det_threshold_power)\n"
    ">>> sp = det_snr_power(dwell=8, pd_min=0.9, pfa=1e-6)\n"
    ">>> round(sp, 4)\n"
    "2.6017\n"
    ">>> pd = det_pd_power(snr_power=sp, dwell=8,\n"
    "...                   power_threshold=det_threshold_power(pfa=1e-6))\n"
    ">>> abs(pd - 0.9) < 1e-9   # det_snr_power inverts det_pd_power\n"
    "True\n" },
  { "det_pfa_cell", (PyCFunction)(void *)_bind_det_pfa_cell,
    METH_VARARGS | METH_KEYWORDS,
    "The per-cell false-alarm probability that gives a search of n_cells\n"
    "independent cells the false-alarm probability pfa (Sidak).\n"
    "\n"
    "The search false-alarms when ANY cell does, so n cells each at pc miss\n"
    "together with probability (1 - pc)^n. Solving 1 - (1 - pc)^n = pfa\n"
    "gives pc = 1 - (1 - pfa)^(1/n), computed through dp_complement_power()\n"
    "because the direct form cancels at the small pfa every search uses.\n"
    "\n"
    "Exact for independent cells, and for Gaussian noise an upper bound on\n"
    "the search's Pfa at ANY correlation between cells (Sidak's inequality):\n"
    "the events |z_i| <= c are symmetric convex sets, whose joint\n"
    "probability under a Gaussian is at least their product. Bonferroni's\n"
    "pfa/n, the first term of the same series, holds for any noise\n"
    "distribution too, at a cost of about pfa/2 relative -- ~1e-4 dB of\n"
    "threshold at pfa = 1e-3. A shared CFAR reference makes the cells' test\n"
    "sets data-dependent, where the inequality is well motivated rather than\n"
    "proven.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    The search's false-alarm probability, in (0, 1).\n"
    "n_cells : float\n"
    "    Independent cells searched, >= 1 (any real count).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The per-cell pfa to set each threshold from; NaN for pfa outside\n"
    "    (0, 1) or n_cells below 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_pfa_cell\n"
    ">>> det_pfa_cell(pfa=1e-3, n_cells=1.0)          # one cell: pfa itself\n"
    "0.001\n"
    ">>> round(det_pfa_cell(pfa=1e-3, n_cells=1000.0) * 1e6, 6)\n"
    "1.0005\n" },
  { "det_cn0_to_snr", (PyCFunction)(void *)_bind_det_cn0_to_snr,
    METH_VARARGS | METH_KEYWORDS,
    "The per-sample amplitude SNR this module's functions take, from a\n"
    "C/N0 and a sample rate.\n"
    "\n"
    "Power SNR per sample is (C/N0)/fs, and snr is its square root: the\n"
    "convention of dp_det_pd(), dp_det_dwell() and every coherent function\n"
    "here.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "cn0_dbhz : float\n"
    "    Carrier-to-noise density, dB-Hz.\n"
    "fs : float\n"
    "    Sample rate, Hz.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    sqrt(10^(cn0_dbhz/10) / fs).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_cn0_to_snr, det_snr_to_cn0\n"
    ">>> round(det_cn0_to_snr(cn0_dbhz=60.0, fs=1e6), 12)   # 0 dB per "
    "sample\n"
    "1.0\n"
    ">>> round(det_snr_to_cn0(snr=det_cn0_to_snr(45.0, 2e6), fs=2e6), 9)\n"
    "45.0\n" },
  { "det_snr_to_cn0", (PyCFunction)(void *)_bind_det_snr_to_cn0,
    METH_VARARGS | METH_KEYWORDS,
    "The C/N0, dB-Hz, of a per-sample amplitude SNR at a sample rate: the\n"
    "inverse of dp_det_cn0_to_snr().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    Per-sample amplitude SNR (linear, > 0).\n"
    "fs : float\n"
    "    Sample rate, Hz.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    20 log10(snr) + 10 log10(fs).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_snr_to_cn0\n"
    ">>> round(det_snr_to_cn0(snr=1.0, fs=1e6), 12)\n"
    "60.0\n" },
  { "det_pd_cfar", (PyCFunction)(void *)_bind_det_pd_cfar,
    METH_VARARGS | METH_KEYWORDS,
    "Pd of a cell-averaging CFAR test: the gate is dp_det_pd()'s\n"
    "threshold scaled by a noise reference MEASURED as the mean magnitude of\n"
    "k cells, the test cell's own included.\n"
    "\n"
    "dp_det_pd() prices the noise as known. A detector that measures it pays\n"
    "twice: the reference is noisy, and it contains the signal. With T =\n"
    "threshold*sqrt(2/pi) in mean-magnitude units, the test fires when the\n"
    "peak R clears T times the mean of the k cells; moving the peak's own\n"
    "share to the left, R (1 - T/k) > T (k-1)/k S, so the peak faces T\n"
    "(k-1)/(k-T) S, S the mean of the OTHER k-1 cells. S is Gaussian to good\n"
    "approximation -- Rayleigh cells of mean sqrt(pi/2) and variance\n"
    "(4-pi)/2 -- raised by the signal energy leak that sits in those cells\n"
    "(sidelobes, and what a straddle slid out of the peak), spread over\n"
    "leak_cells of them: a cell holding non-centrality nu^2 has mean\n"
    "magnitude ~ sqrt(pi/2 + nu^2), exact at 0 and for a large one. The\n"
    "expectation over S is 2-point Gauss-Hermite (dp_gauss_hermite()),\n"
    "within 5e-5 of 6 points.\n"
    "\n"
    "k -> infinity is dp_det_pd() at threshold exactly, and a reference too\n"
    "small to hold the gate (k <= T + 1) is answered as dp_det_pd().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    Per-sample amplitude SNR of the test cell.\n"
    "dwell : int\n"
    "    Coherent integration length M, as in dp_det_pd().\n"
    "threshold : float\n"
    "    The known-noise threshold eta, as dp_det_threshold().\n"
    "k : float\n"
    "    Reference cells, the test cell included.\n"
    "leak : float\n"
    "    Signal non-centrality energy in the other k-1 cells, in the units\n"
    "    of dp_det_pd()'s a^2 = 2 M snr^2; <= 0 is none.\n"
    "leak_cells : float\n"
    "    Cells that energy is spread over, at most k-1; <= 0 spreads it over\n"
    "    all of them.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Detection probability, between 0 and 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_pd, det_pd_cfar, det_threshold\n"
    ">>> eta = det_threshold(pfa=1e-3)\n"
    ">>> round(det_pd(snr=0.3, dwell=64, threshold=eta), 4)   # noise known\n"
    "0.4285\n"
    ">>> round(det_pd_cfar(0.3, 64, eta, 128.0, 0.0, 0.0), 4)  # 128-cell "
    "ref\n"
    "0.4068\n"
    ">>> round(det_pd_cfar(0.3, 64, eta, 128.0, 40.0, 4.0), 4)  # signal in "
    "it\n"
    "0.3299\n"
    ">>> round(det_pd_cfar(0.3, 64, eta, 1e12, 0.0, 0.0), 4)   # k -> inf\n"
    "0.4285\n" },
  { "det_size_onmid", (PyCFunction)(void *)_bind_det_size_onmid,
    METH_VARARGS | METH_KEYWORDS,
    "Size a two-sample (on-time and mid) block lock.\n"
    "\n"
    "Sizes the block with dp_det_dwell_gauss(mean, var, pd, pfa), the\n"
    "threshold with dp_det_threshold_gauss(mean, pd, pfa), and the verify\n"
    "counts with dp_det_verify_count(pfa, budget) (up) and\n"
    "dp_det_verify_count(1 - pd, budget) (down). The caller supplies the\n"
    "measured moments of its own statistic; `var` is the H0 long-run\n"
    "variance S(0) = Σₖ γₖ, not the per-symbol variance γ0, because the\n"
    "block mean's variance is the sum of every lag's covariance. For the\n"
    "half-symbol-overlap rectangle only lag 1 is non-zero, so S(0) = γ0 +\n"
    "2γ1 there; a pulse with more overlap (RRC has γ2 != 0) needs the full\n"
    "sum.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "mean : float\n"
    "    H1 mean of the per-symbol statistic at the operating point.\n"
    "var : float\n"
    "    H0 long-run variance S(0) = Σₖ γₖ of the block mean's sum (the\n"
    "    per-symbol variance plus twice each lag's covariance). Deviation:\n"
    "    on strongly anti-correlated terms (RRC 0.35) the sizer understates\n"
    "    Pfa at small B: 1.39e-3 at B = 33 against 1e-3. The cause is the\n"
    "    finite-block variance and a tail heavier than Gaussian, and the\n"
    "    split is not measured here (#3571).\n"
    "pfa : float\n"
    "    Per-block false-alarm target, in (0, 1).\n"
    "pd : float\n"
    "    Per-block detection target, in (pfa, 1).\n"
    "budget : float\n"
    "    Per-decision false-transition budget, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "DetOnmid\n"
    "    The sizing. A refusal returns avgs == 0, the same as the other\n"
    "    sizers: a refused operating point is never given a plausible block.\n"
    "    Refused for a mean or variance that is not positive, a pfa or pd\n"
    "    outside its range, a budget outside (0, 1), or a block below one\n"
    "    look.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_size_onmid\n"
    ">>> z = det_size_onmid(0.462, 0.914, 1e-3, 0.99, 1e-6)\n"
    ">>> z.avgs, (z.n_up, z.n_down)\n"
    "(126, (2, 3))\n"
    ">>> det_size_onmid(0.0, 0.914, 1e-3, 0.99, 1e-6).avgs\n"
    "0\n" },
  { "det_transition_tail", (PyCFunction)(void *)_bind_det_transition_tail,
    METH_VARARGS | METH_KEYWORDS,
    "Tail of the decision-transition count in a block of `B` decisions.\n"
    "\n"
    "The hold counts N_c, the number of adjacent decision pairs (B − 1 of\n"
    "them) whose decisions differ. Under DP_DET_TRANS_GAP (constant truth,\n"
    "decisions with iid errors of probability `pe`) N_c is computed exactly\n"
    "by a two-state dynamic programme over the error state, because the\n"
    "flips come in pairs and are not independent: this returns P(N_c >= k),\n"
    "the probability that a gap block would be counted as data (the false\n"
    "update). Under DP_DET_TRANS_DATA (fair iid data) each adjacent pair\n"
    "differs with probability one half independently of the errors, so N_c\n"
    "is Binomial(B − 1, 1/2) and this returns P(N_c < k), the probability\n"
    "that a data block would be held (the miss).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "B : int\n"
    "    Decisions in the block, 2 to 4096.\n"
    "pe : float\n"
    "    Decision error probability, in from 0 to 1 inclusive.\n"
    "k : int\n"
    "    Transition threshold, in from 0 to B − 1 inclusive.\n"
    "model : int\n"
    "    DP_DET_TRANS_GAP or DP_DET_TRANS_DATA.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The tail probability in from 0 to 1 inclusive, or -1 for an\n"
    "    argument out of range.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_transition_tail\n"
    ">>> f\"{det_transition_tail(126, 0.019, 19, 0):.2e}\"\n"
    "'8.46e-05'\n"
    ">>> det_transition_tail(126, 0.019, 200, 0)\n"
    "-1.0\n" },
  { "det_transition_threshold",
    (PyCFunction)(void *)_bind_det_transition_threshold,
    METH_VARARGS | METH_KEYWORDS,
    "Smallest transition threshold meeting a false-update target.\n"
    "\n"
    "Returns the smallest k with P(N_c >= k) <= target under the gap model\n"
    "AND P(N_c < k) <= target under the data model, so a data block is\n"
    "almost never held and a gap block almost never updates. If no k meets\n"
    "both, the function returns DP_ERR_INVALID and `miss` receives the\n"
    "smallest achievable max(gap tail, data miss), so the caller sees the\n"
    "shortfall.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "B : int\n"
    "    Decisions in the block, 2 to 4096.\n"
    "pe : float\n"
    "    Decision error probability, in from 0 to 1 inclusive.\n"
    "target : float\n"
    "    Target probability, in (0, 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "tuple[int, float]\n"
    "    DP_OK, or DP_ERR_INVALID.\n"
    "\n"
    "    A tuple of the out parameters, in order:\n"
    "\n"
    "    k_out : int\n"
    "    miss : float\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_transition_threshold\n"
    ">>> k, _miss = det_transition_threshold(126, 0.019, 5e-4)\n"
    ">>> k\n"
    "17\n" },
  { "det_rate_interval", (PyCFunction)(void *)_bind_det_rate_interval,
    METH_VARARGS | METH_KEYWORDS,
    "The interval on a rate measured over a FIXED number of trials.\n"
    "\n"
    "For a detection rate, a false-alarm rate or the share of trials that\n"
    "locked: the number of trials was chosen, and the successes were\n"
    "counted. It is the Wilson score interval, which stays between 0 and 1\n"
    "and does not shrink to a point when every trial succeeds or none does.\n"
    "\n"
    "An error rate whose run stopped on an ERROR count is the other\n"
    "experiment, with the trials as what was counted: dp_ber_confidence().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "successes : float\n"
    "    Trials that succeeded, 0 to trials. It may be a fraction, for the\n"
    "    interval about an expected count.\n"
    "trials : float\n"
    "    Trials made.\n"
    "conf : float, default 0.95\n"
    "    Two-sided confidence in (0, 1); anything else selects 0.95.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "DetRate\n"
    "    The rate and its interval. With no trials nothing is known: `p_hat`\n"
    "    is NAN and the limits are 0 and 1. A count below 0 or above trials\n"
    "    is refused, with NAN in all three.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import det_rate_interval\n"
    ">>> r = det_rate_interval(95, 100)\n"
    ">>> round(r.p_hat, 2), round(r.lo, 3), round(r.hi, 3)\n"
    "(0.95, 0.888, 0.978)\n"
    ">>> r = det_rate_interval(0, 100)       # none seen is not a rate of "
    "zero\n"
    ">>> r.lo, round(r.hi, 3)\n"
    "(0.0, 0.037)\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef detection_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "detection",
  .m_doc
  = "Detection primitives: a portable lock detector (LockDet) applying level "
    "and time hysteresis to any scalar lock metric.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)\n"
    ">>> [d.step(2.0), d.step(2.0)]\n"
    "[0, 1]\n",
  .m_size    = -1,
  .m_methods = detection_module_methods,
};

PyMODINIT_FUNC
PyInit_detection (void)
{
  import_array ();
  if (PyType_Ready (&LockDetObjType) < 0)
    return NULL;
  if (PyType_Ready (&SyncFinderObjType) < 0)
    return NULL;
  if (!SyncFinderObj_find_type)
    {
      SyncFinderObj_find_type
          = PyStructSequence_NewType (&SyncFinderObj_find_desc);
      if (!SyncFinderObj_find_type)
        return NULL;
    }
  if (PyType_Ready (&LockCombineObjType) < 0)
    return NULL;
  if (!LockCombineObj_report_type)
    {
      LockCombineObj_report_type
          = PyStructSequence_NewType (&LockCombineObj_report_desc);
      if (!LockCombineObj_report_type)
        return NULL;
    }
  if (!_jm_fnrec_det_size_onmid_type)
    {
      _jm_fnrec_det_size_onmid_type
          = PyStructSequence_NewType (&_jm_fnrec_det_size_onmid_desc);
      if (!_jm_fnrec_det_size_onmid_type)
        return NULL;
    }
  if (!_jm_fnrec_det_rate_interval_type)
    {
      _jm_fnrec_det_rate_interval_type
          = PyStructSequence_NewType (&_jm_fnrec_det_rate_interval_desc);
      if (!_jm_fnrec_det_rate_interval_type)
        return NULL;
    }
  PyObject *m = PyModule_Create (&detection_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&LockDetObjType);
  if (PyModule_AddObject (m, "LockDet", (PyObject *)&LockDetObjType) < 0)
    {
      Py_DECREF (&LockDetObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&SyncFinderObjType);
  if (PyModule_AddObject (m, "SyncFinder", (PyObject *)&SyncFinderObjType) < 0)
    {
      Py_DECREF (&SyncFinderObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "SyncHit", (PyObject *)SyncFinderObj_find_type)
      < 0)
    {
      Py_DECREF (SyncFinderObj_find_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&LockCombineObjType);
  if (PyModule_AddObject (m, "LockCombine", (PyObject *)&LockCombineObjType)
      < 0)
    {
      Py_DECREF (&LockCombineObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "LockReport",
                          (PyObject *)LockCombineObj_report_type)
      < 0)
    {
      Py_DECREF (LockCombineObj_report_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "DetOnmid",
                          (PyObject *)_jm_fnrec_det_size_onmid_type)
      < 0)
    {
      Py_DECREF (_jm_fnrec_det_size_onmid_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "DetRate",
                          (PyObject *)_jm_fnrec_det_rate_interval_type)
      < 0)
    {
      Py_DECREF (_jm_fnrec_det_rate_interval_type);
      Py_DECREF (m);
      return NULL;
    }
  return m;
}
