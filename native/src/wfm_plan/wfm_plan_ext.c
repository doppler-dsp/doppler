/*
 * wfm_plan_ext.c — handle extension: typed `Plan` over `wfm_plan` (jm;
 * gh-306).
 *
 * `Plan` wraps an opaque dp_wfm_plan_t *; the resource logic
 * lives hand-written in the backing _core.c. This file is pure generated glue
 * — lifecycle, arg coercion, numpy marshaling, decoded-getter properties,
 * RAII.
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <math.h>
#include <numpy/arrayobject.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "doppler/wfm/wfm_plan.h"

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

/* String-enum tables — order is the C int (the [[enum]] SSOT). */
typedef struct
{
  PyObject_HEAD dp_wfm_plan_t *h;
  int                          closed;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} PlanObject;

/* An instance whose __init__ has not succeeded is closed: every method and
   getter already refuses a closed handle, where a zeroed one passed a NULL
   to C. `tp_init` opens it. */
static PyObject *
Plan_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  (void)args;
  (void)kwds;
  PlanObject *self = (PlanObject *)type->tp_alloc (type, 0);
  if (!self)
    return NULL;
  self->closed = 1;
  return (PyObject *)self;
}

static int
Plan_init (PlanObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "spec_json", NULL };
  const char  *spec_json = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", kwlist, &spec_json))
    {
      return -1;
    }

  if (!self->closed && self->h)
    {
      self->closed = 1;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->closed = 0;
          return -1;
        }
      dp_wfm_plan_destroy (self->h);
      self->h      = NULL;
      self->closed = 1;
    }
  self->h = dp_wfm_plan_prepare (spec_json);
  if (!self->h)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_RuntimeError, "dp_wfm_plan_prepare failed");
      return -1;
    }
  self->closed = 0;

  return 0;
}

static PyObject *
Plan_render (PlanObject *self, PyObject *args)
{
  const char *overrides_json = NULL;
  if (!PyArg_ParseTuple (args, "s", &overrides_json))
    return NULL;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  size_t _n_need = (size_t)(dp_wfm_plan_len (self->h));
  if (_n_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Plan.render: output of %zu elements is too large",
                    _n_need);
      return NULL;
    }
  npy_intp  _n  = (npy_intp)_n_need;
  PyObject *arr = PyArray_SimpleNew (1, &_n, NPY_COMPLEX64);
  if (!arr)
    return NULL;
  float _Complex *_out = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr);
  size_t          _got;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _got = dp_wfm_plan_render (self->h, overrides_json, _out);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr);
      return NULL;
    }
  if ((size_t)(_got) > (size_t)(_n))
    {
      Py_DECREF (arr);
      PyErr_Format (PyExc_RuntimeError,
                    "Plan.render: wrote %zu elements into a buffer of %zu",
                    (size_t)(_got), (size_t)(_n));
      return NULL;
    }
  PyArray_DIMS ((PyArrayObject *)arr)[0] = (npy_intp)_got; /* trim */
  return arr;
}

static PyObject *
Plan_at (PlanObject *self, PyObject *args)
{
  double    snr      = 0.0;
  long long seed_raw = 0LL;
  if (!PyArg_ParseTuple (args, "dL", &snr, &seed_raw))
    return NULL;
  if (seed_raw < 0 || seed_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "seed: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)seed_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t seed = (uint32_t)seed_raw;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  size_t _n_need = (size_t)(dp_wfm_plan_len (self->h));
  if (_n_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Plan.at: output of %zu elements is too large", _n_need);
      return NULL;
    }
  npy_intp  _n  = (npy_intp)_n_need;
  PyObject *arr = PyArray_SimpleNew (1, &_n, NPY_COMPLEX64);
  if (!arr)
    return NULL;
  float _Complex *_out = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr);
  size_t          _got;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _got = dp_wfm_plan_at (self->h, snr, seed, _out);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr);
      return NULL;
    }
  if ((size_t)(_got) > (size_t)(_n))
    {
      Py_DECREF (arr);
      PyErr_Format (PyExc_RuntimeError,
                    "Plan.at: wrote %zu elements into a buffer of %zu",
                    (size_t)(_got), (size_t)(_n));
      return NULL;
    }
  PyArray_DIMS ((PyArrayObject *)arr)[0] = (npy_intp)_got; /* trim */
  return arr;
}

