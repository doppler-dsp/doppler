/* jm:generated spectral_ext_fft2d.c */
/*
 * spectral_ext_fft2d.c — FFT2D type for the spectral module.
 *
 * Included by spectral_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in spectral_ext_fft2d_extra.c.
 * Do NOT compile this file directly — only spectral_ext.c is compiled.
 */
/* ======================================================== */
/* FFT2DObject — wraps dp_fft2d_state_t *       */
/* ======================================================== */

#include "doppler/fft2d/fft2d_core.h"

typedef struct
{
  PyObject_HEAD dp_fft2d_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} FFT2DObject;

static void
FFT2DObj_dealloc (FFT2DObject *self)
{
  if (self->handle)
    dp_fft2d_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
FFT2DObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  FFT2DObject *self = (FFT2DObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
FFT2DObj_init (FFT2DObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[] = { "ny", "nx", "sign", "nthreads", NULL };
  PyObject          *ny_obj   = NULL;
  unsigned long long ny_raw   = 64;
  PyObject          *nx_obj   = NULL;
  unsigned long long nx_raw   = 64;
  int                sign     = -1;
  int                nthreads = 1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OOii", kwlist, &ny_obj,
                                    &nx_obj, &sign, &nthreads))
    return -1;
  if (ny_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (ny_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      ny_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((ny_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || ny_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "ny: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t ny = (size_t)ny_raw;
  if (nx_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (nx_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      nx_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((nx_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || nx_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "nx: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t nx    = (size_t)nx_raw;
  self->handle = dp_fft2d_create (ny, nx, sign, nthreads);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "FFT2D: ny and nx must each be at least 1, and ny * "
                       "nx small enough to fit in memory");
      return -1;
    }
  return 0;
}

static PyObject *
FFT2DObj_reset (FFT2DObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  dp_fft2d_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
FFT2DObj_execute_cf64_max_out (FFT2DObject *self,
                               PyObject    *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_fft2d_execute_cf64_max_out (self->handle));
}

static PyObject *
FFT2DObj_execute_cf64 (FFT2DObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_COMPLEX128, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX128
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX128,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      size_t _omax    = dp_fft2d_execute_cf64_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      const double _Complex *_ng0
          = (const double _Complex *)PyArray_DATA (in_arr);
      double _Complex *_ng1 = (double _Complex *)PyArray_DATA (out_arr);
      size_t           n_out;
      void            *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_fft2d_execute_cf64 (_jm_h, _ng0, (size_t)n, _ng1, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      Py_DECREF (in_arr);
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_ValueError,
                           "input length is not ny*nx; the plan takes "
                           "exactly one frame");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "FFT2D.execute_cf64: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX128,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_fft2d_execute_cf64_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "FFT2D.execute_cf64: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX128);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  double _Complex *_d0
      = (double _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const double _Complex *_ng0 = (const double _Complex *)PyArray_DATA (in_arr);
  size_t                 n_out;
  void                  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_fft2d_execute_cf64 (_jm_h, _ng0, (size_t)n, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_ValueError,
                       "input length is not ny*nx; the plan takes exactly "
                       "one frame");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FFT2D.execute_cf64: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
FFT2DObj_execute_cf32_max_out (FFT2DObject *self,
                               PyObject    *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_fft2d_execute_cf32_max_out (self->handle));
}

static PyObject *
FFT2DObj_execute_cf32 (FFT2DObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX64
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      size_t _omax    = dp_fft2d_execute_cf32_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      const float _Complex *_ng0
          = (const float _Complex *)PyArray_DATA (in_arr);
      float _Complex *_ng1 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_fft2d_execute_cf32 (_jm_h, _ng0, (size_t)n, _ng1, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      Py_DECREF (in_arr);
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_ValueError,
                           "input length is not ny*nx; the plan takes "
                           "exactly one frame");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "FFT2D.execute_cf32: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX64,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_fft2d_execute_cf32_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "FFT2D.execute_cf32: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float _Complex *_ng0 = (const float _Complex *)PyArray_DATA (in_arr);
  size_t                n_out;
  void                 *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_fft2d_execute_cf32 (_jm_h, _ng0, (size_t)n, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_ValueError,
                       "input length is not ny*nx; the plan takes exactly "
                       "one frame");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FFT2D.execute_cf32: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
FFT2DObj_execute_inplace_cf64_max_out (FFT2DObject *self,
                                       PyObject    *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_fft2d_execute_inplace_cf64_max_out (self->handle));
}

static PyObject *
FFT2DObj_execute_inplace_cf64 (FFT2DObject *self, PyObject *args,
                               PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_COMPLEX128, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX128
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX128,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      size_t _omax    = dp_fft2d_execute_inplace_cf64_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      const double _Complex *_ng0
          = (const double _Complex *)PyArray_DATA (in_arr);
      double _Complex *_ng1 = (double _Complex *)PyArray_DATA (out_arr);
      size_t           n_out;
      void            *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_fft2d_execute_inplace_cf64 (_jm_h, _ng0, (size_t)n, _ng1,
                                               _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      Py_DECREF (in_arr);
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_ValueError,
                           "input length is not ny*nx; the plan takes "
                           "exactly one frame");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "FFT2D.execute_inplace_cf64: wrote %zu elements into "
                        "a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX128,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_fft2d_execute_inplace_cf64_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "FFT2D.execute_inplace_cf64: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX128);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  double _Complex *_d0
      = (double _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const double _Complex *_ng0 = (const double _Complex *)PyArray_DATA (in_arr);
  size_t                 n_out;
  void                  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_fft2d_execute_inplace_cf64 (_jm_h, _ng0, (size_t)n, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_ValueError,
                       "input length is not ny*nx; the plan takes exactly "
                       "one frame");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "FFT2D.execute_inplace_cf64: wrote %zu elements into a "
                    "buffer of %zu",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
FFT2DObj_execute_inplace_cf32_max_out (FFT2DObject *self,
                                       PyObject    *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_fft2d_execute_inplace_cf32_max_out (self->handle));
}

static PyObject *
FFT2DObj_execute_inplace_cf32 (FFT2DObject *self, PyObject *args,
                               PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX64
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      size_t _omax    = dp_fft2d_execute_inplace_cf32_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      const float _Complex *_ng0
          = (const float _Complex *)PyArray_DATA (in_arr);
      float _Complex *_ng1 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_fft2d_execute_inplace_cf32 (_jm_h, _ng0, (size_t)n, _ng1,
                                               _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      Py_DECREF (in_arr);
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_ValueError,
                           "input length is not ny*nx; the plan takes "
                           "exactly one frame");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "FFT2D.execute_inplace_cf32: wrote %zu elements into "
                        "a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX64,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_fft2d_execute_inplace_cf32_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "FFT2D.execute_inplace_cf32: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float _Complex *_ng0 = (const float _Complex *)PyArray_DATA (in_arr);
  size_t                n_out;
  void                 *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_fft2d_execute_inplace_cf32 (_jm_h, _ng0, (size_t)n, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_ValueError,
                       "input length is not ny*nx; the plan takes exactly "
                       "one frame");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "FFT2D.execute_inplace_cf32: wrote %zu elements into a "
                    "buffer of %zu",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}
static PyObject *
FFT2D_getprop_ny (FFT2DObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->ny);
}
static PyObject *
FFT2D_getprop_nx (FFT2DObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->nx);
}
static PyObject *
FFT2D_getprop_sign (FFT2DObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)self->handle->sign);
}
static PyObject *
FFT2D_getprop_threads (FFT2DObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FFT2D is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)self->handle->threads);
}

