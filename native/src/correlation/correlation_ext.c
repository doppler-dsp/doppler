/*
 * correlation_ext.c — Python extension module correlation
 *
 * Objects: Correlator
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/correlation/correlation_core.h"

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

#include "correlation_ext_correlator.c"

static PyObject *
_bind_correlator_same_code_phase (PyObject *self, PyObject *args,
                                  PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", "code_len", NULL };
  double       a         = 0.0;
  double       b         = 0.0;
  double       code_len  = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddd", _kwlist, &a, &b,
                                    &code_len))
    return NULL;
  return PyLong_FromLong (
      (long)dp_correlator_same_code_phase (a, b, code_len));
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef correlation_module_methods[] = {
  { "correlator_same_code_phase",
    (PyCFunction)(void *)_bind_correlator_same_code_phase,
    METH_VARARGS | METH_KEYWORDS,
    "One signal's code phase: 1 when code phases a and b, chips, are\n"
    "within DP_CORRELATOR_SAME_PHASE_CHIPS of each other, circularly over a\n"
    "code of code_len chips; else 0.\n"
    "\n"
    "The one key the receiver's pick and the pool's duplicate test share,\n"
    "and the one the peak zone is sized from. The receiver's pick drops a\n"
    "peak within it of one already taken or of an excluded phase (rules 1\n"
    "and 3 of docs/design/async-dsss-receiver.md section 7.2, keyed on code\n"
    "phase alone, never carrier: async-dsss-receiver-measurements.md section\n"
    "12.14); the pool resets the second of two holders within it of each\n"
    "other; and the zone the receiver asks its search for\n"
    "(dp_correlator_set_peak_zone()) is half of it, so the zone stays inside\n"
    "the key (#3071: a zone as wide as the key masked pairs two lags apart\n"
    "that the key keeps). An example that names which emitter a receiver\n"
    "holds calls this, so it identifies an emitter by exactly the test the\n"
    "pool does. A C caller's example is on DP_CORRELATOR_SAME_PHASE_CHIPS\n"
    "(correlator_core.h).\n"
    "\n"
    "The distance is |a - b| folded over the code, so phases either side of\n"
    "chip 0 are near: 0.4 and 1022.8 are 0.6 chips apart on a 1023-chip\n"
    "code. The bound is inclusive: phases exactly\n"
    "DP_CORRELATOR_SAME_PHASE_CHIPS apart are one signal. Phases are taken\n"
    "as given, each in [0, code_len); a NaN phase compares as two signals.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : float\n"
    "    A code phase, chips.\n"
    "b : float\n"
    "    Another, chips.\n"
    "code_len : float\n"
    "    The code's length, chips.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    1 when a and b are one signal's code phase, else 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.correlation import correlator_same_code_phase\n"
    ">>> correlator_same_code_phase(100.0, 101.0, 1023.0)\n"
    "1\n"
    ">>> correlator_same_code_phase(100.0, 101.5, 1023.0)\n"
    "0\n"
    ">>> correlator_same_code_phase(0.4, 1022.8, 1023.0)  # across chip 0\n"
    "1\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef correlation_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "correlation",
  .m_doc
  = "Correlation: one class, Correlator, for every FFT correlator in the "
    "library\n"
    "-- a 1-D or 2-D map, a delay-Doppler map, a streaming detector, and the\n"
    "continuous and burst code-phase x Doppler searches (also called "
    "acquisition\n"
    "when part of a detector or receiver). Its knobs pick the flavor; its "
    "flavor\n"
    "property says which one they built. docs/design/correlator.md is the\n"
    "design.\n"
    "\n"
    "| flavor            | built by                                       | "
    "the one call      |\n"
    "| ----------------- | ---------------------------------------------- | "
    "----------------- |\n"
    "| `\"1d\"`            | `Correlator(ref)`, `ref` 1-D                   | "
    "`execute(frame)`  |\n"
    "| `\"2d\"`            | `Correlator(ref)`, `ref` 2-D                   | "
    "`execute(frame)`  |\n"
    "| `\"delay_doppler\"` | `Correlator(code, doppler_rows=ny)`            | "
    "`execute(stream)` |\n"
    "| `\"detector_1d\"`   | `Correlator(ref, detect=1)`, `ref` 1-D         | "
    "`push(chunk)`     |\n"
    "| `\"detector_2d\"`   | `Correlator(ref, detect=1)`, `ref` 2-D         | "
    "`push(chunk)`     |\n"
    "| `\"continuous\"`    | `Correlator(chips, framing=\"continuous\", ...)` "
    "| `push(chunk)`     |\n"
    "| `\"burst\"`         | `Correlator(preamble, framing=\"burst\", ...)`   "
    "| `push(chunk)`     |\n"
    "\n"
    "A detector or a search wraps the correlator in a double-mapped ring "
    "buffer,\n"
    "so `push` takes chunks of any size, and its result array is sized by\n"
    "`push_max_out(len(chunk))`, so one push never drops a detection however\n"
    "many frames it completes.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.correlation import Correlator\n"
    ">>> ref = np.zeros(8, np.complex64); ref[0] = 1.0\n"
    ">>> c = Correlator(ref)\n"
    ">>> c.flavor\n"
    "'1d'\n",
  .m_size    = -1,
  .m_methods = correlation_module_methods,
};

PyMODINIT_FUNC
PyInit_correlation (void)
{
  import_array ();
  if (PyType_Ready (&CorrelatorObjType) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&correlation_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&CorrelatorObjType);
  if (PyModule_AddObject (m, "Correlator", (PyObject *)&CorrelatorObjType) < 0)
    {
      Py_DECREF (&CorrelatorObjType);
      Py_DECREF (m);
      return NULL;
    }
  { /* gh-2344: [[enum]] correlator_flavor -> CORRELATOR_FLAVOR */
    PyObject *_e = PyDict_New ();
    for (Py_ssize_t _i = 0; _e && _i < 7; _i++)
      {
        PyObject *_k
            = PyLong_FromLong (_enumval_10_Correlator_correlator_flavor[_i]);
        PyObject *_v
            = PyUnicode_FromString (_enum_10_Correlator_correlator_flavor[_i]);
        if (!_k || !_v || PyDict_SetItem (_e, _k, _v) < 0)
          Py_CLEAR (_e);
        Py_XDECREF (_k);
        Py_XDECREF (_v);
      }
    if (!_e || PyModule_AddObject (m, "CORRELATOR_FLAVOR", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }

  return m;
}