static PyObject *
Plan_check_snr (PlanObject *self, PyObject *args)
{
  (void)args;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  int _rc;
  _rc = dp_wfm_plan_check_snr (self->h);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "this scene carries no noise, so the Plan has no noise "
                    "floor for snr to move: give a source a finite snr "
                    "(below 100 dB) and an snr_mode",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
Plan_check_overrides (PlanObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]       = { "overrides_json", NULL };
  const char  *overrides_json = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", kwlist, &overrides_json))
    return NULL;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  int _rc;
  _rc = dp_wfm_plan_check_overrides (self->h, overrides_json);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "overrides refused: only the keys gains, phases, enable "
                    "(each an array of n_sources numbers; enable may hold "
                    "bools), snr (a number) and seed (an integer in "
                    "0..4294967295)",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
Plan_length (PlanObject *self, PyObject *args)
{
  (void)args;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  size_t r;
  r = dp_wfm_plan_len (self->h);
  return PyLong_FromUnsignedLongLong ((unsigned long long)r);
}

static PyObject *
Plan_n_sources (PlanObject *self, PyObject *args)
{
  (void)args;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  size_t r;
  r = dp_wfm_plan_n_sources (self->h);
  return PyLong_FromUnsignedLongLong ((unsigned long long)r);
}

static PyObject *
Plan_anchor_seed (PlanObject *self, PyObject *args)
{
  (void)args;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  uint64_t r;
  r = dp_wfm_plan_anchor_seed (self->h);
  return PyLong_FromUnsignedLongLong ((unsigned long long)r);
}

static PyObject *
Plan_save (PlanObject *self, PyObject *args)
{
  (void)args;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  size_t _n   = (size_t)dp_wfm_plan_save_bytes (self->h);
  char  *_buf = (char *)PyMem_Malloc (_n ? _n : 1);
  if (!_buf)
    return PyErr_NoMemory ();
  size_t _got;
  _got = dp_wfm_plan_save (self->h, _buf);
  if ((size_t)(_got) > (size_t)(_n))
    {
      PyMem_Free (_buf);
      PyErr_Format (PyExc_RuntimeError,
                    "Plan.save: wrote %zu elements into a buffer of %zu",
                    (size_t)(_got), (size_t)(_n));
      return NULL;
    }
  PyObject *_r = PyBytes_FromStringAndSize (_buf, (Py_ssize_t)_got);
  PyMem_Free (_buf);
  return _r;
}

static PyObject *
Plan_dump (PlanObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "path", NULL };
  PyObject    *path     = NULL; /* fspath -> bytes */
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O&", kwlist,
                                    PyUnicode_FSConverter, &path))
    {
      Py_XDECREF (path);
      return NULL;
    }
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "Plan is closed");
      return NULL;
    }
  int _rc;
  _rc = dp_wfm_plan_dump (self->h, PyBytes_AS_STRING (path));
  Py_XDECREF (path);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_OSError, "%s (rc=%lld)", "dp_wfm_plan_dump failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyGetSetDef Plan_getset[] = { { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
Plan_close (PlanObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->closed && self->h)
    {
      self->closed = 1;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->closed = 0;
          return NULL;
        }
      dp_wfm_plan_destroy (self->h);
      self->closed = 1;
    }
  Py_RETURN_NONE;
}

