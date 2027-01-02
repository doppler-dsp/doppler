/*
 * util_ext.c — Python extension module util
 *
 * Objects:
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/util/util_core.h"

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

static PyObject *
_bind_square_clip (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "y", "lin", NULL };
  Py_complex   y_raw     = { 0.0, 0.0 };
  float        lin       = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Df", _kwlist, &y_raw, &lin))
    return NULL;
  float _Complex y = (float)y_raw.real + (float)y_raw.imag * I;
  return PyComplex_FromDoubles ((double)crealf (dp_square_clip (y, lin)),
                                (double)cimagf (dp_square_clip (y, lin)));
}

static PyObject *
_bind_next_pow_two (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "n", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &n_obj))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n = (size_t)n_raw;
  return PyLong_FromUnsignedLongLong ((unsigned long long)dp_next_pow_two (n));
}

static PyObject *
_bind_saturate (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "v", "lo", "hi", "nan_to", NULL };
  double       v         = 0.0;
  double       lo        = 0.0;
  double       hi        = 0.0;
  double       nan_to    = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddd", _kwlist, &v, &lo, &hi,
                                    &nan_to))
    return NULL;
  return PyFloat_FromDouble (dp_saturate (v, lo, hi, nan_to));
}

static PyObject *
_bind_ema_step (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "state", "x", "alpha", NULL };
  double       state     = 0.0;
  double       x         = 0.0;
  double       alpha     = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddd", _kwlist, &state, &x,
                                    &alpha))
    return NULL;
  return PyFloat_FromDouble (dp_ema_step (state, x, alpha));
}

static PyObject *
_bind_ema_alpha_decim (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "alpha", "d", NULL };
  double             alpha     = 0.0;
  PyObject          *d_obj     = NULL;
  unsigned long long d_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dO", _kwlist, &alpha, &d_obj))
    return NULL;
  if (d_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (d_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      d_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((d_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || d_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "d: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t d = (size_t)d_raw;
  return PyFloat_FromDouble (dp_ema_alpha_decim (alpha, d));
}

static PyObject *
_bind_complement_power (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "p", "x", NULL };
  double       p         = 0.0;
  double       x         = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &p, &x))
    return NULL;
  return PyFloat_FromDouble (dp_complement_power (p, x));
}

static PyObject *
_bind_sinc (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "u", NULL };
  double       u         = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &u))
    return NULL;
  return PyFloat_FromDouble (dp_sinc (u));
}

static PyObject *
_bind_mean_sinc (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "umax", NULL };
  double       umax      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &umax))
    return NULL;
  return PyFloat_FromDouble (dp_mean_sinc (umax));
}

static PyObject *
_bind_simpson_weights (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "w", NULL };
  PyObject    *w_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &w_obj))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (w_obj)
      || PyArray_TYPE ((PyArrayObject *)w_obj) != NPY_DOUBLE
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)w_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)w_obj))
    {
      PyErr_SetString (PyExc_TypeError, "w must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *w_arr = (PyArrayObject *)jm_array_arg (
      w_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "w");
  if (!w_arr)
    {
      return NULL;
    }
  double *w     = (double *)PyArray_DATA (w_arr);
  size_t  w_len = (size_t)PyArray_SIZE (w_arr);
  int     _rc   = dp_simpson_weights (w, w_len);
  Py_DECREF (w_arr);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_RuntimeError, "dp_simpson_weights failed (rc=%d)",
                    (int)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
_bind_midpoint_nodes (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "u", NULL };
  PyObject    *u_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &u_obj))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (u_obj)
      || PyArray_TYPE ((PyArrayObject *)u_obj) != NPY_DOUBLE
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)u_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)u_obj))
    {
      PyErr_SetString (PyExc_TypeError, "u must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *u_arr = (PyArrayObject *)jm_array_arg (
      u_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "u");
  if (!u_arr)
    {
      return NULL;
    }
  double *u     = (double *)PyArray_DATA (u_arr);
  size_t  u_len = (size_t)PyArray_SIZE (u_arr);
  dp_midpoint_nodes (u, u_len);
  Py_DECREF (u_arr);
  Py_RETURN_NONE;
}

static PyObject *
_bind_gauss_hermite (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "z", "p", NULL };
  PyObject    *z_obj     = NULL;
  PyObject    *p_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &z_obj, &p_obj))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (z_obj)
      || PyArray_TYPE ((PyArrayObject *)z_obj) != NPY_DOUBLE
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)z_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)z_obj))
    {
      PyErr_SetString (PyExc_TypeError, "z must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *z_arr = (PyArrayObject *)jm_array_arg (
      z_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "z");
  if (!z_arr)
    {
      return NULL;
    }
  double *z     = (double *)PyArray_DATA (z_arr);
  size_t  z_len = (size_t)PyArray_SIZE (z_arr);
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (p_obj)
      || PyArray_TYPE ((PyArrayObject *)p_obj) != NPY_DOUBLE
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)p_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)p_obj))
    {
      PyErr_SetString (PyExc_TypeError, "p must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      Py_DECREF (z_arr);
      return NULL;
    }
  PyArrayObject *p_arr = (PyArrayObject *)jm_array_arg (
      p_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "p");
  if (!p_arr)
    {
      Py_DECREF (z_arr);
      return NULL;
    }
  double *p     = (double *)PyArray_DATA (p_arr);
  size_t  p_len = (size_t)PyArray_SIZE (p_arr);
  int     _rc   = dp_gauss_hermite (z, z_len, p, p_len);
  Py_DECREF (z_arr);
  Py_DECREF (p_arr);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_RuntimeError, "dp_gauss_hermite failed (rc=%d)",
                    (int)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
_bind_random_bytes (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "n", "seed", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0ULL;
  PyObject          *seed_obj  = NULL;
  unsigned long long seed_raw  = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &n_obj,
                                    &seed_obj))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n = (size_t)n_raw;
  if (seed_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (seed_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      seed_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((seed_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || seed_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "seed: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  uint64_t seed      = (uint64_t)seed_raw;
  size_t   _dim_need = (size_t)(n);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "random_bytes: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_UINT8, 0);
  if (!_out)
    {
      return NULL;
    }
  dp_random_bytes (n, seed, (uint8_t *)PyArray_DATA ((PyArrayObject *)_out));
  return _out;
}

static PyObject *
_bind_random_ints (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[] = { "n", "low", "high", "seed", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0ULL;
  long long          low_raw   = 0LL;
  long long          high_raw  = 0LL;
  PyObject          *seed_obj  = NULL;
  unsigned long long seed_raw  = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OLL|O", _kwlist, &n_obj,
                                    &low_raw, &high_raw, &seed_obj))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t  n    = (size_t)n_raw;
  int64_t low  = (int64_t)low_raw;
  int64_t high = (int64_t)high_raw;
  if (seed_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (seed_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      seed_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((seed_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || seed_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "seed: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  uint64_t seed      = (uint64_t)seed_raw;
  size_t   _dim_need = (size_t)(n);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "random_ints: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT64, 0);
  if (!_out)
    {
      return NULL;
    }
  const char *_why = NULL;
  size_t      _n   = (size_t)dp_random_ints (
      n, low, high, seed, (int64_t *)PyArray_DATA ((PyArrayObject *)_out),
      &_why);
  if (_n == 0)
    {
      Py_DECREF (_out);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_RuntimeError,
                         "dp_random_ints failed (returned 0)");
      return NULL;
    }
  if ((size_t)(_n) > (size_t)(_dim))
    {
      Py_DECREF (_out);
      PyErr_Format (PyExc_RuntimeError,
                    "random_ints: wrote %zu elements into a buffer of %zu",
                    (size_t)(_n), (size_t)(_dim));
      return NULL;
    }
  PyArray_DIMS ((PyArrayObject *)_out)[0] = (npy_intp)_n;
  return _out;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef util_module_methods[] = {
  { "square_clip", (PyCFunction)(void *)_bind_square_clip,
    METH_VARARGS | METH_KEYWORDS,
    "Square-clip a complex sample: clip the real and imaginary parts "
    "independently to [-lin, lin] (a square region in the IQ plane).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "y : complex\n"
    "    Complex CF32 input sample.\n"
    "lin : float\n"
    "    Per-component clip threshold (linear amplitude, >= 0). Values\n"
    "    outside `[-lin, lin]` are clamped; values on the boundary are\n"
    "    preserved exactly.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "complex\n"
    "    Sample with each component limited to `[-lin, lin]`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import square_clip\n"
    ">>> square_clip(0.5+0.25j, 1.0)   # within bounds, passed through\n"
    "(0.5+0.25j)\n"
    ">>> square_clip(2.0+0.5j, 1.0)    # real clipped, imag unchanged\n"
    "(1+0.5j)\n"
    ">>> square_clip(3.0-4.0j, 1.0)    # both components clipped\n"
    "(1-1j)\n"
    ">>> square_clip(0.5+0.5j, 0.25)   # smaller threshold clips both\n"
    "(0.25+0.25j)\n"
    ">>> square_clip(-2.0+0.0j, 1.0)   # negative real clipped\n"
    "(-1+0j)\n" },
  { "next_pow_two", (PyCFunction)(void *)_bind_next_pow_two,
    METH_VARARGS | METH_KEYWORDS,
    "Smallest power of two greater than or equal to n. The transform-sizing "
    "primitive: zero-padded FFT lengths, ring capacities and grow-on-demand "
    "buffers all want the same rounding, and five identical private copies of "
    "it were in the tree before this one. Saturating rather than wrapping -- "
    "0 is returned when the answer exceeds SIZE_MAX, because a doubling loop "
    "run past the top shifts to zero and spins forever.\n"
    "\n"
    "The transform-sizing primitive. A zero-padded FFT length, a ring\n"
    "capacity, a grow-on-demand buffer -- all of them want the same \"round\n"
    "up to a power of two\", and all of them had been writing the doubling\n"
    "loop out where they stood. FIVE identical private copies were in the\n"
    "tree when this landed -- `detector/det_private.h`, `delay_core.c`,\n"
    "`psd_core.c`, `specan_core.c` and `ppe_core.c`, each a `static` one\n"
    "none of the others could reach -- alongside bare `while (c < n) c *= 2`\n"
    "loops seeded from whatever each caller happened to start at, which is\n"
    "the shape that lets one quietly start at 4 and another at 1 and neither\n"
    "be wrong until they are compared. None of the four guarded the overflow\n"
    "below.\n"
    "\n"
    "Saturating rather than wrapping: a doubling loop run past the top of\n"
    "`size_t` shifts to zero and spins forever, so the one case that cannot\n"
    "be expressed returns 0 instead of hanging. A caller sizing an\n"
    "allocation gets a refusal it can see.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Value to round up. 0 and 1 both give 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The smallest power of two >= n, or 0 if that exceeds `SIZE_MAX`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import next_pow_two\n"
    ">>> next_pow_two(0), next_pow_two(1), next_pow_two(2)\n"
    "(1, 1, 2)\n"
    ">>> next_pow_two(3), next_pow_two(4), next_pow_two(5)\n"
    "(4, 4, 8)\n"
    ">>> next_pow_two(1000)        # a zero-padded transform length\n"
    "1024\n"
    ">>> next_pow_two(1 << 20)     # already a power of two, unchanged\n"
    "1048576\n" },
  { "saturate", (PyCFunction)(void *)_bind_saturate,
    METH_VARARGS | METH_KEYWORDS,
    "Saturate a value into [lo, hi], total over every double including NaN "
    "and both infinities. The NaN destination is a parameter because which "
    "end is safe is domain knowledge: a gain control guarding a measured "
    "power wants the ceiling, a lock statistic wants the floor. Use it at the "
    "boundary where an untrusted value first becomes persistent state -- the "
    "input of an EMA, accumulator or integrator.\n"
    "\n"
    "`fmin`/`fmax` are not enough for this job. A plain `fmin(fmax(v, lo),\n"
    "hi)` propagates NaN on some platforms and silently returns a bound on\n"
    "others, and a hand-written `v > hi ? hi : v` leaves NaN untouched,\n"
    "because every comparison against NaN is false. This function has no\n"
    "fall-through: a value that is neither inside the interval, nor below\n"
    "it, nor above it can only be NaN.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "v : float\n"
    "    Value to saturate. Any double.\n"
    "lo : float\n"
    "    Lower bound, returned for any `v < lo`.\n"
    "hi : float\n"
    "    Upper bound, returned for any `v > hi`.\n"
    "nan_to : float\n"
    "    Returned when `v` is NaN. Pick the end that is safe in the caller's\n"
    "    own terms; it is usually `lo` or `hi`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    `v` when `lo <= v <= hi`, otherwise `lo`, `hi` or `nan_to`.\n"
    "\n"
    "Notes\n"
    "-----\n"
    "Why the NaN destination is the caller's Which end is *safe* is domain\n"
    "knowledge, not arithmetic. A gain control guarding a measured power\n"
    "wants NaN at the **ceiling** — an unknown level must drive the gain\n"
    "down, because too little gain loses a signal while too much rails\n"
    "everything downstream. A lock statistic wants NaN at the **floor** — an\n"
    "unknown lock is not a lock. Baking either choice in would hand the\n"
    "wrong default to half its callers, so `nan_to` is a parameter and each\n"
    "call site states its own safe direction.\n"
    "\n"
    "Where to use it At the boundary where an untrusted value first becomes\n"
    "**persistent state** — the input of an EMA, an accumulator, or an\n"
    "integrator. Ahead of that boundary a bad value corrupts one output and\n"
    "is gone; past it, it is remembered and every quantity derived from it\n"
    "inherits the damage. One guard there makes the whole downstream chain\n"
    "total, where a clamp at each stage is several chances to miss one.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import saturate\n"
    ">>> saturate(0.5, 0.0, 1.0, 1.0)     # inside the interval\n"
    "0.5\n"
    ">>> saturate(2.0, 0.0, 1.0, 1.0)     # above the ceiling\n"
    "1.0\n"
    ">>> saturate(-3.0, 0.0, 1.0, 1.0)    # below the floor\n"
    "0.0\n"
    ">>> saturate(float(\"inf\"), 0.0, 1.0, 1.0)   # infinity is just above\n"
    "1.0\n"
    ">>> saturate(float(\"nan\"), 0.0, 1.0, 1.0)   # NaN takes the caller's "
    "end\n"
    "1.0\n"
    ">>> saturate(float(\"nan\"), 0.0, 1.0, 0.0)   # ... which may be the "
    "other\n"
    "0.0\n" },
  { "ema_step", (PyCFunction)(void *)_bind_ema_step,
    METH_VARARGS | METH_KEYWORDS,
    "One step of a first-order exponential moving average, state + alpha*(x - "
    "state). The canonical EMA for the library: it was written out four times "
    "in two different algebraic forms before this existed, and duplicated "
    "implementations drift. The incremental form is the more accurate of the "
    "two everywhere the library operates, by a margin that grows as the "
    "average lengthens; alpha == 1 (pass-through) and alpha == 0 (frozen) are "
    "both exact. NOT total in x -- a non-finite observation poisons the state "
    "permanently, because an EMA remembers, so saturate() belongs on this "
    "function's input.\n"
    "\n"
    "The canonical EMA for the whole library. It was written out four times\n"
    "before this existed — `agc` (power detector), `async_dsss_receiver`\n"
    "(its symbol lock, now a block's sums), `acc_trace` (DP_ACC_TRACE_EXP)\n"
    "and the recursion `det_ema_alpha` sizes — in **two different algebraic\n"
    "forms**, which are identical on paper and not in floating point.\n"
    "Duplicated implementations drift; this is the one.\n"
    "\n"
    "### Why this form, and not `alpha*x + (1-alpha)*state`\n"
    "\n"
    "Both were measured against a 60-digit reference over 5000 steps. The\n"
    "incremental form written here is the more accurate one everywhere the\n"
    "library actually operates, by a margin that grows as the average gets\n"
    "longer — which is the direction a narrow-band estimator moves:\n"
    "\n"
    "| `alpha` | this form | `alpha*x + (1-alpha)*state` |\n"
    "|---------|-----------|------------------------------|\n"
    "| 0.05    | 9.0e-17   | 6.5e-16                      |\n"
    "| 1e-3    | 3.1e-16   | 1.6e-15                      |\n"
    "| 1e-5    | 2.7e-17   | 5.4e-15                      |\n"
    "\n"
    "The other form wins exactly one case, and it is a boundary rather than\n"
    "a regime: at `alpha == 1` it returns `x` bit-exactly while the\n"
    "incremental form does not (measured inexact for 9.6% of random `(state,\n"
    "x)` pairs, because `state + 1*(x - state)` rounds twice). That case is\n"
    "real — `det_ema_alpha` returns exactly 1.0 for \"no gain requested, so\n"
    "no averaging\" — so it is handled explicitly below rather than paid for\n"
    "at every alpha.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "state : float\n"
    "    Current EMA state.\n"
    "x : float\n"
    "    New observation.\n"
    "alpha : float\n"
    "    Coefficient in `[0, 1]`. `1` is pass-through (no averaging) and is\n"
    "    exact; `0` freezes the state and is exact. A value above 1\n"
    "    saturates to pass-through rather than overshooting.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The updated state.\n"
    "\n"
    "Notes\n"
    "-----\n"
    "NOT total in `x`: a non-finite observation poisons the state\n"
    "permanently, because an EMA remembers. That is deliberate — the guard\n"
    "belongs at the boundary where an untrusted value first becomes\n"
    "persistent state, which is this function's input. Use ::dp_saturate\n"
    "there, as `dp_agc_steps` does. See `agc_core.h` for what one unguarded\n"
    "non-finite sample cost.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import ema_step\n"
    ">>> ema_step(0.0, 1.0, 0.5)          # halfway to the observation\n"
    "0.5\n"
    ">>> ema_step(2.0, 2.0, 0.25)         # at its fixed point, no motion\n"
    "2.0\n"
    ">>> ema_step(1.0, 7.0, 1.0)          # alpha 1 is exact pass-through\n"
    "7.0\n"
    ">>> ema_step(1.0, 7.0, 0.0)          # alpha 0 freezes the state\n"
    "1.0\n" },
  { "ema_alpha_decim", (PyCFunction)(void *)_bind_ema_alpha_decim,
    METH_VARARGS | METH_KEYWORDS,
    "The EMA coefficient that advances d samples in one step, 1 - (1 - "
    "alpha)^d. A decimated loop updates once per chunk of d samples and must "
    "not thereby change its own time constant. Computed through expm1/log1p "
    "because the direct expression cancels catastrophically for small alpha "
    "-- 26865 ulps off at alpha 1e-5, d 1 -- and being exact at d == 1 is "
    "what lets the decimated and per-sample paths be compared bit-for-bit.\n"
    "\n"
    "A decimated loop updates its average once per chunk of `d` samples and\n"
    "must not thereby change its own time constant. Compounding the pole\n"
    "exactly is what makes `decim` a performance knob instead of a retune.\n"
    "\n"
    "### Why `expm1`/`log1p` rather than the direct expression\n"
    "\n"
    "`1.0 - pow(1.0 - alpha, d)` cancels catastrophically for small `alpha`,\n"
    "and the damage is worst exactly where a narrow-band estimator lives.\n"
    "Measured at `d == 1`, where the answer must be `alpha` itself:\n"
    "\n"
    "| `alpha` | direct `1-(1-alpha)^1` | this function |\n"
    "|---------|------------------------|---------------|\n"
    "| 0.05    | 6 ulps off             | exact         |\n"
    "| 1e-5    | 26865 ulps off         | exact         |\n"
    "\n"
    "`dp_agc_steps` used the repeated-multiply form and had this defect; it\n"
    "now forms BOTH its per-chunk coefficients with this function. Being\n"
    "exact at `d == 1` is the property that lets a caller set `decim = 1`\n"
    "and get bit-for-bit the undecimated recursion, so the decimated and\n"
    "per-sample paths can be compared at all.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "alpha : float\n"
    "    Per-sample coefficient in `[0, 1]`.\n"
    "d : int\n"
    "    Chunk length in samples, `>= 1`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The per-chunk coefficient, in `[0, 1]`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import ema_alpha_decim\n"
    ">>> ema_alpha_decim(0.05, 1)         # d == 1 returns alpha exactly\n"
    "0.05\n"
    ">>> round(ema_alpha_decim(0.05, 8), 12)\n"
    "0.336579568711\n"
    ">>> ema_alpha_decim(1.0, 4)          # pass-through stays pass-through\n"
    "1.0\n"
    ">>> ema_alpha_decim(0.0, 8)          # frozen stays frozen\n"
    "0.0\n" },
  { "complement_power", (PyCFunction)(void *)_bind_complement_power,
    METH_VARARGS | METH_KEYWORDS,
    "1 - (1 - p)^x for p in [0, 1] and real x >= 0, computed through "
    "expm1/log1p so it stays accurate when p is small. The one kernel behind "
    "two library quantities: the EMA coefficient that advances d samples "
    "(ema_alpha_decim, x = d) and the per-cell false-alarm probability that "
    "splits a search's Pfa over n independent cells (det_pfa_cell, x = 1/n).\n"
    "\n"
    "Written directly, `1 - pow(1 - p, x)` loses everything `1 - p` rounded\n"
    "away: at `p = 1e-5` it is 26865 ulps off. `-expm1(x * log1p(-p))` is\n"
    "the same quantity with nothing cancelled.\n"
    "\n"
    "Two library quantities are this one expression, and both call it:\n"
    "\n"
    "- the EMA coefficient that advances `d` samples in one step,\n"
    "  ema_alpha_decim(alpha, d) (`x = d`);\n"
    "- the per-cell false-alarm probability that splits a search's `pfa`\n"
    "  over `n` independent cells, det_pfa_cell(pfa, n) (`x = 1/n`, Šidák).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "p : float\n"
    "    Per-trial probability, in `[0, 1]`.\n"
    "x : float\n"
    "    Number of trials, any real `x >= 0`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    `1 - (1 - p)^x`; exactly `p` at `x == 1`, 0 at `x == 0` or `p <=\n"
    "    0`, and 1 at `p >= 1` (for `x > 0`).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import complement_power\n"
    ">>> complement_power(0.05, 1.0)          # one trial is p exactly\n"
    "0.05\n"
    ">>> round(complement_power(0.5, 2.0), 12)  # 1 - 0.25\n"
    "0.75\n"
    ">>> round(complement_power(1e-3, 1 / 1000) * 1e6, 6)  # Sidak split\n"
    "1.0005\n"
    ">>> complement_power(0.3, 0.0)\n"
    "0.0\n" },
  { "sinc", (PyCFunction)(void *)_bind_sinc, METH_VARARGS | METH_KEYWORDS,
    "Normalized sinc, sin(pi u)/(pi u), with sinc(0) = 1: the amplitude "
    "response of a rectangular window, so the straddle loss of a signal u "
    "bins off a DFT bin's centre.\n"
    "\n"
    "The amplitude response of a rectangular window, which makes it the\n"
    "straddle loss of every correlator and DFT: a signal `u` bins off a\n"
    "bin's centre keeps `sinc(u)` of its amplitude in that bin.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "u : float\n"
    "    Offset, in bins (any real).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    `sin(pi u) / (pi u)`, and exactly 1 at `u == 0`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import sinc\n"
    ">>> sinc(0.0)\n"
    "1.0\n"
    ">>> round(sinc(0.5), 12)                 # half a bin: 2/pi\n"
    "0.636619772368\n"
    ">>> abs(sinc(1.0)) < 1e-15               # the first null\n"
    "True\n" },
  { "mean_sinc", (PyCFunction)(void *)_bind_mean_sinc,
    METH_VARARGS | METH_KEYWORDS,
    "The mean of sinc(u) over u in [0, umax]: the average amplitude loss of a "
    "signal whose offset from the nearest bin centre is uniform over umax "
    "bins. 1 for umax <= 0. 64-interval Simpson (simpson_weights) over "
    "segments of at most half a bin: within 3e-10 at any umax.\n"
    "\n"
    "The average amplitude loss of a signal whose offset from the nearest\n"
    "bin centre is uniform over `umax` bins: the scalloping a Pd model\n"
    "averages over, where sinc(umax) would be only the worst case.\n"
    "64-interval Simpson (dp_simpson_weights()) over segments of at most\n"
    "half a bin: within 3e-10 at any umax, far below any model this feeds.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "umax : float\n"
    "    Upper end of the offset, in bins.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The mean; 1 for `umax <= 0`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import mean_sinc\n"
    ">>> mean_sinc(0.0)\n"
    "1.0\n"
    ">>> round(mean_sinc(0.5), 9)             # uniform over half a bin\n"
    "0.8726543\n" },
  { "simpson_weights", (PyCFunction)(void *)_bind_simpson_weights,
    METH_VARARGS | METH_KEYWORDS,
    "Fill w with composite Simpson weights for the MEAN of a function over an "
    "interval: sum(w[i] * f(a + i*(b - a)/(n - 1))) approximates the mean of "
    "f over [a, b], for n = len(w) odd and at least 3. The weights sum to 1. "
    "Raises for any other length.\n"
    "\n"
    "With `n = w_len` points, `sum(w[i] * f(a + i*(b - a)/(n - 1)))` is the\n"
    "mean of `f` over `[a, b]` (multiply by `b - a` for the integral). The\n"
    "weights are `1, 4, 2, 4, ..., 2, 4, 1` over `3 (n - 1)` and sum to 1.\n"
    "Exact for any cubic; the error falls as `(n - 1)^-4` for a smooth `f`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "w : npt.NDArray[np.float64]\n"
    "    Output, `w_len` weights.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.util import simpson_weights\n"
    ">>> w = np.empty(5)\n"
    ">>> simpson_weights(w)\n"
    ">>> w * 12                               # 1, 4, 2, 4, 1 over 12\n"
    "array([1., 4., 2., 4., 1.])\n"
    ">>> u = np.linspace(0.0, 1.0, 5)\n"
    ">>> round(float(w @ u**3), 12)           # mean of u^3 over [0, 1]\n"
    "0.25\n" },
  { "midpoint_nodes", (PyCFunction)(void *)_bind_midpoint_nodes,
    METH_VARARGS | METH_KEYWORDS,
    "Fill u with the midpoint-rule nodes on [0, 1], u[k] = (k + 1/2)/n for n "
    "= len(u): the points a uniform average over n equal cells is evaluated "
    "at, each weighted 1/n.\n"
    "\n"
    "The points a uniform average over `n` equal cells is evaluated at, each\n"
    "weighted `1/n`. Scale to `[a, b]` as `a + (b - a) * u[k]`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "u : npt.NDArray[np.float64]\n"
    "    Output, `u_len` nodes, ascending.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.util import midpoint_nodes\n"
    ">>> u = np.empty(4)\n"
    ">>> midpoint_nodes(u)\n"
    ">>> u\n"
    "array([0.125, 0.375, 0.625, 0.875])\n" },
  { "gauss_hermite", (PyCFunction)(void *)_bind_gauss_hermite,
    METH_VARARGS | METH_KEYWORDS,
    "Fill z and p with the n-point Gauss-Hermite rule for a STANDARD NORMAL: "
    "sum(p[i] * f(z[i])) approximates E[f(Z)], Z ~ N(0, 1), exactly for any "
    "polynomial f of degree up to 2n - 1. For X ~ N(mu, sigma^2) evaluate "
    "f(mu + sigma * z[i]). Nodes ascend and the weights sum to 1. z and p "
    "must be the same length n >= 1; raises otherwise.\n"
    "\n"
    "`sum(p[i] * f(z[i]))` approximates `E[f(Z)]`, `Z ~ N(0, 1)`, and is\n"
    "exact for any polynomial `f` of degree up to `2n - 1`. For `X ~ N(mu,\n"
    "sigma^2)`, evaluate `f(mu + sigma * z[i])`. The nodes ascend and are\n"
    "symmetric about 0; the weights sum to 1.\n"
    "\n"
    "The nodes are the roots of the probabilists' Hermite polynomial `He_n`,\n"
    "found by Newton's method on its orthonormal recurrence `h[k+1] = (z\n"
    "h[k] - sqrt(k) h[k-1]) / sqrt(k+1)`, which cannot overflow the way\n"
    "`He_n` and `n!` do. Each starts from the classical asymptotic guesses\n"
    "(Numerical Recipes' `gauher`). The weight of a root is `1 / (n\n"
    "h[n-1](z)^2)`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "z : npt.NDArray[np.float64]\n"
    "    Output, `n` nodes.\n"
    "p : npt.NDArray[np.float64]\n"
    "    Output, `n` weights.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.util import gauss_hermite\n"
    ">>> z, p = np.empty(2), np.empty(2)\n"
    ">>> gauss_hermite(z, p)\n"
    ">>> z, p                                 # +-1, each half\n"
    "(array([-1.,  1.]), array([0.5, 0.5]))\n"
    ">>> z, p = np.empty(5), np.empty(5)\n"
    ">>> gauss_hermite(z, p)\n"
    ">>> round(float(p @ z**4), 12)           # E[Z^4] = 3\n"
    "3.0\n" },
  { "random_bytes", (PyCFunction)(void *)_bind_random_bytes,
    METH_VARARGS | METH_KEYWORDS,
    "Random bytes for test data, 0 to 255, all equally likely: the same for a "
    "seed in C, C++ and Python, on every machine. Not for keys or passwords.\n"
    "\n"
    "Each byte is 0 to 255, all equally likely. The same seed gives the same\n"
    "bytes in C, C++ and Python, on every platform, and a longer call begins\n"
    "with what a shorter one gave. Neighboring seeds give unrelated bytes,\n"
    "so give frame `i` of a stream the seed `seed + i`.\n"
    "\n"
    "Not for keys or passwords: whoever knows the seed has the bytes.\n"
    "\n"
    "For random bits, one a byte, call random_ints(n, 0, 1), or unpack these\n"
    "bytes. For a sequence a receiver can make again bit by bit, use `PN`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    How many bytes.\n"
    "seed : int, default 1\n"
    "    Any whole number from 0 to 2^64 - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import random_bytes\n"
    ">>> random_bytes(8)\n"
    "array([ 30,  97,  57, 116,   8, 171,  65,  94], dtype=uint8)\n"
    ">>> random_bytes(4)                  # the same seed: the same start\n"
    "array([ 30,  97,  57, 116], dtype=uint8)\n"
    ">>> random_bytes(4, seed=2)\n"
    "array([180, 132, 215,  15], dtype=uint8)\n" },
  { "random_ints", (PyCFunction)(void *)_bind_random_ints,
    METH_VARARGS | METH_KEYWORDS,
    "Random whole numbers from low to high, both included and all equally "
    "likely: the same for a seed in C, C++ and Python, on every machine. "
    "Raises ValueError when low is above high or n is 0. Not for keys or "
    "passwords.\n"
    "\n"
    "Every number in the range is equally likely: a draw outside it is drawn\n"
    "again, never wrapped into it. The same seed gives the same numbers in\n"
    "C, C++ and Python, on every platform, and a longer call begins with\n"
    "what a shorter one gave. Neighboring seeds give unrelated numbers, and\n"
    "so do random_bytes() and this with the same seed.\n"
    "\n"
    "Use it for what varies from one test to the next, a frame's length say.\n"
    "Not for keys or passwords.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    How many numbers, 1 or more.\n"
    "low : int\n"
    "    The smallest number that can come up.\n"
    "high : int\n"
    "    The largest. Equal to `low` it gives that number each time; below\n"
    "    it, the call is refused.\n"
    "seed : int, default 1\n"
    "    Any whole number from 0 to 2^64 - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int64]\n"
    "    All `n` numbers, or none when `low` is above `high` or `n` is 0:\n"
    "    Python then raises ValueError. C returns how many, `n` or 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import random_ints\n"
    ">>> random_ints(5, 1, 1017)          # five frame lengths\n"
    "array([105, 728, 123, 599, 590])\n"
    ">>> random_ints(10, 0, 1, seed=3)    # ten bits\n"
    "array([1, 1, 0, 1, 1, 1, 1, 0, 1, 1])\n"
    ">>> random_ints(5, 10, 1)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: low is above high, so there is no number to draw\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef util_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "util",
  .m_doc
  = "Shared utilities used across the doppler modules: the numeric helpers, "
    "and\n"
    "`fromto`, the path from a calling script to where it writes.\n"
    "\n"
    "`square_clip` is the per-component hard limiter the AGC and other\n"
    "saturating paths use; `saturate` is the total range guard a loop puts "
    "on\n"
    "its own state, NaN included; `ema_step` and `ema_alpha_decim` are the\n"
    "library's one exponential moving average and the coefficient that "
    "advances\n"
    "it a whole chunk at a time, with `complement_power` the kernel behind "
    "that\n"
    "coefficient; `sinc` and `mean_sinc` are the straddle loss of a "
    "correlator\n"
    "or DFT bin; and `simpson_weights`, `midpoint_nodes` and `gauss_hermite`\n"
    "are quadrature rules that fill arrays in place, so the same rule runs in "
    "C\n"
    "and Python with no callback across the boundary. `random_bytes` and\n"
    "`random_ints` make test data that is the same for a seed in C and "
    "Python.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.util import square_clip\n"
    ">>> square_clip(2 + 0j, 1.0)\n"
    "(1+0j)\n"
    "\n"
    "Where a NaN lands is a parameter, because which end is safe is domain\n"
    "knowledge: an unknown level reads loud, an unknown lock statistic reads\n"
    "unlocked.\n"
    "\n"
    ">>> from doppler.util import saturate, ema_step\n"
    ">>> saturate(float(\"nan\"), 0.0, 1.0, 1.0), saturate(float(\"nan\"), "
    "0.0, 1.0, 0.0)\n"
    "(1.0, 0.0)\n"
    ">>> ema_step(1.0, 7.0, 1.0), ema_step(1.0, 7.0, 0.0)   # alpha 1 passes, "
    "0 freezes\n"
    "(7.0, 1.0)\n",
  .m_size    = -1,
  .m_methods = util_module_methods,
};

PyMODINIT_FUNC
PyInit_util (void)
{
  import_array ();

  PyObject *m = PyModule_Create (&util_moduledef);
  if (!m)
    return NULL;

  return m;
}
