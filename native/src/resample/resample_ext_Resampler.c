/* jm:generated resample_ext_Resampler.c */
/*
 * resample_ext_Resampler.c — Resampler type for the resample module.
 *
 * Included by resample_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in resample_ext_Resampler_extra.c.
 * Do NOT compile this file directly — only resample_ext.c is compiled.
 */
/* ======================================================== */
/* ResamplerObject — wraps dp_Resampler_state_t *       */
/* ======================================================== */

#include "doppler/Resampler/Resampler_core.h"

typedef struct
{
  PyObject_HEAD dp_Resampler_state_t *handle;
} ResamplerObject;

static void
ResamplerObj_dealloc (ResamplerObject *self)
{
  if (self->handle)
    dp_Resampler_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
ResamplerObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  ResamplerObject *self = (ResamplerObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
ResamplerObj_init (ResamplerObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "rate", "bank", "dbank", NULL };
  double       rate      = 1.0;
  PyObject    *bank_obj  = NULL;
  PyObject    *dbank_obj = NULL;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dOO", kwlist, &rate,
                                    &bank_obj, &dbank_obj))
    return -1;
  PyArrayObject *bank_arr  = NULL;
  size_t         bank_dim0 = 0;
  size_t         bank_dim1 = 0;
  if (bank_obj && bank_obj != Py_None
      && !(PyArray_Check (bank_obj)
               ? PyArray_SIZE ((PyArrayObject *)bank_obj) == 0
               : (PyList_Check (bank_obj) || PyTuple_Check (bank_obj))
                     && PySequence_Size (bank_obj) == 0))
    {
      bank_arr
          = jm_array_arg (bank_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "bank");
      if (!bank_arr)
        {
          return -1;
        }
      if (PyArray_SIZE (bank_arr) == 0)
        {
          Py_DECREF (bank_arr);
          bank_arr = NULL;
        }
      else
        {
          if (PyArray_NDIM (bank_arr) != 2)
            {
              PyErr_SetString (PyExc_ValueError, "bank must be a 2-D array");
              Py_DECREF (bank_arr);
              return -1;
            }
          bank_dim0 = (size_t)PyArray_DIM (bank_arr, 0);
          bank_dim1 = (size_t)PyArray_DIM (bank_arr, 1);
        }
    }
  PyArrayObject *dbank_arr  = NULL;
  size_t         dbank_dim0 = 0;
  size_t         dbank_dim1 = 0;
  if (dbank_obj && dbank_obj != Py_None
      && !(PyArray_Check (dbank_obj)
               ? PyArray_SIZE ((PyArrayObject *)dbank_obj) == 0
               : (PyList_Check (dbank_obj) || PyTuple_Check (dbank_obj))
                     && PySequence_Size (dbank_obj) == 0))
    {
      dbank_arr = jm_array_arg (dbank_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS,
                                "dbank");
      if (!dbank_arr)
        {
          Py_XDECREF (bank_arr);
          return -1;
        }
      if (PyArray_SIZE (dbank_arr) == 0)
        {
          Py_DECREF (dbank_arr);
          dbank_arr = NULL;
        }
      else
        {
          if (PyArray_NDIM (dbank_arr) != 2)
            {
              PyErr_SetString (PyExc_ValueError, "dbank must be a 2-D array");
              Py_XDECREF (bank_arr);
              Py_DECREF (dbank_arr);
              return -1;
            }
          dbank_dim0 = (size_t)PyArray_DIM (dbank_arr, 0);
          dbank_dim1 = (size_t)PyArray_DIM (dbank_arr, 1);
        }
    }
  self->handle = dp_Resampler_create_banks (
      rate, bank_arr ? (const float *)PyArray_DATA (bank_arr) : NULL,
      bank_dim0, bank_dim1,
      dbank_arr ? (const float *)PyArray_DATA (dbank_arr) : NULL, dbank_dim0,
      dbank_dim1);
  Py_XDECREF (bank_arr);
  Py_XDECREF (dbank_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Resampler: invalid parameter (need rate finite and > "
                       "0; a bank of num_phases a power of two <= 2^32, "
                       "num_taps >= 1; a dbank of the bank's shape)");
      return -1;
    }
  return 0;
}