static PyObject *
Plan_enter (PlanObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
Plan_exit (PlanObject *self, PyObject *args)
{
  (void)args;
  return Plan_close (self, NULL);
}
static void
Plan_dealloc (PlanObject *self)
{
  if (!self->closed && self->h)
    {
      dp_wfm_plan_destroy (self->h);
    }
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyMethodDef Plan_methods[] = {
  { "render", (PyCFunction)Plan_render, METH_VARARGS,
    "General render: apply a JSON override spec, return a cf32 array.\n"
    "\n"
    "`overrides_json` is a small JSON object, all keys optional:\n"
    "`{\"gains\":[dB…], \"phases\":[rad…], \"enable\":[bool…], \"snr\":dB,\n"
    "\"seed\":u}` (`gains`/`phases`/`enable` are per-source, flat and\n"
    "segment-major, length = dp_wfm_plan_n_sources()). An empty object (or\n"
    "NULL) renders the baseline — bit-identical to\n"
    "`Composer(scene).compose()`. Writes up to `dp_wfm_plan_len(p)` samples\n"
    "to `out`. An `\"snr\"` key on a Plan whose scene carries no noise is\n"
    "refused (see dp_wfm_plan_check_snr()).\n"
    "\n"
    "Overrides the Plan cannot honour are refused, never read as the\n"
    "baseline: text that is not a JSON object, a key other than the five\n"
    "above, a `gains`/`phases`/`enable` array whose length is not\n"
    "dp_wfm_plan_n_sources(), a `gains`/`phases` entry that is not a number,\n"
    "an `enable` entry that is neither a bool nor a number, a non-numeric\n"
    "`snr`, and a `seed` that is not an integer in `0..2^32-1`. The rule is\n"
    "dp_wfm_plan_check_overrides_why(), which names the reason. An `enable`\n"
    "entry is on when it is `true` or a non-zero number.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "overrides_json : str\n"
    "    NUL-terminated override object, or NULL / \"\" for the baseline.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    Samples actually written for this draw (<= dp_wfm_plan_len(p)), or\n"
    "    0 when refused (a NULL Plan, an override\n"
    "    dp_wfm_plan_check_overrides() refuses), with `out` untouched.\n" },
  { "at", (PyCFunction)Plan_at, METH_VARARGS,
    "Scalar fast-path for the hot Monte-Carlo/SNR loop (no JSON parse).\n"
    "\n"
    "`out = Σ gain_k·cache_k + gain(snr)·noise(seed)` per segment/instance;\n"
    "writes up to `dp_wfm_plan_len(p)` samples. Equivalent to `render` with\n"
    "only `{\"snr\":snr,\"seed\":seed}` — `seed` is always an explicit "
    "override\n"
    "here, and so is `snr`: on a Plan whose scene carries no noise it is\n"
    "refused (see dp_wfm_plan_check_snr()).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr : float\n"
    "    SNR override, dB, read per segment in the snr_mode of the source\n"
    "    that sets its SNR: a bundled segment's lone source, else the source\n"
    "    sharing the noise source's seed. A segment whose noise floor was\n"
    "    set explicitly keeps that floor.\n"
    "seed : int\n"
    "    Noise (and ranged-gap) seed override, `0..2^32-1`: the seeds it\n"
    "    replaces are 32-bit, so a larger one is refused rather than cut to\n"
    "    its low 32 bits (which would make seeds differing only above bit 31\n"
    "    draw the same realization).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    Samples actually written for this draw (<= dp_wfm_plan_len(p)), or\n"
    "    0 when refused (no noise floor, or seed above 2^32-1), with `out`\n"
    "    untouched.\n" },
  { "check_snr", (PyCFunction)Plan_check_snr, METH_VARARGS,
    "Whether an `snr` can be applied to this Plan.\n"
    "\n"
    "O(1): the answer is fixed at prepare time. A caller about to sweep SNR\n"
    "checks it once; `dp_wfm_plan_at()` and `dp_wfm_plan_render()` apply the\n"
    "same rule themselves.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``this scene carries no noise, so the Plan has no noise floor for\n"
    "    snr to move: give a source a finite snr (below 100 dB) and an\n"
    "    snr_mode``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import Composer, prepare\n"
    ">>> clean = prepare(Composer(type=\"tone\", num_samples=64))\n"
    ">>> clean.at(6.0)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: this scene carries no noise, so the Plan has no noise floor "
    "for snr to move: give a source a finite snr (below 100 dB) and an "
    "snr_mode (rc=-4)\n"
    ">>> len(prepare(Composer(type=\"tone\", num_samples=64, "
    "snr=10.0)).at(6.0))\n"
    "64\n" },
  { "check_overrides", (PyCFunction)(void (*) (void))Plan_check_overrides,
    METH_VARARGS | METH_KEYWORDS,
    "dp_wfm_plan_check_overrides_why() without the reason.\n"
    "\n"
    "The status-only face, for a binding that raises a fixed message.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "overrides_json : str\n"
    "    NUL-terminated override object, or NULL / \"\".\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``overrides refused: only the keys gains, phases, enable (each an\n"
    "    array of n_sources numbers; enable may hold bools), snr (a number)\n"
    "    and seed (an integer in 0..4294967295)``, with the return code\n"
    "    appended (gh-869).\n" },
  { "length", (PyCFunction)Plan_length, METH_VARARGS,
    "Worst-case materialized length in samples (every ranged gap at its\n"
    "`hi` bound) — the jm binding's out_len_fn / allocation capacity.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Capacity in samples that `out` must hold for render()/at(); 0 for a\n"
    "    NULL Plan.\n" },
  { "n_sources", (PyCFunction)Plan_n_sources, METH_VARARGS,
    "Number of cached signal sources across every segment (excludes noise\n"
    "floors); the length of the `gains`/`phases`/`enable` arrays.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Source count; 0 for a NULL Plan.\n" },
  { "anchor_seed", (PyCFunction)Plan_anchor_seed, METH_VARARGS,
    "The noise seed that reproduces a full compose.\n"
    "\n"
    "The first noisy segment's default seed (its first source's `seed`\n"
    "field). Passing this as `dp_wfm_plan_at`'s seed (with the scene's base\n"
    "SNR) yields the byte-identical output of `wfm_compose` for a\n"
    "single-segment scene; for a multi-segment scene each segment still\n"
    "draws from its own default seed unless overridden. Varying the seed\n"
    "draws independent Monte-Carlo noise (and, for a ranged-gap scene,\n"
    "timing) realizations.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The first noisy segment's noise seed; 0 for a NULL Plan or a scene\n"
    "    with no noisy segment.\n" },
  { "save", (PyCFunction)Plan_save, METH_VARARGS,
    "Serialize a Plan into blob (dp_wfm_plan_save_bytes(p) bytes).\n"
    "\n"
    "Native-endian. The blob embeds the spec JSON, so a restore is\n"
    "self-contained. Returns the number of bytes written (==\n"
    "dp_wfm_plan_save_bytes(p)) — the actual-length contract a\n"
    "variable-output binding needs, so `save() -> bytes` generates with no\n"
    "hand-written glue.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Bytes written; 0 (nothing written) if p or blob is NULL.\n" },
  { "dump", (PyCFunction)(void (*) (void))Plan_dump,
    METH_VARARGS | METH_KEYWORDS,
    "Save a Plan to a file (dp_wfm_plan_save() bytes at path).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str | os.PathLike\n"
    "    File to create or truncate.\n"
    "\n"
    "Raises\n"
    "------\n"
    "OSError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``dp_wfm_plan_dump failed``, with the return code appended\n"
    "    (gh-869).\n" },
  { "close", (PyCFunction)Plan_close, METH_NOARGS,
    "Release the handle and free resources." },
  { "__enter__", (PyCFunction)Plan_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Plan be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Plan\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)Plan_exit, METH_VARARGS,
    "Exit a context manager, releasing the Plan.\n"
    "\n"
    "Equivalent to calling `close()`. Returns ``None``, so an exception\n"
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

static PyTypeObject PlanType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.Plan",
  .tp_basicsize                           = sizeof (PlanObject),
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_new                                 = Plan_new,
  .tp_init                                = (initproc)Plan_init,
  .tp_dealloc                             = (destructor)Plan_dealloc,
  .tp_getset                              = Plan_getset,
  .tp_methods                             = Plan_methods,
  .tp_doc                                 = PyDoc_STR (
      "Prepare a Plan from a composer spec JSON (Composer.to_json()).\n"
      "\n"
      "Parses + resolves the scene, validates scope per segment, then renders "
      "and\n"
      "caches each segment's clean signal ON-time at gain 1. Returns NULL on "
      "parse\n"
      "failure or an out-of-scope spec (continuous/repeat scene, a ranged "
      "on-time,\n"
      "a ranged per-source field, a non-trailing/multiple noise source within "
      "a\n"
      "segment, or a BACKGROUND source carrying clock Doppler).\n"
      "\n"
      "A source with clock Doppler IS served, and the render is compose() to "
      "the\n"
      "bit. A Doppler channel is a resampler with state that runs through the "
      "gaps\n"
      "too, so what a burst renders as depends on the leading delay and on "
      "the\n"
      "previous instance's gap, and it resamples the AWGN of a bundled "
      "source\n"
      "along with the signal. A per-source on-time cache cannot hold either, "
      "so\n"
      "the cache holds the signal BEFORE the channel and render() runs the "
      "channel\n"
      "over it, through the composer's own renderer: the delay, the gaps, "
      "the\n"
      "noise and (for a PERSIST lifetime) the earlier segments are all in "
      "hand\n"
      "when it runs. A ranged `doppler` / `doppler_rate` is drawn per "
      "instance\n"
      "exactly as compose() draws it, and a seed override moves it. Cost: a\n"
      "Doppler scene's render() is no longer a pure re-weight of the cache -- "
      "each\n"
      "Doppler source runs one resampler pass over its timeline. That pass is "
      "what\n"
      "render() parallelises: a segment's repeat instances render "
      "concurrently\n"
      "when no source PERSISTs (they share no channel), and a PERSIST "
      "segment,\n"
      "whose instances its channels chain, fans out across its sources "
      "instead.\n"
      "The result is the same bits as the serial render. A single burst from "
      "a\n"
      "single source has nothing to fan out, so there the pass is simply the "
      "cost.\n"
      "\n"
      "The one refusal is a BACKGROUND source with Doppler: the background "
      "fold\n"
      "sums those into a single composite before the render, and a channel is "
      "per\n"
      "source, so it cannot be applied to a sum.\n"
      "\n"
      "Parameters\n"
      "----------\n"
      "spec_json : str\n"
      "    A NUL-terminated composer spec JSON string.\n"),
};

static PyObject *
wfm_plan_PlanFromBlob (PyObject *_mod, PyObject *args)
{
  (void)_mod;
  const char *blob     = NULL; /* borrowed bytes buffer */
  Py_ssize_t  blob_len = 0;
  if (!PyArg_ParseTuple (args, "y#", &blob, &blob_len))
    return NULL;
  dp_wfm_plan_t *_h
      = dp_wfm_plan_restore ((const void *)blob, (size_t)blob_len);
  if (!_h)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return NULL;
      PyErr_SetString (PyExc_ValueError, "PlanFromBlob failed");
      return NULL;
    }
  PlanObject *self = (PlanObject *)PlanType.tp_alloc (&PlanType, 0);
  if (!self)
    {
      dp_wfm_plan_destroy (_h);
      return NULL;
    }
  self->h      = _h;
  self->closed = 0;
  return (PyObject *)self;
}

static PyObject *
wfm_plan_PlanFromFile (PyObject *_mod, PyObject *args)
{
  (void)_mod;
  PyObject *path = NULL; /* fspath -> bytes */
  if (!PyArg_ParseTuple (args, "O&", PyUnicode_FSConverter, &path))
    return NULL;
  dp_wfm_plan_t *_h = dp_wfm_plan_load (PyBytes_AS_STRING (path));
  Py_XDECREF (path);
  if (!_h)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return NULL;
      PyErr_SetString (PyExc_ValueError, "PlanFromFile failed");
      return NULL;
    }
  PlanObject *self = (PlanObject *)PlanType.tp_alloc (&PlanType, 0);
  if (!self)
    {
      dp_wfm_plan_destroy (_h);
      return NULL;
    }
  self->h      = _h;
  self->closed = 0;
  return (PyObject *)self;
}

