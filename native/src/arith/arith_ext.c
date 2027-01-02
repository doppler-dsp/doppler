/*
 * arith_ext.c — Python extension module arith
 *
 * Objects: AccQ15, AccQ8
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/arith/arith_core.h"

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

#include "arith_ext_acc_q15.c"
#include "arith_ext_acc_q8.c"

static PyObject *
_bind_add_q15 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int16_t *a     = (const int16_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int16_t *b         = (const int16_t *)PyArray_DATA (b_arr);
  size_t         b_len     = (size_t)PyArray_SIZE (b_arr);
  size_t         _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "add_q15: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT16, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_add_q15 (a, a_len, b, b_len,
              (int16_t *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_sub_q15 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int16_t *a     = (const int16_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int16_t *b         = (const int16_t *)PyArray_DATA (b_arr);
  size_t         b_len     = (size_t)PyArray_SIZE (b_arr);
  size_t         _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "sub_q15: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT16, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_sub_q15 (a, a_len, b, b_len,
              (int16_t *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_mul_q15 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int16_t *a     = (const int16_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int16_t *b         = (const int16_t *)PyArray_DATA (b_arr);
  size_t         b_len     = (size_t)PyArray_SIZE (b_arr);
  size_t         _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "mul_q15: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT16, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_mul_q15 (a, a_len, b, b_len,
              (int16_t *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_dot_q15 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int16_t *a     = (const int16_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int16_t *b     = (const int16_t *)PyArray_DATA (b_arr);
  size_t         b_len = (size_t)PyArray_SIZE (b_arr);
  int64_t        _r    = dp_dot_q15 (a, a_len, b, b_len);
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return PyLong_FromLongLong ((long long)_r);
}

static PyObject *
_bind_shl_q15 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "n", NULL };
  PyObject    *a_obj     = NULL;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oi", _kwlist, &a_obj, &n))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int16_t *a         = (const int16_t *)PyArray_DATA (a_arr);
  size_t         a_len     = (size_t)PyArray_SIZE (a_arr);
  size_t         _dim_need = (size_t)(a_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      PyErr_Format (PyExc_OverflowError,
                    "shl_q15: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT16, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  dp_shl_q15 (a, a_len, (int16_t *)PyArray_DATA ((PyArrayObject *)_out), n);
  Py_DECREF (a_arr);
  return _out;
}

static PyObject *
_bind_shr_q15 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "n", NULL };
  PyObject    *a_obj     = NULL;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oi", _kwlist, &a_obj, &n))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT16, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int16_t *a         = (const int16_t *)PyArray_DATA (a_arr);
  size_t         a_len     = (size_t)PyArray_SIZE (a_arr);
  size_t         _dim_need = (size_t)(a_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      PyErr_Format (PyExc_OverflowError,
                    "shr_q15: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT16, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  dp_shr_q15 (a, a_len, (int16_t *)PyArray_DATA ((PyArrayObject *)_out), n);
  Py_DECREF (a_arr);
  return _out;
}

static PyObject *
_bind_add_q8 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int8_t  *a     = (const int8_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int8_t *b         = (const int8_t *)PyArray_DATA (b_arr);
  size_t        b_len     = (size_t)PyArray_SIZE (b_arr);
  size_t        _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "add_q8: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT8, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_add_q8 (a, a_len, b, b_len,
             (int8_t *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_sub_q8 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int8_t  *a     = (const int8_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int8_t *b         = (const int8_t *)PyArray_DATA (b_arr);
  size_t        b_len     = (size_t)PyArray_SIZE (b_arr);
  size_t        _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "sub_q8: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT8, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_sub_q8 (a, a_len, b, b_len,
             (int8_t *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_mul_q8 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int8_t  *a     = (const int8_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int8_t *b         = (const int8_t *)PyArray_DATA (b_arr);
  size_t        b_len     = (size_t)PyArray_SIZE (b_arr);
  size_t        _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "mul_q8: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT8, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_mul_q8 (a, a_len, b, b_len,
             (int8_t *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_dot_q8 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int8_t  *a     = (const int8_t *)PyArray_DATA (a_arr);
  size_t         a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const int8_t *b     = (const int8_t *)PyArray_DATA (b_arr);
  size_t        b_len = (size_t)PyArray_SIZE (b_arr);
  int32_t       _r    = dp_dot_q8 (a, a_len, b, b_len);
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return PyLong_FromLong ((long)_r);
}

static PyObject *
_bind_shl_q8 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "n", NULL };
  PyObject    *a_obj     = NULL;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oi", _kwlist, &a_obj, &n))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int8_t *a         = (const int8_t *)PyArray_DATA (a_arr);
  size_t        a_len     = (size_t)PyArray_SIZE (a_arr);
  size_t        _dim_need = (size_t)(a_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      PyErr_Format (PyExc_OverflowError,
                    "shl_q8: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT8, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  dp_shl_q8 (a, a_len, (int8_t *)PyArray_DATA ((PyArrayObject *)_out), n);
  Py_DECREF (a_arr);
  return _out;
}

static PyObject *
_bind_shr_q8 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "n", NULL };
  PyObject    *a_obj     = NULL;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oi", _kwlist, &a_obj, &n))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int8_t *a         = (const int8_t *)PyArray_DATA (a_arr);
  size_t        a_len     = (size_t)PyArray_SIZE (a_arr);
  size_t        _dim_need = (size_t)(a_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      PyErr_Format (PyExc_OverflowError,
                    "shr_q8: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT8, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  dp_shr_q8 (a, a_len, (int8_t *)PyArray_DATA ((PyArrayObject *)_out), n);
  Py_DECREF (a_arr);
  return _out;
}

static PyObject *
_bind_shl_i64 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "n", NULL };
  PyObject    *a_obj     = NULL;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oi", _kwlist, &a_obj, &n))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT64, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int64_t *a         = (const int64_t *)PyArray_DATA (a_arr);
  size_t         a_len     = (size_t)PyArray_SIZE (a_arr);
  size_t         _dim_need = (size_t)(a_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      PyErr_Format (PyExc_OverflowError,
                    "shl_i64: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT64, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  dp_shl_i64 (a, a_len, (int64_t *)PyArray_DATA ((PyArrayObject *)_out), n);
  Py_DECREF (a_arr);
  return _out;
}

static PyObject *
_bind_shr_i64 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "n", NULL };
  PyObject    *a_obj     = NULL;
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oi", _kwlist, &a_obj, &n))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_INT64, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const int64_t *a         = (const int64_t *)PyArray_DATA (a_arr);
  size_t         a_len     = (size_t)PyArray_SIZE (a_arr);
  size_t         _dim_need = (size_t)(a_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      PyErr_Format (PyExc_OverflowError,
                    "shr_i64: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_INT64, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  dp_shr_i64 (a, a_len, (int64_t *)PyArray_DATA ((PyArrayObject *)_out), n);
  Py_DECREF (a_arr);
  return _out;
}

static PyObject *
_bind_cmul_cf32 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const float _Complex *a     = (const float _Complex *)PyArray_DATA (a_arr);
  size_t                a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject        *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const float _Complex *b     = (const float _Complex *)PyArray_DATA (b_arr);
  size_t                b_len = (size_t)PyArray_SIZE (b_arr);
  size_t                _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "cmul_cf32: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_COMPLEX64, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_cmul_cf32 (a, a_len, b, b_len,
                (float _Complex *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

static PyObject *
_bind_cmul_cf64 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "a", "b", NULL };
  PyObject    *a_obj     = NULL;
  PyObject    *b_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &a_obj, &b_obj))
    return NULL;
  PyArrayObject *a_arr = (PyArrayObject *)jm_array_arg (
      a_obj, NPY_COMPLEX128, NPY_ARRAY_C_CONTIGUOUS, "a");
  if (!a_arr)
    {
      return NULL;
    }
  const double _Complex *a     = (const double _Complex *)PyArray_DATA (a_arr);
  size_t                 a_len = (size_t)PyArray_SIZE (a_arr);
  PyArrayObject         *b_arr = (PyArrayObject *)jm_array_arg (
      b_obj, NPY_COMPLEX128, NPY_ARRAY_C_CONTIGUOUS, "b");
  if (!b_arr)
    {
      Py_DECREF (a_arr);
      return NULL;
    }
  const double _Complex *b     = (const double _Complex *)PyArray_DATA (b_arr);
  size_t                 b_len = (size_t)PyArray_SIZE (b_arr);
  size_t                 _dim_need = (size_t)(a_len < b_len ? a_len : b_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      PyErr_Format (PyExc_OverflowError,
                    "cmul_cf64: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_COMPLEX128, 0);
  if (!_out)
    {
      Py_DECREF (a_arr);
      Py_DECREF (b_arr);
      return NULL;
    }
  dp_cmul_cf64 (a, a_len, b, b_len,
                (double _Complex *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (a_arr);
  Py_DECREF (b_arr);
  return _out;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef arith_module_methods[] = {
  { "add_q15", (PyCFunction)(void *)_bind_add_q15,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise saturating two's complement add of two Q15 arrays. The "
    "shorter input sets the length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int16]\n"
    "    First input array (int16_t).\n"
    "b : npt.NDArray[np.int16]\n"
    "    Second input array (int16_t).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int16]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import add_q15\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([100, 20000, -20000], dtype=np.int16)\n"
    ">>> b = np.array([50,  20000, -20000], dtype=np.int16)\n"
    ">>> add_q15(a, b).tolist()\n"
    "[150, 32767, -32768]\n" },
  { "sub_q15", (PyCFunction)(void *)_bind_sub_q15,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise saturating two's complement subtract of two Q15 arrays. The "
    "shorter input sets the length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int16]\n"
    "    Minuend array (int16_t).\n"
    "b : npt.NDArray[np.int16]\n"
    "    Subtrahend array (int16_t).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int16]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import sub_q15\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([100,  0, -32768], dtype=np.int16)\n"
    ">>> b = np.array([50,   0,     10], dtype=np.int16)\n"
    ">>> sub_q15(a, b).tolist()\n"
    "[50, 0, -32768]\n" },
  { "mul_q15", (PyCFunction)(void *)_bind_mul_q15,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise Q15 multiply with round-half-up: out[i] = "
    "dp_sat16((a[i]*b[i] + 16384) >> 15). The shorter input sets the length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int16]\n"
    "    First input array (int16_t).\n"
    "b : npt.NDArray[np.int16]\n"
    "    Second input array (int16_t).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int16]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import mul_q15\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([16384, 16384, 32767], dtype=np.int16)\n"
    ">>> b = np.array([16384, -16384, 32767], dtype=np.int16)\n"
    ">>> mul_q15(a, b).tolist()\n"
    "[8192, -8192, 32766]\n" },
  { "dot_q15", (PyCFunction)(void *)_bind_dot_q15,
    METH_VARARGS | METH_KEYWORDS,
    "Inner product of two Q15 arrays. Returns the raw Q30 accumulation as "
    "int64_t. Shift right 15 to get a Q15 scalar.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int16]\n"
    "    First input array (int16_t).\n"
    "b : npt.NDArray[np.int16]\n"
    "    Second input array (int16_t), same length as a.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Raw Q30 accumulation (int64_t).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import dot_q15\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([100, 200, 300], dtype=np.int16)\n"
    ">>> b = np.array([1, 2, 3], dtype=np.int16)\n"
    ">>> dot_q15(a, b)\n"
    "1400\n" },
  { "shl_q15", (PyCFunction)(void *)_bind_shl_q15,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise arithmetic left shift of a Q15 array with saturation. "
    "Equivalent to multiplying by 2^n in fixed-point.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int16]\n"
    "    Input array (int16_t).\n"
    "n : int\n"
    "    Shift count (non-negative integer).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int16]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import shl_q15\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([8192, 16384, 20000], dtype=np.int16)\n"
    ">>> shl_q15(a, 1).tolist()\n"
    "[16384, 32767, 32767]\n" },
  { "shr_q15", (PyCFunction)(void *)_bind_shr_q15,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise arithmetic right shift of a Q15 array with round-half-up. "
    "Equivalent to dividing by 2^n.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int16]\n"
    "    Input array (int16_t).\n"
    "n : int\n"
    "    Shift count (non-negative integer).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int16]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import shr_q15\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([100, 101, 102, -100], dtype=np.int16)\n"
    ">>> shr_q15(a, 2).tolist()\n"
    "[25, 25, 26, -25]\n" },
  { "add_q8", (PyCFunction)(void *)_bind_add_q8, METH_VARARGS | METH_KEYWORDS,
    "Elementwise saturating two's complement add of two Q8 arrays. The "
    "shorter input sets the length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    First input array (int8_t).\n"
    "b : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Second input array (int8_t).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import add_q8\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([50, 100, -100], dtype=np.int8)\n"
    ">>> b = np.array([50,  30,  -50], dtype=np.int8)\n"
    ">>> add_q8(a, b).tolist()\n"
    "[100, 127, -128]\n" },
  { "sub_q8", (PyCFunction)(void *)_bind_sub_q8, METH_VARARGS | METH_KEYWORDS,
    "Elementwise saturating two's complement subtract of two Q8 arrays. The "
    "shorter input sets the length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Minuend array (int8_t).\n"
    "b : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Subtrahend array (int8_t).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import sub_q8\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([50,   0, -128], dtype=np.int8)\n"
    ">>> b = np.array([30,   0,   10], dtype=np.int8)\n"
    ">>> sub_q8(a, b).tolist()\n"
    "[20, 0, -128]\n" },
  { "mul_q8", (PyCFunction)(void *)_bind_mul_q8, METH_VARARGS | METH_KEYWORDS,
    "Elementwise Q8 multiply with round-half-up: out[i] = dp_sat8((a[i]*b[i] "
    "+ 64) >> 7). The shorter input sets the length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    First input array (int8_t).\n"
    "b : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Second input array (int8_t).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import mul_q8\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([64,  64, -64], dtype=np.int8)\n"
    ">>> b = np.array([64, -64,  64], dtype=np.int8)\n"
    ">>> mul_q8(a, b).tolist()\n"
    "[32, -32, -32]\n" },
  { "dot_q8", (PyCFunction)(void *)_bind_dot_q8, METH_VARARGS | METH_KEYWORDS,
    "Inner product of two Q8 arrays. Returns the raw Q14 accumulation as "
    "int32_t.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    First input array (int8_t).\n"
    "b : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Second input array (int8_t), same length as a.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Raw Q14 accumulation (int32_t).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import dot_q8\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([10, 20, 30], dtype=np.int8)\n"
    ">>> b = np.array([1, 2, 3], dtype=np.int8)\n"
    ">>> dot_q8(a, b)\n"
    "140\n" },
  { "shl_q8", (PyCFunction)(void *)_bind_shl_q8, METH_VARARGS | METH_KEYWORDS,
    "Elementwise arithmetic left shift of a Q8 array with saturation.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Input array (int8_t).\n"
    "n : int\n"
    "    Shift count (non-negative integer).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import shl_q8\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([10, 50, 64], dtype=np.int8)\n"
    ">>> shl_q8(a, 1).tolist()\n"
    "[20, 100, 127]\n" },
  { "shr_q8", (PyCFunction)(void *)_bind_shr_q8, METH_VARARGS | METH_KEYWORDS,
    "Elementwise arithmetic right shift of a Q8 array with round-half-up.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Input array (int8_t).\n"
    "n : int\n"
    "    Shift count (non-negative integer).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import shr_q8\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([10, 11, 12, -10], dtype=np.int8)\n"
    ">>> shr_q8(a, 2).tolist()\n"
    "[3, 3, 3, -2]\n" },
  { "shl_i64", (PyCFunction)(void *)_bind_shl_i64,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise logical left shift of an int64_t array. No saturation "
    "(caller ensures no overflow).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int64]\n"
    "    Input array (int64_t).\n"
    "n : int\n"
    "    Shift count (non-negative integer; >= 63 yields 0).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import shl_i64\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([100, 200, -200], dtype=np.int64)\n"
    ">>> shl_i64(a, 3).tolist()\n"
    "[800, 1600, -1600]\n" },
  { "shr_i64", (PyCFunction)(void *)_bind_shr_i64,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise arithmetic right shift of an int64_t array with "
    "round-half-up. Useful for normalising dot_q15 Q30 results back to Q15.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.int64]\n"
    "    Input array (int64_t).\n"
    "n : int\n"
    "    Shift count (non-negative integer; >= 63 is clamped to 63).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import dot_q15, shr_i64\n"
    ">>> import numpy as np\n"
    ">>> raw = dot_q15(\n"
    "...     np.array([16384, 16384], dtype=np.int16),\n"
    "...     np.array([16384, 16384], dtype=np.int16),\n"
    "... )\n"
    ">>> shr_i64(np.array([raw], dtype=np.int64), 15).tolist()\n"
    "[16384]\n" },
  { "cmul_cf32", (PyCFunction)(void *)_bind_cmul_cf32,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise complex multiply, out[i] = a[i] * b[i], bit-identical at any "
    "length, offset or call site.\n"
    "\n"
    "Each element is computed the same way wherever it sits: the real part\n"
    "as fma(-ai, bi, ar * br) and the imaginary part as fma(ar, bi, ai * br)\n"
    "where fused multiply-add is an instruction (aarch64, or x86 built with\n"
    "FMA), and unfused, ar * br - ai * bi and ar * bi + ai * br, where it is\n"
    "not. The file is compiled without -ffast-math (cmul_cf32.c), so the\n"
    "compiler may vectorize the loop but may not change those operations. So\n"
    "splitting an array at any point, or multiplying in place rather than\n"
    "into a new buffer, gives the same bytes in one build: a stream's output\n"
    "does not depend on how it was chunked\n"
    "([#2805](https://github.com/doppler-dsp/doppler/issues/2805)). Each\n"
    "part is within 2 u |a| |b| of the exact product, u the unit roundoff\n"
    "(2^-24 for cf32, 2^-53 for cf64): the bound for either form, and 1.94 u\n"
    "|a| |b| measured over 2^20 samples, a quarter of them near\n"
    "cancellation. A build with fused multiply-add and one without may\n"
    "differ in the last bits; no call within one build does. An inline `a[i]\n"
    "* b[i]` under this tree's -ffast-math promises neither: a compiler may\n"
    "round a vectorised body and its scalar tail differently. The waveform\n"
    "synth's carrier mix multiplies through it.\n"
    "\n"
    "Against the plain `out[i] = a[i] * b[i]` loop under the tree's flags,\n"
    "8192 samples take 1.00x to 1.02x as long, in place or not, cf32 or\n"
    "cf64, on aarch64 with GCC 15.2; `bench_arith_core`'s cmul rows print\n"
    "the ratios.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.complex64]\n"
    "    First input array.\n"
    "b : npt.NDArray[np.complex64]\n"
    "    Second input array.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import cmul_cf32\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([1 + 1j, 2, 1j], dtype=np.complex64)\n"
    ">>> b = np.array([1 - 1j, 1j, 1j], dtype=np.complex64)\n"
    ">>> cmul_cf32(a, b).tolist()\n"
    "[(2+0j), 2j, (-1+0j)]\n" },
  { "cmul_cf64", (PyCFunction)(void *)_bind_cmul_cf64,
    METH_VARARGS | METH_KEYWORDS,
    "Elementwise complex multiply at double precision, out[i] = a[i] * b[i], "
    "bit-identical at any length, offset or call site.\n"
    "\n"
    "The same operations, the same speed and the same rules as\n"
    "dp_cmul_cf32() (cmul_cf64.c): an element's bits do not depend on where\n"
    "it sits or which call made it, in one build.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "a : npt.NDArray[np.complex128]\n"
    "    First input array.\n"
    "b : npt.NDArray[np.complex128]\n"
    "    Second input array.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex128]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "#include <complex.h>\n"
    "#include \"doppler/arith/arith_core.h\"\n"
    "int main(void) {\n"
    "  double _Complex x[3] = { 1 + 1 * I, 2, 1 * I };\n"
    "  double _Complex w[3] = { 1 - 1 * I, 1 * I, 1 * I };\n"
    "  dp_cmul_cf64(x, 3, w, 3, x);   // in place\n"
    "  return !(creal(x[0]) == 2.0 && cimag(x[1]) == 2.0);\n"
    "}\n"
    ">>> from doppler.arith import cmul_cf64\n"
    ">>> import numpy as np\n"
    ">>> a = np.array([1 + 1j, 2, 1j], dtype=np.complex128)\n"
    ">>> b = np.array([1 - 1j, 1j, 1j], dtype=np.complex128)\n"
    ">>> cmul_cf64(a, b).tolist()\n"
    "[(2+0j), 2j, (-1+0j)]\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef arith_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "arith",
  .m_doc
  = "Saturating fixed-point arithmetic: Q15 (1.15, int16) and Q8 (1.7, int8) "
    "add, subtract, multiply, dot product and shifts, and the AccQ15/AccQ8 "
    "running sums.\n"
    "\n"
    "A Q15 value v stands for v / 32768 in [-1, +1); Q8 is the same at 2^-7.\n"
    "Every operation saturates rather than wrapping, as fixed-point hardware\n"
    "does: 0.5 + 0.5 reads 32767, never a negative. Multiplication is the\n"
    "fractional product (a*b) >> 15, so 0.5 x 0.5 = 0.25. The dot products "
    "and\n"
    "the accumulators sum in a 64-bit register, so a long sum cannot "
    "overflow\n"
    "partway.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.arith import AccQ15\n"
    ">>> a = AccQ15()\n"
    ">>> a.step(100); a.step(50)\n"
    ">>> a.get()\n"
    "150\n"
    "\n"
    ">>> import numpy as np\n"
    ">>> from doppler.arith import add_q15, mul_q15, shl_q15\n"
    ">>> a = np.array([16384, 16384, -32768], np.int16)   # 0.5, 0.5, -1.0\n"
    ">>> b = np.array([16384, 32767, 16384], np.int16)    # 0.5, ~1.0, 0.5\n"
    ">>> add_q15(a, b).tolist()\n"
    "[32767, 32767, -16384]\n"
    ">>> mul_q15(a, b).tolist()\n"
    "[8192, 16384, -16384]\n"
    ">>> shl_q15(np.array([16384, -32768], np.int16), 1).tolist()\n"
    "[32767, -32768]\n",
  .m_size    = -1,
  .m_methods = arith_module_methods,
};

PyMODINIT_FUNC
PyInit_arith (void)
{
  import_array ();
  if (PyType_Ready (&AccQ15Type) < 0)
    return NULL;
  if (PyType_Ready (&AccQ8Type) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&arith_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&AccQ15Type);
  if (PyModule_AddObject (m, "AccQ15", (PyObject *)&AccQ15Type) < 0)
    {
      Py_DECREF (&AccQ15Type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&AccQ8Type);
  if (PyModule_AddObject (m, "AccQ8", (PyObject *)&AccQ8Type) < 0)
    {
      Py_DECREF (&AccQ8Type);
      Py_DECREF (m);
      return NULL;
    }
  return m;
}