static PyObject *
ResamplerObj_execute_max_out (ResamplerObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_Resampler_execute_max_out (self->handle, (size_t)x_len));
}

static PyObject *
ResamplerObj_execute (ResamplerObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *x_obj     = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &x_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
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
          Py_DECREF (x_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (x_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
          return NULL;
        }
      size_t _omax = dp_Resampler_execute_max_out (
          self->handle, (size_t)PyArray_SIZE (x_arr));
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
          return NULL;
        }
      size_t n_out = dp_Resampler_execute (
          self->handle, x, x_len, (float _Complex *)PyArray_DATA (out_arr),
          _cap);
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_Resampler_get_consumed (self->handle);
      Py_DECREF (x_arr);
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Resampler.execute: %zu of %zu input samples were not "
              "processed, "
              "because the output was full or memory ran out. This "
              "block's output is lost. Call reset() before you go on. "
              "Unless memory ran out, please report this: it is a fault "
              "in the library, not in your program.",
              _given - _took, _given);
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Resampler.execute: wrote %zu elements into a buffer of %zu",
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
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_Resampler_execute_max_out (self->handle,
                                               (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Resampler.execute: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  size_t n_out  = dp_Resampler_execute (self->handle, x, x_len, _d0, _cap);
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_Resampler_get_consumed (self->handle);
  Py_DECREF (x_arr);
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Resampler.execute: %zu of %zu input samples were not processed, "
          "because the output was full or memory ran out. This "
          "block's output is lost. Call reset() before you go on. "
          "Unless memory ran out, please report this: it is a fault "
          "in the library, not in your program.",
          _given - _took, _given);
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Resampler.execute: wrote %zu elements into a buffer of %zu",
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
ResamplerObj_execute_ctrl (ResamplerObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "ctrl", "out", NULL };
  PyObject    *x_obj     = NULL;
  PyObject    *ctrl_obj  = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO|O", _kwlist, &x_obj,
                                    &ctrl_obj, &out_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  PyArrayObject        *ctrl_arr
      = jm_array_arg (ctrl_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "ctrl");
  if (!ctrl_arr)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  const double *ctrl     = (const double *)PyArray_DATA (ctrl_arr);
  size_t        ctrl_len = (size_t)PyArray_SIZE (ctrl_arr);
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
          Py_DECREF (x_arr);
          Py_DECREF (ctrl_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (x_arr);
          Py_DECREF (ctrl_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ctrl_arr);
          PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
          return NULL;
        }
      size_t _omax = dp_Resampler_execute_ctrl_max_out (
          self->handle, (size_t)PyArray_SIZE (x_arr), ctrl, ctrl_len);
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ctrl_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ctrl_arr);
          PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
          return NULL;
        }
      int64_t _rc = dp_Resampler_execute_ctrl (
          self->handle, x, x_len, ctrl, ctrl_len,
          (float _Complex *)PyArray_DATA (out_arr), _cap);
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_Resampler_get_consumed (self->handle);
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      if (_rc < 0)
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                        "ctrl must be at least as long as x", (long long)_rc);
          return NULL;
        }
      size_t n_out = (size_t)_rc;
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Resampler.execute_ctrl: %zu of %zu input samples were not "
              "processed, "
              "because the output was full or memory ran out. This "
              "block's output is lost. Call reset() before you go on. "
              "Unless memory ran out, please report this: it is a fault "
              "in the library, not in your program.",
              _given - _took, _given);
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "Resampler.execute_ctrl: wrote %zu elements into a "
                        "buffer of %zu",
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
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_Resampler_execute_ctrl_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr), ctrl, ctrl_len);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "Resampler.execute_ctrl: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  int64_t _rc    = dp_Resampler_execute_ctrl (self->handle, x, x_len, ctrl,
                                              ctrl_len, _d0, _cap);
  size_t  _given = (size_t)PyArray_SIZE (x_arr);
  size_t  _took  = dp_Resampler_get_consumed (self->handle);
  Py_DECREF (x_arr);
  Py_DECREF (ctrl_arr);
  if (_rc < 0)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "ctrl must be at least as long as x", (long long)_rc);
      return NULL;
    }
  size_t n_out = (size_t)_rc;
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Resampler.execute_ctrl: %zu of %zu input samples were "
                    "not processed, "
                    "because the output was full or memory ran out. This "
                    "block's output is lost. Call reset() before you go on. "
                    "Unless memory ran out, please report this: it is a fault "
                    "in the library, not in your program.",
                    _given - _took, _given);
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Resampler.execute_ctrl: wrote %zu elements into a buffer of %zu",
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
ResamplerObj_execute_ctrl_max_out (ResamplerObject *self, PyObject *args,
                                   PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "x_len", "ctrl", NULL };
  PyObject          *x_len_obj = NULL;
  unsigned long long x_len_raw = 0ULL;
  PyObject          *ctrl_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &x_len_obj,
                                    &ctrl_obj))
    return NULL;
  if (x_len_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (x_len_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      x_len_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((x_len_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || x_len_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "x_len: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         x_len = (size_t)x_len_raw;
  PyArrayObject *ctrl_arr
      = jm_array_arg (ctrl_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "ctrl");
  if (!ctrl_arr)
    {
      return NULL;
    }
  const double *ctrl     = (const double *)PyArray_DATA (ctrl_arr);
  size_t        ctrl_len = (size_t)PyArray_SIZE (ctrl_arr);
  if (!self->handle)
    {
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  size_t _mo_n = dp_Resampler_execute_ctrl_max_out (self->handle, x_len, ctrl,
                                                    ctrl_len);
  Py_DECREF (ctrl_arr);
  return PyLong_FromSize_t (_mo_n);
}

static PyObject *
ResamplerObj_execute_ctrl_pair (ResamplerObject *self, PyObject *args,
                                PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "ctrl", NULL };
  PyObject    *x_obj     = NULL;
  PyObject    *ctrl_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &x_obj,
                                    &ctrl_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  PyArrayObject        *ctrl_arr
      = jm_array_arg (ctrl_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "ctrl");
  if (!ctrl_arr)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  const double *ctrl     = (const double *)PyArray_DATA (ctrl_arr);
  size_t        ctrl_len = (size_t)PyArray_SIZE (ctrl_arr);
  if (!self->handle)
    {
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_Resampler_execute_ctrl_pair_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr), ctrl, ctrl_len);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "Resampler.execute_ctrl_pair: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  PyObject *arr1  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  PyObject *arr2  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  if (!arr0 || !arr1 || !arr2)
    {
      Py_XDECREF (arr0);
      Py_XDECREF (arr1);
      Py_XDECREF (arr2);
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  float _Complex *_d1 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr1);
  uint32_t       *_d2 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr2);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      Py_DECREF (x_arr);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  int64_t _rc = dp_Resampler_execute_ctrl_pair (self->handle, x, x_len, ctrl,
                                                ctrl_len, _d0, _d1, _d2, _cap);
  size_t  _given = (size_t)PyArray_SIZE (x_arr);
  size_t  _took  = dp_Resampler_get_consumed (self->handle);
  Py_DECREF (x_arr);
  Py_DECREF (ctrl_arr);
  if (_rc < 0)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "ctrl must be at least as long as x", (long long)_rc);
      return NULL;
    }
  size_t n_out = (size_t)_rc;
  if (_took < _given)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      PyErr_Format (PyExc_RuntimeError,
                    "Resampler.execute_ctrl_pair: %zu of %zu input samples "
                    "were not processed, "
                    "because the output was full or memory ran out. This "
                    "block's output is lost. Call reset() before you go on. "
                    "Unless memory ran out, please report this: it is a fault "
                    "in the library, not in your program.",
                    _given - _took, _given);
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      PyErr_Format (PyExc_RuntimeError,
                    "Resampler.execute_ctrl_pair: wrote %zu elements into a "
                    "buffer of %zu",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      PyObject *_exact = PyTuple_Pack (3, arr0, arr1, arr2);
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      return _exact;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      return NULL;
    }
  Py_DECREF (v0);
  PyArray_Dims _rs1 = { &_odim, 1 };
  PyObject *v1 = PyArray_Resize ((PyArrayObject *)arr1, &_rs1, 0, NPY_CORDER);
  if (!v1)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      return NULL;
    }
  Py_DECREF (v1);
  PyArray_Dims _rs2 = { &_odim, 1 };
  PyObject *v2 = PyArray_Resize ((PyArrayObject *)arr2, &_rs2, 0, NPY_CORDER);
  if (!v2)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (arr2);
      return NULL;
    }
  Py_DECREF (v2);
  PyObject *result = PyTuple_Pack (3, arr0, arr1, arr2);
  Py_DECREF (arr0);
  Py_DECREF (arr1);
  Py_DECREF (arr2);
  return result;
}