static PyMethodDef wfm_plan_functions[]
    = { { "PlanFromBlob", (PyCFunction)wfm_plan_PlanFromBlob, METH_VARARGS,
          "Construct a Plan via dp_wfm_plan_restore.\n" },
        { "PlanFromFile", (PyCFunction)wfm_plan_PlanFromFile, METH_VARARGS,
          "Construct a Plan via dp_wfm_plan_load.\n" },
        { NULL, NULL, 0, NULL } };

static struct PyModuleDef _moduledef = { PyModuleDef_HEAD_INIT,
                                         "wfm_plan",
                                         NULL,
                                         -1,
                                         wfm_plan_functions,
                                         NULL,
                                         NULL,
                                         NULL,
                                         NULL };

PyMODINIT_FUNC
PyInit_wfm_plan (void)
{
  import_array ();
  if (PyType_Ready (&PlanType) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&PlanType);
  if (PyModule_AddObject (m, "Plan", (PyObject *)&PlanType) < 0)
    {
      Py_DECREF (&PlanType);
      Py_DECREF (m);
      return NULL;
    }
  /* gh-1117: adopt dp_interrupt_guard's process-global state from its owner.
   */
  {
    void     *dp_interrupt_guard_state_ptr (void);
    void      dp_interrupt_guard_state_adopt (void *shared);
    PyObject *_own = PyImport_ImportModule ("doppler.interrupt.interrupt");
    if (!_own)
      {
        Py_DECREF (m);
        return NULL;
      }
    PyObject *_pg = PyObject_GetAttrString (_own, "_jm_pg_dp_interrupt_guard");
    Py_DECREF (_own);
    if (!_pg)
      {
        Py_DECREF (m);
        return NULL;
      }
    void *_p = PyCapsule_GetPointer (
        _pg, "doppler.dp_interrupt_guard._jm_procglobal");
    Py_DECREF (_pg);
    if (!_p)
      {
        Py_DECREF (m);
        return NULL;
      }
    dp_interrupt_guard_state_adopt (_p);
  }
  return m;
}
