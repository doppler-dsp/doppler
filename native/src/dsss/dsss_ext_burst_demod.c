/* jm:generated dsss_ext_burst_demod.c */
/*
 * dsss_ext_burst_demod.c — BurstDemod type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_burst_demod_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* BurstDemodObject — wraps dp_burst_demod_state_t *       */
/* ======================================================== */

#include "doppler/burst_demod/burst_demod_core.h"

typedef struct
{
  PyObject_HEAD dp_burst_demod_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_frame_owner;
} BurstDemodObject;

static void
BurstDemodObj_dealloc (BurstDemodObject *self)
{
  if (self->handle)
    dp_burst_demod_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_frame_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
BurstDemodObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  BurstDemodObject *self = (BurstDemodObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
BurstDemodObj_init (BurstDemodObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "data_code",  "frame",    "spc",          "chip_rate",
          "carrier_hz", "max_rate", "est_segments", NULL };
  PyObject          *data_code_obj    = NULL;
  PyObject          *frame_obj        = NULL;
  PyObject          *spc_obj          = NULL;
  unsigned long long spc_raw          = 4;
  double             chip_rate        = 1.0e6;
  double             carrier_hz       = 0.0;
  double             max_rate         = 0.0;
  PyObject          *est_segments_obj = NULL;
  unsigned long long est_segments_raw = 10;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "OO|OdddO", kwlist, &data_code_obj, &frame_obj, &spc_obj,
          &chip_rate, &carrier_hz, &max_rate, &est_segments_obj))
    return -1;
  const dp_wfm_frame_desc_t *frame = NULL;
  if (frame_obj == Py_None || frame_obj == NULL)
    {
      PyErr_SetString (PyExc_TypeError,
                       "frame is required and cannot be None;"
                       " pass the doppler.wfm.frame_desc capsule or an object"
                       " exposing it as ._capsule");
      return -1;
    }
  PyObject *frame_cap = frame_obj;
  Py_INCREF (frame_cap);
  if (!PyCapsule_CheckExact (frame_cap))
    {
      Py_DECREF (frame_cap);
      frame_cap = PyObject_GetAttrString (frame_obj, "_capsule");
      if (!frame_cap)
        {
          if (!PyErr_ExceptionMatches (PyExc_AttributeError))
            return -1;
          PyErr_Clear ();
          PyErr_Format (PyExc_TypeError,
                        "frame must be the doppler.wfm.frame_desc capsule"
                        " or an object exposing it as ._capsule,"
                        " not %s",
                        Py_TYPE (frame_obj)->tp_name);
          return -1;
        }
    }
  frame = (const dp_wfm_frame_desc_t *)PyCapsule_GetPointer (
      frame_cap, "doppler.wfm.frame_desc");
  Py_DECREF (frame_cap);
  if (!frame)
    return -1;
  Py_INCREF (frame_obj);
  Py_XSETREF (self->_frame_owner, frame_obj);
  if (spc_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (spc_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      spc_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((spc_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || spc_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "spc: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t spc = (size_t)spc_raw;
  if (est_segments_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (est_segments_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      est_segments_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((est_segments_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || est_segments_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "est_segments: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t         est_segments  = (size_t)est_segments_raw;
  PyArrayObject *data_code_arr = jm_array_arg_hint (
      data_code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "data_code",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!data_code_arr)
    {
      return -1;
    }
  size_t data_code_len = (size_t)PyArray_SIZE (data_code_arr);
  self->handle         = dp_burst_demod_create_frame (
      (const uint8_t *)PyArray_DATA (data_code_arr), data_code_len, frame, spc,
      chip_rate, carrier_hz, max_rate, est_segments);
  Py_DECREF (data_code_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "BurstDemod: invalid parameter (need a non-empty "
                       "data_code, spc >= 1, chip_rate > 0, max_rate >= 0, "
                       "est_segments >= 1) or a frame description whose "
                       "first field is not known bits (empty, derived by a "
                       "stage, a data field, covered by a stage, or named "
                       "\"preamble\"), or whose stages emit a new stream (a "
                       "convolutional code)");
      return -1;
    }
  return 0;
}

static PyObject *
BurstDemodObj_reset (BurstDemodObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  dp_burst_demod_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
BurstDemodObj_set_preamble (BurstDemodObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "acq_code", "reps", NULL };
  PyObject          *acq_code_obj = NULL;
  PyObject          *reps_obj     = NULL;
  unsigned long long reps_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &acq_code_obj,
                                    &reps_obj))
    return NULL;
  if (reps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (reps_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      reps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((reps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || reps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "reps: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         reps         = (size_t)reps_raw;
  PyArrayObject *acq_code_arr = jm_array_arg_hint (
      acq_code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "acq_code",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!acq_code_arr)
    {
      return NULL;
    }
  const uint8_t *acq_code     = (const uint8_t *)PyArray_DATA (acq_code_arr);
  size_t         acq_code_len = (size_t)PyArray_SIZE (acq_code_arr);
  if (!self->handle)
    {
      Py_DECREF (acq_code_arr);
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  dp_burst_demod_set_preamble (self->handle, acq_code, acq_code_len, reps);
  Py_DECREF (acq_code_arr);
  Py_RETURN_NONE;
}

static PyObject *
BurstDemodObj_llrs_max_out (BurstDemodObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_burst_demod_llrs_max_out (self->handle, (size_t)n));
}

static PyObject *
BurstDemodObj_llrs (BurstDemodObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_FLOAT
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_FLOAT,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
          return NULL;
        }
      size_t _omax    = dp_burst_demod_llrs_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
          return NULL;
        }
      size_t n_out = dp_burst_demod_llrs (
          self->handle, (size_t)n, (float *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "BurstDemod.llrs: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_FLOAT,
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_burst_demod_llrs_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "BurstDemod.llrs: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_FLOAT);
  if (!arr0)
    {
      return NULL;
    }
  float *_d0 = (float *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  size_t n_out = dp_burst_demod_llrs (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "BurstDemod.llrs: wrote %zu elements into a buffer of %zu",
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
BurstDemodObj_symbols_max_out (BurstDemodObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_burst_demod_symbols_max_out (self->handle, (size_t)n));
}

static PyObject *
BurstDemodObj_symbols (BurstDemodObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
          return NULL;
        }
      size_t _omax = dp_burst_demod_symbols_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
          return NULL;
        }
      size_t n_out = dp_burst_demod_symbols (
          self->handle, (size_t)n, (float _Complex *)PyArray_DATA (out_arr),
          _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "BurstDemod.symbols: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_burst_demod_symbols_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "BurstDemod.symbols: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  size_t n_out = dp_burst_demod_symbols (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "BurstDemod.symbols: wrote %zu elements into a buffer of %zu",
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
BurstDemodObj_set_prior (BurstDemodObject *self, PyObject *args,
                         PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "f0_coarse", "start", NULL };
  double             f0_coarse = 0.0;
  PyObject          *start_obj = NULL;
  unsigned long long start_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dO", _kwlist, &f0_coarse,
                                    &start_obj))
    return NULL;
  if (start_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (start_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      start_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((start_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || start_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "start: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t start = (size_t)start_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  dp_burst_demod_set_prior (self->handle, f0_coarse, start);
  Py_RETURN_NONE;
}

static PyObject *
BurstDemodObj_demod_max_out (BurstDemodObject *self,
                             PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_burst_demod_demod_max_out (self->handle));
}

static PyObject *
BurstDemodObj_demod (BurstDemodObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT8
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
          = jm_array_arg (out_obj, NPY_UINT8,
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
          PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
          return NULL;
        }
      size_t _omax    = dp_burst_demod_demod_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)PyArray_SIZE (x_arr)
                            ? _omax
                            : ((size_t)PyArray_SIZE (x_arr));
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
          PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      uint8_t *_ng0 = (uint8_t *)PyArray_DATA (out_arr);
      size_t   n_out;
      void    *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_burst_demod_demod (_jm_h, x, x_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "BurstDemod.demod: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT8,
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_burst_demod_demod_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "BurstDemod.demod: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_burst_demod_demod (_jm_h, x, x_len, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "BurstDemod.demod: wrote %zu elements into a buffer of %zu",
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
BurstDemod_getprop_frame_offset (BurstDemodObject *self,
                                 void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->frame_offset);
}
static PyObject *
BurstDemod_getprop_n_symbols (BurstDemodObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->n_symbols);
}
static PyObject *
BurstDemod_getprop_est_freq_hz (BurstDemodObject *self,
                                void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->est_freq_hz);
}
static PyObject *
BurstDemod_getprop_est_rate_hz (BurstDemodObject *self,
                                void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->est_rate_hz);
}
static PyObject *
BurstDemod_getprop_est_cn0_dbhz (BurstDemodObject *self,
                                 void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->est_cn0_dbhz);
}
static PyObject *
BurstDemod_getprop_est_timing_chips (BurstDemodObject *self,
                                     void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->est_timing_chips);
}
static PyObject *
BurstDemod_getprop_frame_syms (BurstDemodObject *self,
                               void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->frame_syms);
}
static PyObject *
BurstDemod_getprop_est_n0 (BurstDemodObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDemod is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->est_n0);
}

static PyGetSetDef BurstDemod_getset[] = {
  { "frame_offset", (getter)BurstDemod_getprop_frame_offset, NULL,
    "symbol offset of the sync word.\n", NULL },
  { "n_symbols", (getter)BurstDemod_getprop_n_symbols, NULL,
    "despread data symbols produced.\n", NULL },
  { "est_freq_hz", (getter)BurstDemod_getprop_est_freq_hz, NULL,
    "estimated residual Doppler (Hz).\n", NULL },
  { "est_rate_hz", (getter)BurstDemod_getprop_est_rate_hz, NULL,
    "estimated Doppler rate (Hz/s).\n", NULL },
  { "est_cn0_dbhz", (getter)BurstDemod_getprop_est_cn0_dbhz, NULL,
    "Carrier-to-noise DENSITY of the last demod(), dB-Hz, referred to the "
    "CHANNEL. The realized symbol estimate `1/est_n0` lifted to a density by "
    "the symbol rate (`chip_rate/data_sf`, the identity C/N0 = Es/N0 * Rs) "
    "and corrected for the despreading loss that `est_timing_chips` measures. "
    "Sample-rate invariant, so a front-end rate change does not move it, and "
    "it does not move when the receiver's own start is off by a fraction of a "
    "chip -- which a realized SNR does, by 4.8 dB at half a chip. Zero until "
    "a demod() produces a frame. Replaces `est_snr_db`, which was never an "
    "SNR: it published the preamble estimator's spectral prominence, carrying "
    "the full coherent processing gain and swinging 33 dB with alignment at a "
    "fixed input (doppler#1304).\n",
    NULL },
  { "est_timing_chips", (getter)BurstDemod_getprop_est_timing_chips, NULL,
    "Burst-start error the last demod() MEASURED, in chips, signed, relative "
    "to the `start` given to set_prior(). The whole-sample part was removed "
    "before despreading; only the sub-sample fraction remains a loss, and "
    "only that fraction is taken out of `est_cn0_dbhz`. The symbols keep the "
    "loss either way. Acquisition resolves a start to one SAMPLE, so a "
    "residual of a fraction of a chip is structural rather than a caller's "
    "error -- which is why the number is published instead of assumed to be "
    "zero.\n",
    NULL },
  { "frame_syms", (getter)BurstDemod_getprop_frame_syms, NULL,
    "symbols the frame occupies, sync word included — the description's "
    "layout length, read at create. What they MEAN is the frame description's "
    "business, one layer up.\n",
    NULL },
  { "est_n0", (getter)BurstDemod_getprop_est_n0, NULL,
    "Noise power the LLRs are scaled by, referred to unit symbol amplitude — "
    "`2·var(Im)/mean|Re|²` over the derotated frame, floored at 1e-12 so a "
    "noiseless capture stays finite. `llrs()` is divided by this, so "
    "multiplying back recovers the raw projection, and two bursts are "
    "comparable only because both were scaled by their own estimate. Reading "
    "it beside `symbols()` is what turns the constellation into an absolute "
    "measurement rather than a picture.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
BurstDemodObj_destroy (BurstDemodObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_burst_demod_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
BurstDemodObj_enter (BurstDemodObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
BurstDemodObj_exit (BurstDemodObject *self, PyObject *args)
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
      dp_burst_demod_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef BurstDemodObj_methods[] = {
  { "reset", (PyCFunction)BurstDemodObj_reset, METH_NOARGS,
    "Clear the per-burst read-backs, leaving the configuration intact.\n"
    "\n"
    "Zeros the after-demod fields (frame_offset, n_symbols, and the est_*\n"
    "estimates) so a stale result cannot be mistaken for a fresh one. The\n"
    "spreading codes, sync word, and prior set up before the first burst are\n"
    "preserved, so the object is immediately ready to demodulate the next\n"
    "burst.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> dcode = (np.arange(50) & 1).astype(np.uint8)\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, "
    "np.uint8),\n"
    "...              crc=\"crc16\")      # 13 + 64 + 16 = 93 symbols\n"
    ">>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)\n"
    ">>> d.reset()          # clears the estimates, keeps the config\n"
    ">>> d.frame_offset\n"
    "0\n" },

  { "set_preamble", (PyCFunction)(void *)BurstDemodObj_set_preamble,
    METH_VARARGS | METH_KEYWORDS,
    "set_preamble(acq_code, reps) -> None\n"
    "\n"
    "Set the (unmodulated) acquisition preamble code + repetition count used "
    "for the feedforward (f0, rate) estimate.\n"
    "\n"
    "The preamble is the acq spreading code transmitted reps times with no\n"
    "data modulation; demod() segment-despreads it into partial correlations\n"
    "and feeds those to the polynomial-phase estimator to recover the coarse\n"
    "(frequency, chirp-rate). Call once after construction; the code is\n"
    "copied.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "acq_code : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Acq preamble spreading code, one 0/1 chip per element; copied into\n"
    "    the object.\n"
    "reps : int\n"
    "    Number of preamble repetitions in the burst.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> dcode = (np.arange(50) & 1).astype(np.uint8)\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, "
    "np.uint8),\n"
    "...              crc=\"crc16\")      # 13 + 64 + 16 = 93 symbols\n"
    ">>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)\n"
    ">>> acode = (np.arange(500) & 1).astype(np.uint8)  # unmodulated\n"
    ">>> d.set_preamble(acode, reps=5)  # 5 reps drive the (f0, rate) fit\n" },
  { "llrs", (PyCFunction)(void *)BurstDemodObj_llrs,
    METH_VARARGS | METH_KEYWORDS,
    "llrs(count=1, out=None) -> ndarray\n"
    "\n"
    "The soft bits of the last demod() — one LLR per FRAME bit, in "
    "`mpsk_soft_demap`'s convention: positive means bit 0, so `L < 0` "
    "reproduces exactly the bits demod() returned. `Re(sym * derot)` IS the "
    "log-likelihood ratio up to a scale and used to be computed, sliced to "
    "one bit and freed; a hard decision costs roughly 2 dB of the coding gain "
    "a soft-input decoder exists to deliver. Spans the whole frame rather "
    "than the payload alone, because a code covers what its description says "
    "it covers. Scaled by `est_n0`, the burst's own noise estimate, so LLRs "
    "from different bursts are comparable — a Viterbi would not care, but "
    "combining across bursts does.\n"
    "\n"
    "`crealf(sym * derot)` IS the log-likelihood ratio up to a scale, and it\n"
    "was computed, sliced to one bit and freed on every burst. A hard\n"
    "decision throws away roughly 2 dB of the coding gain a soft-input\n"
    "decoder exists to deliver (`mpsk_soft_demap`'s own docstring), so this\n"
    "is what makes a coded burst worth coding.\n"
    "\n"
    "**The convention is not a new one**: `mpsk_soft_demap`'s, which is\n"
    "`mpsk_demap`'s decision rule seen a second way. Positive means bit 0,\n"
    "so `L < 0` reproduces exactly the bits demod() returned — asserted in\n"
    "the tests rather than assumed.\n"
    "\n"
    "Spans the WHOLE frame, not just the payload, because a code covers what\n"
    "its description says it covers and a decoder needs the bits the code\n"
    "protects. The payload's own span is `field_off`/`field_bits` of the\n"
    "layout.\n"
    "\n"
    "Scaled by est_n0 rather than left raw: a Viterbi is invariant to a\n"
    "positive scale, but LLRs from different bursts are not comparable\n"
    "without one, and combining across bursts needs them to be.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.float32] | None\n"
    "    Receives the LLRs, one per frame bit.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    LLRs written — `min(frame bits, max_out)`, or 0 if the last demod()\n"
    "    produced no frame.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> dcode = (np.arange(50) & 1).astype(np.uint8)\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, "
    "np.uint8),\n"
    "...              crc=\"crc16\")      # 13 + 64 + 16 = 93 symbols\n"
    ">>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)\n"
    ">>> d.llrs_max_out(1)          # one per frame symbol\n"
    "93\n" },
  { "llrs_max_out", (PyCFunction)BurstDemodObj_llrs_max_out, METH_VARARGS,
    "llrs_max_out(n) -> int\n"
    "\n"
    "Max LLRs dp_burst_demod_llrs() writes: the frame's length in bits.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Ignored — the count is the last demod()'s frame.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    frame_syms (fixed at create), or 0 if state is NULL.\n" },
  { "symbols", (PyCFunction)(void *)BurstDemodObj_symbols,
    METH_VARARGS | METH_KEYWORDS,
    "symbols(count=1, out=None) -> ndarray\n"
    "\n"
    "The DEROTATED complex symbols of the last demod() — the constellation "
    "`llrs()` is the real part of. Same span and normalisation: the whole "
    "frame, scaled to unit mean-|Re|, so `symbols.real` is `llrs()` up to "
    "`est_n0`. The quadrature is why this exists: after derotation the real "
    "axis carries the signal and the imaginary axis carries noise alone, so a "
    "residual phase error — which scales Re by `cos(phi)` without adding "
    "noise — is indistinguishable from a genuine amplitude or SNR loss in "
    "mean |LLR|, in LLR spread and in BER alike. Measured over 20000 BPSK "
    "symbols, a 30° phase error and an amplitude loss of `cos(30°)` agreed to "
    "three decimals in all three and differed only in Q/I energy, 0.386 "
    "against 0.077. That is a pointing problem against a link-budget one, on "
    "a burst this object already characterised well enough to know. It was "
    "built either way and freed unread (doppler#1087).\n"
    "\n"
    "Same span and same normalisation as dp_burst_demod_llrs(): the whole\n"
    "frame, scaled to unit mean-|Re| by the burst's own estimate, so\n"
    "`crealf(symbols[k])` is that bit's LLR up to est_n0.\n"
    "\n"
    "The quadrature is why this exists. After derotation the real axis\n"
    "carries the signal and the imaginary axis carries noise alone, so Q is\n"
    "diagnostic: a residual phase error scales Re by `cos(phi)` WITHOUT\n"
    "adding noise, which makes it indistinguishable from a genuine amplitude\n"
    "or SNR loss in mean |LLR|, in LLR spread and in BER alike. Measured\n"
    "over 20000 BPSK symbols, a 30 degree phase error and an amplitude loss\n"
    "of `cos(30 deg)` agreed to three decimals in all three, and differed\n"
    "only in Q/I energy — 0.386 against 0.077 (doppler#1087). That is the\n"
    "difference between a pointing problem and a link-budget one, on a burst\n"
    "this object already characterised well enough to know.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Receives the symbols, one per frame bit.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Symbols written — `min(frame bits, max_out)`, or 0 if the last\n"
    "    demod() produced no frame.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> dcode = (np.arange(50) & 1).astype(np.uint8)\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, "
    "np.uint8),\n"
    "...              crc=\"crc16\")      # 13 + 64 + 16 = 93 symbols\n"
    ">>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)\n"
    ">>> d.symbols_max_out(1)       # one per frame symbol, as llrs()\n"
    "93\n" },
  { "symbols_max_out", (PyCFunction)BurstDemodObj_symbols_max_out,
    METH_VARARGS,
    "symbols_max_out(n) -> int\n"
    "\n"
    "Max symbols dp_burst_demod_symbols() writes: the frame's length.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Ignored — the count is the last demod()'s frame.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    frame_syms (fixed at create), or 0 if state is NULL.\n" },
  { "set_prior", (PyCFunction)(void *)BurstDemodObj_set_prior,
    METH_VARARGS | METH_KEYWORDS,
    "set_prior(f0_coarse, start) -> None\n"
    "\n"
    "Seed from acquisition: coarse Doppler (cycles/sample at the input rate) "
    "and the preamble start sample.\n"
    "\n"
    "These come from the upstream acquisition stage: f0_coarse centres the\n"
    "feedforward frequency search near the true Doppler, and start tells\n"
    "demod() where the preamble begins within the burst so it despreads the\n"
    "right samples. Call once per burst before demod().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "f0_coarse : float\n"
    "    Coarse Doppler prior (cycles/sample at the input rate).\n"
    "start : int\n"
    "    Preamble start sample index within the burst.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> dcode = (np.arange(50) & 1).astype(np.uint8)\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, "
    "np.uint8),\n"
    "...              crc=\"crc16\")      # 13 + 64 + 16 = 93 symbols\n"
    ">>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)\n"
    ">>> d.set_prior(0.012, start=0)   # coarse Doppler + start, from acq\n" },
  { "demod", (PyCFunction)(void *)BurstDemodObj_demod,
    METH_VARARGS | METH_KEYWORDS,
    "demod(x, out) -> ndarray\n"
    "\n"
    "Demodulate a burst (preamble + frame); return the frame's bits: sync "
    "header, payload, then CRC-16 trailer. Read-back properties report the "
    "estimates + CRC validity.\n"
    "\n"
    "Runs the whole feedforward chain on the supplied samples: estimate the\n"
    "(frequency, chirp-rate) from the preamble, dechirp, despread the data\n"
    "section to soft symbols, sync-align and derotate, and slice\n"
    "`frame_syms` symbols to bits. It writes the frame as received — sync\n"
    "word first — and makes no claim about what those bits are for: undoing\n"
    "the frame needs a description, and that is a caller's, not this\n"
    "object's. The soft twin of the same decisions is dp_burst_demod_llrs().\n"
    "\n"
    "On return the read-back fields report the outcome — frame_offset,\n"
    "n_symbols, and the est_freq_hz / est_rate_hz / est_cn0_dbhz /\n"
    "est_timing_chips estimates. The templates and prior must already be set\n"
    "via set_preamble() and set_prior().\n"
    "\n"
    "The C function returns the number of bits written; the Python binding\n"
    "returns those bits as an array (a view into a reused buffer unless an\n"
    "out buffer is supplied).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Burst samples (complex baseband at spc*chip_rate).\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Caller-provided output buffer for the frame's bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Number of frame bits written (0 on failure / too-short burst).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> spc, acq_sf, reps, data_sf = 4, 500, 5, 50\n"
    ">>> sync = np.array([0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0], np.uint8)\n"
    ">>> acode = ((np.arange(acq_sf) * 2654435761 >> 13) & 1).astype(\n"
    "...     np.uint8)\n"
    ">>> dcode = ((np.arange(data_sf) * 40503 >> 7) & 1).astype(np.uint8)\n"
    ">>> payload = ((np.arange(64) * 7 + 3) & 1).astype(np.uint8)\n"
    ">>> desc = Frame(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> frame = desc.bits()    # sync | payload | CRC-16\n"
    ">>> csign = lambda b: np.where(np.asarray(b) & 1, -1.0, 1.0)\n"
    ">>> chips = ([np.tile(csign(acode), reps)]\n"
    "...          + [csign(b) * csign(dcode) for b in frame])\n"
    ">>> bb = np.repeat(np.concatenate(chips), spc).astype(np.complex64)\n"
    ">>> n = np.arange(len(bb))\n"
    ">>> f0 = 0.012\n"
    ">>> x = (bb * np.exp(2j * np.pi * f0 * n)).astype(np.complex64)\n"
    ">>> d = BurstDemod(dcode, desc, spc=spc, chip_rate=1e6)\n"
    ">>> d.set_preamble(acode, reps)\n"
    ">>> d.set_prior(f0, 0)\n"
    ">>> bits = d.demod(x)\n"
    ">>> bool(np.array_equal(bits, frame))     # sync | payload | CRC, as "
    "sent\n"
    "True\n"
    ">>> desc.check(bits).passed               # the CHECK is the "
    "description's\n"
    "1\n"
    ">>> got = desc.read_field_bits(bits, \"payload\")\n"
    ">>> bool(np.array_equal(got, payload))\n"
    "True\n" },
  { "demod_max_out", (PyCFunction)BurstDemodObj_demod_max_out, METH_NOARGS,
    "demod_max_out() -> int\n"
    "\n"
    "Max output bits = frame_syms (caller sizes the buffer).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    frame_syms, the frame length in bits, fixed at create.\n" },
  { "destroy", (PyCFunction)BurstDemodObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)BurstDemodObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a BurstDemod be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BurstDemod\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)BurstDemodObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the BurstDemod.\n"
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

static PyTypeObject BurstDemodObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.BurstDemod",
  .tp_basicsize                           = sizeof (BurstDemodObject),
  .tp_dealloc                             = (destructor)BurstDemodObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Demodulate one captured burst's frame, feedforward and with no tracking\n"
    "loops.\n"
    "\n"
    "Give it the data spreading code and the frame description the "
    "transmitter\n"
    "spread; `demod(x)` then estimates the residual Doppler and Doppler rate\n"
    "from the preamble, dechirps the burst, despreads it to soft BPSK "
    "symbols,\n"
    "finds the frame by the description's first field and returns its bits.\n"
    "Whether they are good is the description's to say, with its `check()`. "
    "It\n"
    "is one-shot per burst, seeded from acquisition. A description or "
    "parameter\n"
    "it cannot use raises `ValueError` naming the rules. C: this is\n"
    "dp_burst_demod_create_desc() without its `why` out-parameter, so a "
    "refusal\n"
    "is a NULL return; call the `_desc` form to be told why.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "data_code : NDArray[np.uint8]\n"
    "    the data spreading code, 0/1 chips.\n"
    "frame : Any\n"
    "    The frame description the transmitter spread (a Frame or a "
    "FrameDesc,\n"
    "    built or not): its first field is the sync word the receiver "
    "correlates\n"
    "    for, and its layout is the frame's length. Copied at construction, "
    "so\n"
    "    it need not outlive the receiver.\n"
    "spc : int, default 4\n"
    "    samples per chip.\n"
    "chip_rate : float, default 1.0e6\n"
    "    chips per second.\n"
    "carrier_hz : float, default 0.0\n"
    "    the carrier the baseband is offset by, Hz.\n"
    "max_rate : float, default 0.0\n"
    "    the Doppler rate searched, cycles/sample^2.\n"
    "est_segments : int, default 10\n"
    "    partials per acquisition period for the estimate.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``BurstDemod: "
    "invalid\n"
    "    parameter (need a non-empty data_code, spc >= 1, chip_rate > 0,\n"
    "    max_rate >= 0, est_segments >= 1) or a frame description whose "
    "first\n"
    "    field is not known bits (empty, derived by a stage, a data field,\n"
    "    covered by a stage, or named \"preamble\"), or whose stages emit a "
    "new\n"
    "    stream (a convolutional code)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDemod\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> spc, acq_sf, reps, data_sf = 4, 500, 5, 50\n"
    ">>> sync = np.array([0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0], np.uint8)\n"
    ">>> acode = ((np.arange(acq_sf) * 2654435761 >> 13) & 1).astype(\n"
    "...     np.uint8)\n"
    ">>> dcode = ((np.arange(data_sf) * 40503 >> 7) & 1).astype(np.uint8)\n"
    ">>> payload = ((np.arange(64) * 7 + 3) & 1).astype(np.uint8)\n"
    ">>> desc = Frame(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> frame = desc.bits()    # sync | payload | CRC-16: ONE description\n"
    ">>> csign = lambda b: np.where(np.asarray(b) & 1, -1.0, 1.0)\n"
    ">>> chips = ([np.tile(csign(acode), reps)]\n"
    "...          + [csign(b) * csign(dcode) for b in frame])\n"
    ">>> bb = np.repeat(np.concatenate(chips), spc).astype(np.complex64)\n"
    ">>> n = np.arange(len(bb))\n"
    ">>> f0 = 0.012\n"
    ">>> x = (bb * np.exp(2j * np.pi * f0 * n)).astype(np.complex64)\n"
    ">>> d = BurstDemod(dcode, desc, spc=spc, chip_rate=1e6)\n"
    ">>> d.set_preamble(acode, reps)   # unmodulated (f0, rate) preamble\n"
    ">>> d.set_prior(f0, 0)            # coarse Doppler + preamble start\n"
    ">>> bits = d.demod(x)      # estimate -> dechirp -> despread -> slice\n"
    ">>> bool(np.array_equal(bits, frame))   # the FRAME, not the payload\n"
    "True\n",
  .tp_methods = BurstDemodObj_methods,
  .tp_getset  = BurstDemod_getset,
  .tp_new     = BurstDemodObj_new,
  .tp_init    = (initproc)BurstDemodObj_init,
};