static PyObject *
ResamplerObj_reset (ResamplerObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  dp_Resampler_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
ResamplerObj_state_bytes (ResamplerObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_Resampler_state_bytes (self->handle));
}

static PyObject *
ResamplerObj_get_state (ResamplerObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  size_t    _n = dp_Resampler_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_Resampler_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
ResamplerObj_set_state (ResamplerObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_Resampler_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_Resampler_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Resampler_getprop_rate (ResamplerObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_Resampler_get_rate (self->handle));
}
static int
Resampler_setprop_rate (ResamplerObject *self, PyObject *value,
                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return -1;
    }
  int _rc = dp_Resampler_set_rate (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Resampler: rate must be finite and > 0", (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Resampler_getprop_ctrl_acc (ResamplerObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_Resampler_get_ctrl_acc (self->handle));
}
static PyObject *
Resampler_getprop_consumed (ResamplerObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_Resampler_get_consumed (self->handle));
}
static PyObject *
Resampler_getprop_num_phases (ResamplerObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_Resampler_get_num_phases (self->handle));
}
static PyObject *
Resampler_getprop_num_taps (ResamplerObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_Resampler_get_num_taps (self->handle));
}
static PyObject *
Resampler_getprop_actual_rate (ResamplerObject *self,
                               void            *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_Resampler_get_actual_rate (self->handle));
}
static PyObject *
Resampler_getprop_delay (ResamplerObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_Resampler_get_delay (self->handle));
}
static PyObject *
Resampler_getprop_execute_delay (ResamplerObject *self,
                                 void            *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Resampler is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_Resampler_get_execute_delay (self->handle));
}