static PyGetSetDef FFT2D_getset[]
    = { { "ny", (getter)FFT2D_getprop_ny, NULL, "Row count.\n", NULL },
        { "nx", (getter)FFT2D_getprop_nx, NULL, "Column count.\n", NULL },
        { "sign", (getter)FFT2D_getprop_sign, NULL,
          "-1 forward, +1 inverse.\n", NULL },
        { "threads", (getter)FFT2D_getprop_threads, NULL,
          "Workers each pass can split across, the calling thread included: "
          "nthreads as granted to the smaller of the two 1-D engines. Fewer "
          "than asked only when a worker's plans could not be built.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
FFT2DObj_destroy (FFT2DObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      void *_jm_st = self->handle;
      self->handle = NULL;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->handle = _jm_st;
          return NULL;
        }
      dp_fft2d_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
FFT2DObj_enter (FFT2DObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
FFT2DObj_exit (FFT2DObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      void *_jm_st = self->handle;
      self->handle = NULL;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->handle = _jm_st;
          return NULL;
        }
      dp_fft2d_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef FFT2DObj_methods[] = {
  { "reset", (PyCFunction)FFT2DObj_reset, METH_NOARGS,
    "No-op reset (plans are immutable after creation).\n" },

  { "execute_cf64", (PyCFunction)(void *)FFT2DObj_execute_cf64,
    METH_VARARGS | METH_KEYWORDS,
    "execute_cf64(x, out) -> ndarray\n"
    "\n"
    "Compute an out-of-place 2-D DFT on a double-precision complex grid.\n"
    "in is a flat row-major CF64 array of length ny*nx. The output is\n"
    "written to the caller-supplied out buffer (also ny*nx); the two must\n"
    "not alias. The transform is unnormalised.\n"
    "\n"
    "Accuracy, not bits: each bin is within (B(nx) + B(ny)) u sum |x| of the\n"
    "exact 2-D DFT, the sum over the whole grid, u the unit roundoff (2^-24\n"
    "for CF32, 2^-53 for CF64) and B the 1-D bound\n"
    "dp_fft_execute_many_cf32() states. The rows leave each bin within B(nx)\n"
    "u of its row's sum; the columns add B(ny) u of their input's sum and\n"
    "carry the row errors through a DFT, whose output is at most the sum of\n"
    "its input (docs/design/fft-many-simd.md, first order like B). Underflow\n"
    "adds at most (B(nx) + B(ny)) 2 nx ny m, m the smallest normal number,\n"
    "as it does there. B(1024) + B(1024) = 112; 90 x 2046 gives 98 + 64 =\n"
    "162. The last bits differ from releases before the separable form, and\n"
    "between platforms.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex128]\n"
    "    Flat row-major CF64 input, length ny*nx.\n"
    "out : npt.NDArray[np.complex128] | None\n"
    "    Flat row-major CF64 output, length >= ny*nx (caller-allocated).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex128]\n"
    "    min(ny*nx, max_out) samples. If n_in is not the required length the\n"
    "    call is REFUSED with nothing read, written or counted: SIZE_MAX in\n"
    "    C, ValueError in Python (#1925).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``input length is not ny*nx; the\n"
    "    plan takes exactly one frame``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import FFT2D\n"
    ">>> import numpy as np\n"
    ">>> fft2d = FFT2D(ny=4, nx=4, sign=-1)\n"
    ">>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0\n"
    ">>> out = fft2d.execute_cf64(x)\n"
    ">>> out.shape, out.dtype\n"
    "((16,), dtype('complex128'))\n"
    ">>> bool(np.allclose(out, 1.0))\n"
    "True\n" },
  { "execute_cf64_max_out", (PyCFunction)FFT2DObj_execute_cf64_max_out,
    METH_NOARGS,
    "execute_cf64_max_out() -> int\n"
    "\n"
    "Output capacity dp_fft2d_execute_cf64() needs.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    ny * nx samples.\n" },
  { "execute_cf32", (PyCFunction)(void *)FFT2DObj_execute_cf32,
    METH_VARARGS | METH_KEYWORDS,
    "execute_cf32(x, out) -> ndarray\n"
    "\n"
    "Compute an out-of-place 2-D DFT on a single-precision complex grid.\n"
    "Single-precision variant of dp_fft2d_execute_cf64(). Accepts and\n"
    "returns flat row-major CF32 arrays of length ny*nx. Output is\n"
    "unnormalised; in and out must not alias.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Flat row-major CF32 input, length ny*nx.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Flat row-major CF32 output, length >= ny*nx (caller-allocated).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    min(ny*nx, max_out) samples. If n_in is not the required length the\n"
    "    call is REFUSED with nothing read, written or counted: SIZE_MAX in\n"
    "    C, ValueError in Python (#1925).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``input length is not ny*nx; the\n"
    "    plan takes exactly one frame``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import FFT2D\n"
    ">>> import numpy as np\n"
    ">>> fft2d = FFT2D(ny=4, nx=4, sign=-1)\n"
    ">>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0\n"
    ">>> out = fft2d.execute_cf32(x)\n"
    ">>> out.shape, out.dtype\n"
    "((16,), dtype('complex64'))\n"
    ">>> bool(np.allclose(out, 1.0))\n"
    "True\n" },
  { "execute_cf32_max_out", (PyCFunction)FFT2DObj_execute_cf32_max_out,
    METH_NOARGS,
    "execute_cf32_max_out() -> int\n"
    "\n"
    "Output capacity dp_fft2d_execute_cf32() needs.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    ny * nx samples.\n" },
  { "execute_inplace_cf64", (PyCFunction)(void *)FFT2DObj_execute_inplace_cf64,
    METH_VARARGS | METH_KEYWORDS,
    "execute_inplace_cf64(x, out) -> ndarray\n"
    "\n"
    "2-D DFT of in into out (CF64). out receives the 2-D DFT of the ny*nx\n"
    "CF64 samples of in, which is left unmodified: the same result as\n"
    "dp_fft2d_execute_cf64(), kept for callers written against the\n"
    "copy-then-transform form. Useful when the caller owns out and wants to\n"
    "preserve in.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex128]\n"
    "    Source, ny*nx CF64 flat row-major; not modified.\n"
    "out : npt.NDArray[np.complex128] | None\n"
    "    Destination, length >= ny*nx; must not alias in.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex128]\n"
    "    min(ny*nx, max_out) samples. If n_in is not the required length the\n"
    "    call is REFUSED with nothing read, written or counted: SIZE_MAX in\n"
    "    C, ValueError in Python (#1925).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``input length is not ny*nx; the\n"
    "    plan takes exactly one frame``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import FFT2D\n"
    ">>> import numpy as np\n"
    ">>> fft2d = FFT2D(ny=4, nx=4, sign=-1)\n"
    ">>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0\n"
    ">>> out = fft2d.execute_inplace_cf64(x)\n"
    ">>> bool(np.allclose(out, 1.0))\n"
    "True\n" },
  { "execute_inplace_cf64_max_out",
    (PyCFunction)FFT2DObj_execute_inplace_cf64_max_out, METH_NOARGS,
    "execute_inplace_cf64_max_out() -> int\n"
    "\n"
    "Output capacity dp_fft2d_execute_inplace_cf64() needs.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    ny * nx samples.\n" },
  { "execute_inplace_cf32", (PyCFunction)(void *)FFT2DObj_execute_inplace_cf32,
    METH_VARARGS | METH_KEYWORDS,
    "execute_inplace_cf32(x, out) -> ndarray\n"
    "\n"
    "2-D DFT of in into out (CF32). Single-precision variant of\n"
    "dp_fft2d_execute_inplace_cf64(): out receives the same result as\n"
    "dp_fft2d_execute_cf32().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Source, ny*nx CF32 flat row-major; not modified.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Destination, length >= ny*nx; must not alias in.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    min(ny*nx, max_out) samples. If n_in is not the required length the\n"
    "    call is REFUSED with nothing read, written or counted: SIZE_MAX in\n"
    "    C, ValueError in Python (#1925).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``input length is not ny*nx; the\n"
    "    plan takes exactly one frame``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import FFT2D\n"
    ">>> import numpy as np\n"
    ">>> fft2d = FFT2D(ny=4, nx=4, sign=-1)\n"
    ">>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0\n"
    ">>> out = fft2d.execute_inplace_cf32(x)\n"
    ">>> bool(np.allclose(out, 1.0))\n"
    "True\n" },
  { "execute_inplace_cf32_max_out",
    (PyCFunction)FFT2DObj_execute_inplace_cf32_max_out, METH_NOARGS,
    "execute_inplace_cf32_max_out() -> int\n"
    "\n"
    "Output capacity dp_fft2d_execute_inplace_cf32() needs.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    ny * nx samples.\n" },
  { "destroy", (PyCFunction)FFT2DObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)FFT2DObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a FFT2D be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "FFT2D\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)FFT2DObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the FFT2D.\n"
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

static PyTypeObject FFT2DObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.spectral.FFT2D",
  .tp_basicsize                           = sizeof (FFT2DObject),
  .tp_dealloc                             = (destructor)FFT2DObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Allocate a reusable 2-D FFT engine for a fixed ny×nx grid. A length-nx\n"
    "and a length-ny 1-D engine (dp_fft_create()) are built at construction\n"
    "time; the grid between their passes is allocated by the first execute. "
    "All\n"
    "execute calls accept and return flat row-major arrays of length ny*nx; "
    "the\n"
    "Python layer may reshape them with .reshape(ny, nx).\n"
    "\n"
    "nthreads workers split each pass: the ny rows, then the nx columns, "
    "whole\n"
    "rows or columns each, so the output is byte-identical for every "
    "nthreads\n"
    "(dp_fft_create() states the rule). A pass of 8 or more rows (or columns) "
    "is\n"
    "split whatever its size, and one of fewer runs on the caller, so a "
    "small\n"
    "grid can be slower with workers than with one; docs/guide/threads.md "
    "has\n"
    "the measured sizes.\n"
    "\n"
    "Threads: the execute calls release the Python GIL, so independent "
    "instances\n"
    "run in parallel from Python threads. Each instance brings its own "
    "nthreads\n"
    "workers per pass, so N instances called at once run up to N * nthreads\n"
    "threads. One instance is NOT safe to share between threads: two "
    "concurrent\n"
    "calls on it race on its plans, scratch and workers. Use one instance "
    "per\n"
    "thread (just-makeit#3073 tracks refusing a concurrent call instead).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ny : int, default 64\n"
    "    Number of rows (outer dimension).\n"
    "nx : int, default 64\n"
    "    Number of columns (inner dimension).\n"
    "sign : int, default -1\n"
    "    -1 for the forward DFT, +1 for the inverse DFT.\n"
    "nthreads : int, default 1\n"
    "    Workers per pass, the caller included: 1 (the default) is serial, <= "
    "0\n"
    "    every usable processor. A worker whose plans cannot be built is\n"
    "    dropped, never a failed create; threads says how many there are.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``FFT2D: ny and nx "
    "must\n"
    "    each be at least 1, and ny * nx small enough to fit in memory``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import FFT2D\n"
    ">>> import numpy as np\n"
    ">>> fft2d = FFT2D(ny=4, nx=4, sign=-1, nthreads=1)\n"
    ">>> fft2d.ny, fft2d.nx, fft2d.sign, fft2d.threads\n"
    "(4, 4, -1, 1)\n"
    ">>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0\n"
    ">>> out = fft2d.execute_cf32(x)\n"
    ">>> out.shape, out.dtype\n"
    "((16,), dtype('complex64'))\n"
    ">>> bool(np.allclose(out, 1.0))\n"
    "True\n",
  .tp_methods = FFT2DObj_methods,
  .tp_getset  = FFT2D_getset,
  .tp_new     = FFT2DObj_new,
  .tp_init    = (initproc)FFT2DObj_init,
};
