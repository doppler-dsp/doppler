/*
 * estimation_ext.c — Python extension module estimation
 *
 * Objects: SymbolTimingEstimator, PolynomialPhaseEstimator,
 * MatchedSymbolTimingEstimator GENERATED — do not hand-edit. Patches belong in
 * the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/estimation/estimation_core.h"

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

#include "estimation_ext_matchedsymboltimingestimator.c"
#include "estimation_ext_ppe.c"
#include "estimation_ext_timing_est.c"

static PyObject *
_bind_timing_mcrb (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "pulse", "beta", "sps", "esn0_db", "symbols", NULL };
  int    pulse   = 0;
  double beta    = 0.0;
  double sps     = 0.0;
  double esn0_db = 0.0;
  double symbols = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "idddd", _kwlist, &pulse,
                                    &beta, &sps, &esn0_db, &symbols))
    return NULL;
  return PyFloat_FromDouble (
      dp_timing_mcrb (pulse, beta, sps, esn0_db, symbols));
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef estimation_module_methods[] = {
  { "timing_mcrb", (PyCFunction)(void *)_bind_timing_mcrb,
    METH_VARARGS | METH_KEYWORDS,
    "The modified Cramér-Rao bound on symbol timing: the least variance,\n"
    "in symbols squared, of any unbiased timing estimate.\n"
    "\n"
    "For symbols iid unit-power symbols of a pulse in white noise at Es/N0\n"
    "esn0_db, the symbols' cross terms vanish in expectation and\n"
    "\n"
    "MCRB(tau / T) = 1 / (8 pi^2 xi L gamma)\n"
    "\n"
    "with `gamma` the linear Es/N0, `L` the symbols and `xi` the pulse's\n"
    "normalized mean-square bandwidth as the receiver samples it\n"
    "(docs/design/timing-estimator.md, 4.5):\n"
    "\n"
    "- DP_RC_PULSE_RRC, roll-off beta: `1/12 + beta^2 (1/4 - 2/pi^2)`, the\n"
    "  raised-cosine spectrum's second moment; sps is not read.\n"
    "- DP_RC_PULSE_IANDD, the rectangle averaged over each sample's interval\n"
    "  at sps samples a symbol: only the two samples a symbol edge falls in\n"
    "  move with the timing, sps each per symbol, so `2 sps / (4 pi^2)`,\n"
    "  against the transmitted symbol's unit energy that Es/N0 is referenced\n"
    "  to; beta is not read.\n"
    "\n"
    "A loop of one-sided noise bandwidth `B_L T` (cycles a symbol) sees the\n"
    "same bound with symbols `1 / (2 B_L T)`, so symbols is a double.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pulse : int\n"
    "    DP_RC_PULSE_IANDD (0, the rectangle) or DP_RC_PULSE_RRC (1).\n"
    "beta : float\n"
    "    The RRC's roll-off, from 0 to 1.\n"
    "sps : float\n"
    "    The rectangle's samples a symbol, > 0.\n"
    "esn0_db : float\n"
    "    Es/N0 in dB, finite.\n"
    "symbols : float\n"
    "    The symbols observed, > 0.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The bound in symbols squared, or NaN for a bad argument.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.estimation import timing_mcrb\n"
    ">>> round(timing_mcrb(0, 0.0, 4.0, 4.0, 128.0) ** 0.5, 4)  # rectangle\n"
    "0.0139\n"
    ">>> round(timing_mcrb(1, 0.35, 0.0, 4.0, 128.0) ** 0.5, 4)  # RRC 0.35\n"
    "0.021\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef estimation_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "estimation",
  .m_doc
  = "Feedforward estimation: a block of samples in, one estimate out, with no "
    "loop. Symbol timing (SymbolTimingEstimator, and "
    "MatchedSymbolTimingEstimator with its own matched filter) and carrier "
    "phase, frequency and frequency rate (PolynomialPhaseEstimator).\n"
    "\n"
    "An estimator here takes a fixed number of samples whatever the unknown\n"
    "started at, and decides nothing: it returns the estimate and a figure "
    "for\n"
    "how far to trust it. What tracks from there is in `doppler.track`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.estimation import SymbolTimingEstimator\n"
    ">>> n = np.arange(4 * 256)\n"
    ">>> x = np.sqrt(1.0 + 0.5 * np.cos(2 * np.pi * (n / 4 - 0.25)))\n"
    ">>> e = SymbolTimingEstimator(sps=4.0).estimate(x.astype(np.complex64))\n"
    ">>> round(e.tau, 3)\n"
    "0.25\n",
  .m_size    = -1,
  .m_methods = estimation_module_methods,
};

PyMODINIT_FUNC
PyInit_estimation (void)
{
  import_array ();
  if (PyType_Ready (&SymbolTimingEstimatorObjType) < 0)
    return NULL;
  if (!SymbolTimingEstimatorObj_estimate_type)
    {
      SymbolTimingEstimatorObj_estimate_type
          = PyStructSequence_NewType (&SymbolTimingEstimatorObj_estimate_desc);
      if (!SymbolTimingEstimatorObj_estimate_type)
        return NULL;
    }
  if (PyType_Ready (&PolynomialPhaseEstimatorObjType) < 0)
    return NULL;
  if (!PolynomialPhaseEstimatorObj_estimate_type)
    {
      PolynomialPhaseEstimatorObj_estimate_type = PyStructSequence_NewType (
          &PolynomialPhaseEstimatorObj_estimate_desc);
      if (!PolynomialPhaseEstimatorObj_estimate_type)
        return NULL;
    }
  if (!PolynomialPhaseEstimatorObj_performance_type)
    {
      PolynomialPhaseEstimatorObj_performance_type = PyStructSequence_NewType (
          &PolynomialPhaseEstimatorObj_performance_desc);
      if (!PolynomialPhaseEstimatorObj_performance_type)
        return NULL;
    }
  if (PyType_Ready (&MatchedSymbolTimingEstimatorObjType) < 0)
    return NULL;
  MatchedSymbolTimingEstimatorObj_estimate_type
      = SymbolTimingEstimatorObj_estimate_type; /* TimingEstimate: one public
                                                   name, one type */
  PyObject *m = PyModule_Create (&estimation_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&SymbolTimingEstimatorObjType);
  if (PyModule_AddObject (m, "SymbolTimingEstimator",
                          (PyObject *)&SymbolTimingEstimatorObjType)
      < 0)
    {
      Py_DECREF (&SymbolTimingEstimatorObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "TimingEstimate",
                          (PyObject *)SymbolTimingEstimatorObj_estimate_type)
      < 0)
    {
      Py_DECREF (SymbolTimingEstimatorObj_estimate_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&PolynomialPhaseEstimatorObjType);
  if (PyModule_AddObject (m, "PolynomialPhaseEstimator",
                          (PyObject *)&PolynomialPhaseEstimatorObjType)
      < 0)
    {
      Py_DECREF (&PolynomialPhaseEstimatorObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (
          m, "PolynomialPhaseEstimate",
          (PyObject *)PolynomialPhaseEstimatorObj_estimate_type)
      < 0)
    {
      Py_DECREF (PolynomialPhaseEstimatorObj_estimate_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (
          m, "PolynomialPhasePerformance",
          (PyObject *)PolynomialPhaseEstimatorObj_performance_type)
      < 0)
    {
      Py_DECREF (PolynomialPhaseEstimatorObj_performance_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&MatchedSymbolTimingEstimatorObjType);
  if (PyModule_AddObject (m, "MatchedSymbolTimingEstimator",
                          (PyObject *)&MatchedSymbolTimingEstimatorObjType)
      < 0)
    {
      Py_DECREF (&MatchedSymbolTimingEstimatorObjType);
      Py_DECREF (m);
      return NULL;
    }
  return m;
}