static PyGetSetDef Resampler_getset[] = {
  { "rate", (getter)Resampler_getprop_rate, (setter)Resampler_setprop_rate,
    "Get / set the output-to-input sample rate ratio. The setter\n"
    "recomputes the phase increment immediately. On the same side of 1.0 the\n"
    "delay line and phase accumulator are preserved, so in-stream rate\n"
    "changes are glitch-free. Crossing 1.0 switches the engine between its\n"
    "interpolation and decimation modes (the doctest below goes 0.5 -> 1.5);\n"
    "the mode taking over was never advanced, so the crossing resets the\n"
    "state as reset() does, and the output from there on is what a fresh\n"
    "Resampler at the new rate gives. A rate that is not finite and > 0\n"
    "raises ValueError and leaves the rate as it was.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_Resampler_set_rate`` refuses the value by\n"
    "    returning non-zero. The exception message is ``Resampler: rate must\n"
    "    be finite and > 0``, with the return code appended.\n",
    NULL },
  { "ctrl_acc", (getter)Resampler_getprop_ctrl_acc, NULL,
    "The control accumulator's fractional phase, in [0, 1).\n", NULL },
  { "consumed", (getter)Resampler_getprop_consumed, NULL,
    "Input samples the last execute() or execute_ctrl() took.\n", NULL },
  { "num_phases", (getter)Resampler_getprop_num_phases, NULL,
    "Number of polyphase branches in the filter bank. Always a power of two. "
    "The built-in bank has 4096 phases giving sub-sample timing resolution of "
    "1/4096 of an input sample period.\n",
    NULL },
  { "num_taps", (getter)Resampler_getprop_num_taps, NULL,
    "Taps per polyphase branch. Total prototype filter length is num_phases * "
    "num_taps - 1. The built-in bank uses 19 taps per branch.\n",
    NULL },
  { "actual_rate", (getter)Resampler_getprop_actual_rate, NULL,
    "The output-to-input rate execute() really runs at "
    "(dp_resamp_get_actual_rate()).\n",
    NULL },
  { "delay", (getter)Resampler_getprop_delay, NULL,
    "Group delay of the interpolator, in input samples: the delay of "
    "execute_ctrl() at every rate, and of execute() at rate >= 1.\n",
    NULL },
  { "execute_delay", (getter)Resampler_getprop_execute_delay, NULL,
    "Group delay of execute(), in input samples, on the path its rate runs "
    "(dp_resamp_get_execute_delay()).\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
ResamplerObj_destroy (ResamplerObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_Resampler_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
ResamplerObj_enter (ResamplerObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
ResamplerObj_exit (ResamplerObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_Resampler_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef ResamplerObj_methods[] = {

  { "execute", (PyCFunction)(void *)ResamplerObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, out) -> ndarray\n"
    "\n"
    "Resample a block of CF32 samples at the fixed base rate. Uses the\n"
    "dual-mode polyphase engine: output-driven for rate >= 1\n"
    "(interpolation), input-driven transposed-form for rate < 1\n"
    "(decimation). State carries over between calls, so contiguous blocks\n"
    "produce the same result as one large block.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    CF32 input samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; dp_Resampler_execute_max_out() samples hold the\n"
    "    whole block's output.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    CF32 output array; length is approximately x_len * rate, capped at\n"
    "    max_out. A full out stops the call with input unread, never\n"
    "    dropped: dp_Resampler_get_consumed() (Python: `consumed`) says\n"
    "    where to resume.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Resampler\n"
    ">>> import numpy as np\n"
    ">>> r = Resampler(rate=2.0)\n"
    ">>> y = r.execute(np.zeros(128, dtype=np.complex64))\n"
    ">>> y.shape, y.dtype\n"
    "((256,), dtype('complex64'))\n" },
  { "execute_max_out", (PyCFunction)ResamplerObj_execute_max_out, METH_VARARGS,
    "execute_max_out(x_len) -> int\n"
    "\n"
    "Samples to allocate for one execute() of x_len inputs.\n"
    "\n"
    "With this much room a call takes the whole block. A buffer sized once\n"
    "serves every block up to that length, whatever came before it, until\n"
    "the rate changes.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples of the longest block.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity in samples, at most one more than a block can\n"
    "    write; 0 for an empty block.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Resampler\n"
    ">>> Resampler(rate=2.0).execute_max_out(1000)\n"
    "2000\n" },
  { "execute_ctrl", (PyCFunction)(void *)ResamplerObj_execute_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl(x, ctrl, out) -> ndarray\n"
    "\n"
    "Resample with per-sample additive rate deviations. Effective rate\n"
    "for sample i is base_rate + `ctrl[i]`. Uses a unified double-precision\n"
    "accumulator that handles both interpolation and decimation in a single\n"
    "code path — suitable for Doppler-shift simulation and fractional-sample\n"
    "timing correction. ctrl and x must have the same length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    CF32 input samples.\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    Real float64 array, same length as x; the per-sample rate addend.\n"
    "    Anything numpy can safely widen to float64 is accepted (float32, a\n"
    "    plain list); a complex array is refused rather than truncated.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer of max_out samples;\n"
    "    dp_Resampler_execute_ctrl_max_out() holds the block.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    CF32 output array; length depends on accumulated rate deviations,\n"
    "    capped at max_out. In C, the count written (>= 0), or\n"
    "    DP_ERR_INVALID (negative) when ctrl_len is shorter than x_len:\n"
    "    nothing is written. 0 stays a valid, empty result, so the sign\n"
    "    alone tells a refusal from it (doppler#1869). A full out stops the\n"
    "    call with input unread, never dropped: dp_Resampler_get_consumed()\n"
    "    (Python: `consumed`) says where to resume.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``ctrl must be at least as long as x``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Resampler\n"
    ">>> import numpy as np\n"
    ">>> r = Resampler(rate=1.0)\n"
    ">>> x = np.zeros(64, dtype=np.complex64)\n"
    ">>> ctrl = np.zeros(64)\n"
    ">>> y = r.execute_ctrl(x, ctrl)\n"
    ">>> y.shape, y.dtype\n"
    "((64,), dtype('complex64'))\n" },
  { "execute_ctrl_max_out",
    (PyCFunction)(void *)ResamplerObj_execute_ctrl_max_out,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_max_out(x_len, ctrl) -> int\n"
    "\n"
    "Output samples dp_Resampler_execute_ctrl() needs room for to take\n"
    "this block.\n"
    "\n"
    "Enough, not the count: it is the room for x_len samples that all have\n"
    "the block's largest control. One high control in a block asks for room\n"
    "at that rate for the whole of it, and an output buffer has to be that\n"
    "long. Ask again for each block.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples of the block.\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    The block's rate deviations, one a sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity in samples; 0 for an empty block.\n" },
  { "execute_ctrl_pair", (PyCFunction)(void *)ResamplerObj_execute_ctrl_pair,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_pair(x, ctrl) -> tuple[ndarray, ndarray, ndarray]\n"
    "\n"
    "dp_Resampler_execute_ctrl(), also returning each output's\n"
    "second-bank value and the arm both were read at\n"
    "(dp_resamp_execute_ctrl_pair()).\n"
    "\n"
    "The output is dp_Resampler_execute_ctrl()'s from the same state and\n"
    "input, to a T-tap dot product's rounding (T * FLT_EPSILON * the arm's\n"
    "sum of |taps| * max |x|): both run one body, but -O3 with fast math\n"
    "reassociates each inlined copy's reduction in its own order (measured\n"
    "at 1 float32 ULP). Beside it, the second bank's value at the same arm\n"
    "over the same delay line (0 with no second bank), and the arm's index.\n"
    "What the derivative-bank timing detector reads\n"
    "(docs/design/ratesync-timing.md §9.1).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input CF32 samples.\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    Rate deviations, parallel to x.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "tuple[NDArray[np.complex64], NDArray[np.complex64], NDArray[np.uint32]]\n"
    "    The count written, or DP_ERR_INVALID (negative) when ctrl_len is\n"
    "    shorter than x_len, as dp_Resampler_execute_ctrl().\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``ctrl must be at least as long as x``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Resampler\n"
    ">>> import numpy as np\n"
    ">>> r = Resampler(rate=1.0)\n"
    ">>> y, dy, arm = r.execute_ctrl_pair(np.ones(64, np.complex64),\n"
    "...                                  np.zeros(64))\n"
    ">>> y.shape == dy.shape == arm.shape, float(abs(dy).max())\n"
    "(True, 0.0)\n" },
  { "reset", (PyCFunction)ResamplerObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Zero the delay line and phase accumulator. Rate and polyphase bank\n"
    "are preserved so the resampler can be resumed at the same ratio.\n"
    "Zeroing state eliminates transient artefacts when starting a new signal\n"
    "burst. The control accumulator read by dp_Resampler_get_ctrl_acc()\n"
    "returns to 0.0 as well.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Resampler\n"
    ">>> import numpy as np\n"
    ">>> r = Resampler(rate=2.0)\n"
    ">>> _ = r.execute(np.ones(64, dtype=np.complex64))\n"
    ">>> r.reset()\n"
    ">>> r.rate\n"
    "2.0\n" },
  { "state_bytes", (PyCFunction)ResamplerObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Resampler has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)ResamplerObj_get_state, METH_NOARGS,
    "Serialize this object's mutable state to bytes.\n"
    "\n"
    "Captures the state that evolves as the object runs, including any value\n"
    "a setter changed after construction, so a blob taken now and restored\n"
    "later resumes from this point. Construction parameters are not\n"
    "restored: restore into an object built the same way. A core may check\n"
    "some of them and refuse a blob built differently.\n"
    "\n"
    "The blob is opaque and always `state_bytes()` long. Its layout is an\n"
    "implementation detail of the C core and is not a stable format across\n"
    "builds.\n"
    "\n"
    "Raises ``RuntimeError`` if the Resampler has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)ResamplerObj_set_state, METH_O,
    "Restore mutable state from a `get_state()` blob.\n"
    "\n"
    "Overwrites the live state in place, including any value a setter\n"
    "changed after construction. Construction parameters are not restored:\n"
    "restore into an object built the same way. Length is validated against\n"
    "`state_bytes()` before the blob is handed to the C core, which may\n"
    "reject it too: a core may check some construction parameters and refuse\n"
    "a blob built differently.\n"
    "\n"
    "Raises ``TypeError`` if *blob* is not bytes, ``ValueError`` if its\n"
    "length differs from `state_bytes()` or the core rejects it, and\n"
    "``RuntimeError`` if the Resampler has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)ResamplerObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)ResamplerObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Resampler be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Resampler\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)ResamplerObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Resampler.\n"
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

static PyTypeObject ResamplerObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.resample.Resampler",
  .tp_basicsize                           = sizeof (ResamplerObject),
  .tp_dealloc                             = (destructor)ResamplerObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a Resampler over an optional bank and an optional second bank:\n"
    "the constructor Python's `Resampler(rate, bank, dbank)` calls, each "
    "absent\n"
    "array arriving as NULL. Without a bank it reads the built-in Kaiser "
    "one,\n"
    "which is computed once, by the first Resampler built that way, and "
    "shared\n"
    "by every later one in the same program, shared library or Python "
    "extension\n"
    "module: creating another designs no filter, and the first may come from\n"
    "several threads at once. A bank passed in is copied, so changing the "
    "array\n"
    "afterwards changes nothing.\n"
    "\n"
    "bank NULL is dp_Resampler_create()'s bank; otherwise it is\n"
    "dp_Resampler_create_custom()'s copy. dbank, when given, is attached as "
    "the\n"
    "second bank (dp_resamp_set_dbank()), read beside the first at the same "
    "arm\n"
    "by dp_Resampler_execute_ctrl_pair(), so its shape must be the bank's: "
    "the\n"
    "built-in one's (4096 x 19) when bank is NULL.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rate : float, default 1.0\n"
    "    As dp_Resampler_create().\n"
    "bank : NDArray[np.float32], default None\n"
    "    Optional polyphase bank: a 2-D float32 array of shape (num_phases,\n"
    "    num_taps), num_phases a power of two. Omit for the built-in 4096x19\n"
    "    Kaiser bank.\n"
    "dbank : NDArray[np.float32], default None\n"
    "    Optional second bank, of the bank's shape (the built-in bank's "
    "4096x19\n"
    "    when bank is omitted): read beside it at the same arm by\n"
    "    execute_ctrl_pair(). The derivative-bank timing detector's "
    "derivative\n"
    "    arm (docs/design/ratesync-timing.md section 9.1).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Resampler: "
    "invalid\n"
    "    parameter (need rate finite and > 0; a bank of num_phases a power "
    "of\n"
    "    two <= 2^32, num_taps >= 1; a dbank of the bank's shape)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Resampler\n"
    ">>> import numpy as np\n"
    ">>> b = np.ones((4, 3), np.float32)\n"
    ">>> Resampler(rate=1.0, bank=b, dbank=2 * b).num_phases\n"
    "4\n",
  .tp_methods = ResamplerObj_methods,
  .tp_getset  = Resampler_getset,
  .tp_new     = ResamplerObj_new,
  .tp_init    = (initproc)ResamplerObj_init,
};
