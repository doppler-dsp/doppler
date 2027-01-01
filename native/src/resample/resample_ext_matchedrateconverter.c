/* jm:generated resample_ext_matchedrateconverter.c */
/*
 * resample_ext_matchedrateconverter.c — MatchedRateConverter type for the
 * resample module.
 *
 * Included by resample_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in resample_ext_matchedrateconverter_extra.c.
 * Do NOT compile this file directly — only resample_ext.c is compiled.
 */
/* ======================================================== */
/* MatchedRateConverterObject — wraps dp_RateConverter_state_t *       */
/* ======================================================== */

#include "doppler/RateConverter/RateConverter_core.h"

typedef struct
{
  PyObject_HEAD dp_RateConverter_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} MatchedRateConverterObject;

static void
MatchedRateConverterObj_dealloc (MatchedRateConverterObject *self)
{
  if (self->handle)
    dp_RateConverter_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
MatchedRateConverterObj_new (PyTypeObject *type, PyObject *args,
                             PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  MatchedRateConverterObject *self
      = (MatchedRateConverterObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
MatchedRateConverterObj_init (MatchedRateConverterObject *self, PyObject *args,
                              PyObject *kwds)
{
  static char *kwlist[] = { "rate",      "compensate", "pulse", "beta", "span",
                            "pulse_sps", "num_phases", "arms",  NULL };
  double       rate     = 1.0;
  int          compensate           = 1;
  const char  *pulse_str            = "rrc";
  double       beta                 = 0.35;
  PyObject    *span_obj             = NULL;
  unsigned long long span_raw       = 8;
  double             pulse_sps      = 2.0;
  PyObject          *num_phases_obj = NULL;
  unsigned long long num_phases_raw = 1024;
  const char        *arms_str       = "sampled";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|disdOdOs", kwlist, &rate,
                                    &compensate, &pulse_str, &beta, &span_obj,
                                    &pulse_sps, &num_phases_obj, &arms_str))
    return -1;
  int pulse = 0;
  if (strcmp (pulse_str, "iandd") == 0)
    pulse = 0;
  else if (strcmp (pulse_str, "rrc") == 0)
    pulse = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "pulse must be one of \"iandd\", \"rrc\", got '%s'",
                    pulse_str);
      return -1;
    }
  if (span_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (span_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      span_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((span_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || span_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "span: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t span = (size_t)span_raw;
  if (num_phases_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (num_phases_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      num_phases_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((num_phases_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || num_phases_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "num_phases: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t num_phases = (size_t)num_phases_raw;
  int    arms       = 0;
  if (strcmp (arms_str, "sampled") == 0)
    arms = 0;
  else if (strcmp (arms_str, "symbol") == 0)
    arms = 1;
  else if (strcmp (arms_str, "unit_noise") == 0)
    arms = 2;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "arms must be one of \"sampled\", \"symbol\", "
                    "\"unit_noise\", got '%s'",
                    arms_str);
      return -1;
    }
  self->handle = dp_RateConverter_create_matched_scaled (
      rate, compensate, pulse, beta, span, pulse_sps, num_phases, arms);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "RateConverter: invalid parameter (need rate > 0, 0 "
                       "<= beta <= 1, span >= 1, pulse_sps > 0, num_phases a "
                       "power of two in [2, 2^32])");
      return -1;
    }
  if (self->handle->narrow_pulse)
    {
      if (PyErr_WarnEx (PyExc_UserWarning,
                        "pulse=\"iandd\" with pulse_sps < 4: the rectangle "
                        "is one symbol wide, so its matched filter is a 2-3 "
                        "tap sum here and barely opens the eye (measured on "
                        "the timing loop this feeds: lock statistic -0.34 at "
                        "2 samples/symbol against +0.95 at 4). Use pulse_sps "
                        ">= 4, or pulse=\"rrc\".",
                        1)
          < 0)
        return -1;
    }
  return 0;
}

static PyObject *
MatchedRateConverterObj_execute_max_out (MatchedRateConverterObject *self,
                                         PyObject                   *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_RateConverter_execute_max_out (self->handle, (size_t)x_len));
}

static PyObject *
MatchedRateConverterObj_execute (MatchedRateConverterObject *self,
                                 PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError,
                           "MatchedRateConverter is destroyed");
          return NULL;
        }
      size_t _omax = dp_RateConverter_execute_max_out (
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
          PyErr_SetString (PyExc_RuntimeError,
                           "MatchedRateConverter is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_RateConverter_execute (_jm_h, x, x_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_RateConverter_consumed (_jm_h);
      Py_DECREF (x_arr);
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MatchedRateConverter.execute: some of the %zu input samples "
              "were not processed, "
              "because the output was full or memory ran out. This "
              "block's output is lost. Call reset() before you go on. "
              "Unless memory ran out, please report this: it is a fault "
              "in the library, not in your program.",
              _given);
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "MatchedRateConverter.execute: wrote %zu elements "
                        "into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_RateConverter_execute_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "MatchedRateConverter.execute: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_RateConverter_execute (_jm_h, x, x_len, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_RateConverter_consumed (_jm_h);
  Py_DECREF (x_arr);
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedRateConverter.execute: some of the %zu input "
                    "samples were not processed, "
                    "because the output was full or memory ran out. This "
                    "block's output is lost. Call reset() before you go on. "
                    "Unless memory ran out, please report this: it is a fault "
                    "in the library, not in your program.",
                    _given);
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedRateConverter.execute: wrote %zu elements into a "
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
MatchedRateConverterObj_execute_ctrl (MatchedRateConverterObject *self,
                                      PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "ctrl", "out", NULL };
  PyObject    *x_obj     = NULL;
  double       ctrl      = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od|O", _kwlist, &x_obj, &ctrl,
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
          PyErr_SetString (PyExc_RuntimeError,
                           "MatchedRateConverter is destroyed");
          return NULL;
        }
      size_t _omax = dp_RateConverter_execute_ctrl_max_out (
          self->handle, (size_t)PyArray_SIZE (x_arr), ctrl);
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
          PyErr_SetString (PyExc_RuntimeError,
                           "MatchedRateConverter is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_RateConverter_execute_ctrl (_jm_h, x, x_len, ctrl, _ng0,
                                               _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_RateConverter_consumed (_jm_h);
      Py_DECREF (x_arr);
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MatchedRateConverter.execute_ctrl: some of the %zu input "
              "samples were not processed, "
              "because the output was full or memory ran out. This "
              "block's output is lost. Call reset() before you go on. "
              "Unless memory ran out, please report this: it is a fault "
              "in the library, not in your program.",
              _given);
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "MatchedRateConverter.execute_ctrl: wrote %zu "
                        "elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_RateConverter_execute_ctrl_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr), ctrl);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "MatchedRateConverter.execute_ctrl: output of %zu "
                    "elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_RateConverter_execute_ctrl (_jm_h, x, x_len, ctrl, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_RateConverter_consumed (_jm_h);
  Py_DECREF (x_arr);
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedRateConverter.execute_ctrl: some of the %zu input "
                    "samples were not processed, "
                    "because the output was full or memory ran out. This "
                    "block's output is lost. Call reset() before you go on. "
                    "Unless memory ran out, please report this: it is a fault "
                    "in the library, not in your program.",
                    _given);
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedRateConverter.execute_ctrl: wrote %zu elements "
                    "into a buffer of %zu",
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
MatchedRateConverterObj_execute_ctrl_max_out (MatchedRateConverterObject *self,
                                              PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "x_len", "ctrl", NULL };
  PyObject          *x_len_obj = NULL;
  unsigned long long x_len_raw = 0ULL;
  double             ctrl      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od", _kwlist, &x_len_obj,
                                    &ctrl))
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
  size_t x_len = (size_t)x_len_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t _mo_n
      = dp_RateConverter_execute_ctrl_max_out (self->handle, x_len, ctrl);
  return PyLong_FromSize_t (_mo_n);
}

static PyObject *
MatchedRateConverterObj_execute_ctrl_push (MatchedRateConverterObject *self,
                                           PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "ctrl", "out", NULL };
  Py_complex   x_raw     = { 0.0, 0.0 };
  double       ctrl      = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Dd|O", _kwlist, &x_raw, &ctrl,
                                    &out_obj))
    return NULL;
  float _Complex x = (float)x_raw.real + (float)x_raw.imag * I;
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
          PyErr_SetString (PyExc_RuntimeError,
                           "MatchedRateConverter is destroyed");
          return NULL;
        }
      size_t _omax
          = dp_RateConverter_execute_ctrl_push_max_out (self->handle, ctrl);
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
          PyErr_SetString (PyExc_RuntimeError,
                           "MatchedRateConverter is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out
            = dp_RateConverter_execute_ctrl_push (_jm_h, x, ctrl, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "MatchedRateConverter.execute_ctrl_push: wrote %zu "
                        "elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t _need
      = dp_RateConverter_execute_ctrl_push_max_out (self->handle, ctrl);
  size_t _cap
      = dp_RateConverter_execute_ctrl_push_max_out (self->handle, ctrl);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "MatchedRateConverter.execute_ctrl_push: output of %zu "
                    "elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_RateConverter_execute_ctrl_push (_jm_h, x, ctrl, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedRateConverter.execute_ctrl_push: wrote %zu "
                    "elements into a buffer of %zu",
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
MatchedRateConverterObj_execute_ctrl_push_max_out (
    MatchedRateConverterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "ctrl", NULL };
  double       ctrl      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &ctrl))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t _mo_n
      = dp_RateConverter_execute_ctrl_push_max_out (self->handle, ctrl);
  return PyLong_FromSize_t (_mo_n);
}

static PyObject *
MatchedRateConverterObj_reset (MatchedRateConverterObject *self,
                               PyObject                   *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  dp_RateConverter_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
MatchedRateConverterObj_state_bytes (MatchedRateConverterObject *self,
                                     PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_RateConverter_state_bytes (self->handle));
}

static PyObject *
MatchedRateConverterObj_get_state (MatchedRateConverterObject *self,
                                   PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t    _n = dp_RateConverter_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_RateConverter_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
MatchedRateConverterObj_set_state (MatchedRateConverterObject *self,
                                   PyObject                   *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_RateConverter_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_RateConverter_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
MatchedRateConverter_getprop_rate (MatchedRateConverterObject *self,
                                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_RateConverter_get_rate (self->handle));
}
static int
MatchedRateConverter_setprop_rate (MatchedRateConverterObject *self,
                                   PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return -1;
    }
  dp_RateConverter_set_rate (self->handle, v);
  return 0;
}
static PyObject *
MatchedRateConverter_getprop_group_delay (MatchedRateConverterObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_RateConverter_get_group_delay (self->handle));
}
static PyObject *
MatchedRateConverter_getprop_clipped (MatchedRateConverterObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_RateConverter_get_clipped (self->handle)));
}
static PyObject *
MatchedRateConverter_getprop_cic_precision (MatchedRateConverterObject *self,
                                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_RateConverter_get_cic_precision (self->handle));
}
static int
MatchedRateConverter_setprop_cic_precision (MatchedRateConverterObject *self,
                                            PyObject                   *value,
                                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return -1;
    }
  long long v_raw = 0LL;
  if (!PyArg_Parse (value, "L", &v_raw))
    return -1;
  if (v_raw < 0 || v_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "cic_precision: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)v_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t v = (uint32_t)v_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return -1;
    }
  int _rc = dp_RateConverter_set_cic_precision (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "RateConverter: cic_precision is 16, 32 or 64",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
MatchedRateConverter_getprop_cic_headroom_bits (
    MatchedRateConverterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_RateConverter_get_cic_headroom_bits (self->handle));
}
static int
MatchedRateConverter_setprop_cic_headroom_bits (
    MatchedRateConverterObject *self, PyObject *value,
    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return -1;
    }
  long long v_raw = 0LL;
  if (!PyArg_Parse (value, "L", &v_raw))
    return -1;
  if (v_raw < 0 || v_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "cic_headroom_bits: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)v_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t v = (uint32_t)v_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return -1;
    }
  int _rc = dp_RateConverter_set_cic_headroom_bits (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "RateConverter: cic_headroom_bits is outside what "
                    "dp_cic_headroom_bits_ok() accepts (0 to "
                    "DP_CIC_HEADROOM_BITS_MAX)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
MatchedRateConverter_getprop_full_scale (MatchedRateConverterObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_RateConverter_get_full_scale (self->handle));
}
static PyObject *
MatchedRateConverter_getprop_step (MatchedRateConverterObject *self,
                                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_RateConverter_get_step (self->handle));
}
static PyObject *
MatchedRateConverter_getprop_narrow_pulse (MatchedRateConverterObject *self,
                                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  return PyBool_FromLong (
      (long)(dp_RateConverter_get_narrow_pulse (self->handle)));
}
static PyObject *
MatchedRateConverter_getprop_stages (MatchedRateConverterObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t    _n = dp_RateConverter_num_stages (self->handle);
  PyObject *_c = PyList_New ((Py_ssize_t)_n);
  if (!_c)
    return NULL;
  for (size_t _i = 0; _i < _n; _i++)
    {
      const char *_r = dp_RateConverter_stages_value (self->handle, _i);
      if (!_r)
        {
          PyErr_Format (PyExc_RuntimeError,
                        "stages: dp_RateConverter_stages_value returned NULL "
                        "at index %zu",
                        _i);
          Py_DECREF (_c);
          return NULL;
        }
      PyObject *_v = PyUnicode_FromString (_r);
      if (!_v)
        {
          Py_DECREF (_c);
          return NULL;
        }
      PyList_SET_ITEM (_c, (Py_ssize_t)_i, _v);
    }
  return _c;
}
static PyObject *
MatchedRateConverter_getprop_bank_shape (MatchedRateConverterObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "MatchedRateConverter is destroyed");
      return NULL;
    }
  size_t    _n = dp_RateConverter_num_bank_shape (self->handle);
  PyObject *_c = PyList_New ((Py_ssize_t)_n);
  if (!_c)
    return NULL;
  for (size_t _i = 0; _i < _n; _i++)
    {
      PyObject *_v = PyLong_FromUnsignedLongLong (
          (unsigned long long)dp_RateConverter_bank_shape_value (self->handle,
                                                                 _i));
      if (!_v)
        {
          Py_DECREF (_c);
          return NULL;
        }
      PyList_SET_ITEM (_c, (Py_ssize_t)_i, _v);
    }
  return _c;
}

static PyGetSetDef MatchedRateConverter_getset[] = {
  { "rate", (getter)MatchedRateConverter_getprop_rate,
    (setter)MatchedRateConverter_setprop_rate,
    "Get / set the output-to-input sample rate ratio. The setter rebuilds the "
    "entire cascade (new stage selection, new sub-objects) and resets all "
    "filter memories — equivalent to destroying and recreating with the new "
    "rate. A rate that is not finite and > 0 is refused and leaves the "
    "converter as it was.\n",
    NULL },
  { "group_delay", (getter)MatchedRateConverter_getprop_group_delay, NULL,
    "The converter's group delay, in its input samples: output `k`, counted "
    "from create or `reset()`, carries input `k / rate - group_delay`. The "
    "sum of each stage's own delay divided by the rate before it, with the "
    "droop compensator's centre when one was built. With a pulse it is the "
    "figure with no control applied.\n",
    NULL },
  { "clipped", (getter)MatchedRateConverter_getprop_clipped, NULL,
    "True if any planned CIC stage has clipped its input since the last "
    "`reset()`. The cascade inherits the CIC's input bound (`full_scale`) "
    "whenever `stages` names a CIC -- any decimation by 8 or more. The clip "
    "is invisible in the samples (finite, no NaN, merely distorted), so this "
    "is the only reliable check, and it is free: the boundary comparisons run "
    "on every sample regardless. Always False for a cascade with no CIC stage "
    "-- those plans are scale-free.\n",
    NULL },
  { "cic_precision", (getter)MatchedRateConverter_getprop_cic_precision,
    (setter)MatchedRateConverter_setprop_cic_precision,
    "The input word every CIC stage this converter plans is given: 16 (a "
    "16-bit word, full scale 2.0), 32 (a 32-bit word, or the widest the "
    "stage's registers have left) or 64 (the widest they have left, the "
    "default); 32 and 64 start at full scale 4.0. It holds across a re-plan, "
    "and a plan with no CIC keeps it for one that has. Setting it sets that "
    "precision's headroom and resets the converter. Raises ValueError, "
    "changing nothing, for any other value.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_RateConverter_set_cic_precision`` refuses\n"
    "    the value by returning non-zero. The exception message is\n"
    "    ``RateConverter: cic_precision is 16, 32 or 64``, with the return\n"
    "    code appended.\n",
    NULL },
  { "cic_headroom_bits",
    (getter)MatchedRateConverter_getprop_cic_headroom_bits,
    (setter)MatchedRateConverter_setprop_cic_headroom_bits,
    "Bits of the CIC stages' input word above unit amplitude: `full_scale` is "
    "2**cic_headroom_bits when the plan has a CIC, and `step` doubles with "
    "each bit. Setting `cic_precision` puts it back to that precision's own. "
    "Setting it resets the converter. Raises ValueError, changing nothing, "
    "outside 0 to DP_CIC_HEADROOM_BITS_MAX.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_RateConverter_set_cic_headroom_bits``\n"
    "    refuses the value by returning non-zero. The exception message is\n"
    "    ``RateConverter: cic_headroom_bits is outside what\n"
    "    dp_cic_headroom_bits_ok() accepts (0 to\n"
    "    DP_CIC_HEADROOM_BITS_MAX)``, with the return code appended.\n",
    NULL },
  { "full_scale", (getter)MatchedRateConverter_getprop_full_scale, NULL,
    "The input bound of this plan: a component at or beyond it is clipped. "
    "The CIC stage's full scale, 4.0 as built; `inf` for a plan with no CIC "
    "stage, which is scale-free.\n",
    NULL },
  { "step", (getter)MatchedRateConverter_getprop_step, NULL,
    "The input step of this plan: a component smaller than it reads zero. The "
    "CIC stage's step; 0.0 for a plan with no CIC stage.\n",
    NULL },
  { "narrow_pulse", (getter)MatchedRateConverter_getprop_narrow_pulse, NULL,
    "True when a rectangular pulse was selected with fewer than four output "
    "samples per symbol, where its matched filter degenerates to a 2-3 tap "
    "sum. Construction also raises a UserWarning; this is the same diagnostic "
    "to pull rather than catch. Always False for `pulse=\"rrc\"` and for a "
    "plain converter.\n",
    NULL },
  { "stages", (getter)MatchedRateConverter_getprop_stages, NULL,
    "Stage labels for the planned cascade, e.g. `['CIC(8)', "
    "'Resampler(0.8)']`. A terminal stage carrying a pulse-shaped bank names "
    "its pulse: `'Resampler(0.923077,rrc)'`.\n",
    NULL },
  { "bank_shape", (getter)MatchedRateConverter_getprop_bank_shape, NULL,
    "`[num_phases, num_taps]` of the terminal polyphase stage, or `[]` when "
    "the cascade ends in an integer decimator and so has no bank to describe. "
    "`num_taps` is the per-output MAC count and, times `num_phases`, the "
    "bank's size in floats. With a pulse selected it is set by the terminal "
    "stage's rate rather than the input rate -- which is what keeps a matched "
    "filter affordable at a high input samples-per-symbol: the same 34 taps "
    "per arm at 4 samples/symbol and at 256, where filtering at the input "
    "rate would need 4225.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
MatchedRateConverterObj_destroy (MatchedRateConverterObject *self,
                                 PyObject *Py_UNUSED (ignored))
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
      dp_RateConverter_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
MatchedRateConverterObj_enter (MatchedRateConverterObject *self,
                               PyObject                   *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
MatchedRateConverterObj_exit (MatchedRateConverterObject *self, PyObject *args)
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
      dp_RateConverter_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef MatchedRateConverterObj_methods[] = {

  { "execute", (PyCFunction)(void *)MatchedRateConverterObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, out) -> ndarray\n"
    "\n"
    "Convert a block of CF32 samples through the cascade. Passes input\n"
    "through each stage in order, ping-ponging between two intermediate\n"
    "buffers. State persists between calls, so contiguous calls on\n"
    "sequential blocks give the same result as one large call. Output length\n"
    "is approximately n_in * rate.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    CF32 input block.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; must hold at least max_out samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    CF32 output array; length is approximately n_in * rate.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import RateConverter\n"
    ">>> import numpy as np\n"
    ">>> rc = RateConverter(rate=0.5, compensate=0)\n"
    ">>> y = rc.execute(np.zeros(1024, dtype=np.complex64))\n"
    ">>> y.shape, y.dtype\n"
    "((512,), dtype('complex64'))\n" },
  { "execute_max_out", (PyCFunction)MatchedRateConverterObj_execute_max_out,
    METH_VARARGS,
    "execute_max_out(x_len) -> int\n"
    "\n"
    "Samples to allocate for one execute() of x_len inputs.\n"
    "\n"
    "With this much room a call converts the whole block; with less, the\n"
    "rest of the block's output is lost. A buffer sized once serves every\n"
    "block up to that length until the rate changes. On a matched converter,\n"
    "ask again after a steered call: it can leave a sample whose output the\n"
    "next block gives. It is counted through the stages the converter runs.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples of the longest block.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity in samples; 0 for an empty block.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import RateConverter\n"
    ">>> RateConverter(rate=2.0).execute_max_out(1000)\n"
    "2000\n" },
  { "execute_ctrl", (PyCFunction)(void *)MatchedRateConverterObj_execute_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl(x, ctrl, out) -> ndarray\n"
    "\n"
    "Convert a block, steering the cascade's fractional stage by ctrl.\n"
    "\n"
    "The control-port form of dp_RateConverter_execute(): the fixed integer\n"
    "stages (HalfbandDecimator / CIC) run unchanged, and the scalar rate\n"
    "deviation ctrl is forwarded to the **terminal polyphase Resampler\n"
    "stage's** accumulator (via dp_resamp_execute_ctrl_push) — so its\n"
    "effective rate becomes `stage_rate + ctrl` for this call. This exposes\n"
    "the fractional tail's control port that dp_RateConverter_execute()\n"
    "hides: a timing/rate-tracking loop can decimate a high input rate\n"
    "cheaply through the HB/CIC stages and then arbitrary-rate +\n"
    "strobe-align in the last stage, updating ctrl per block.\n"
    "\n"
    "`ctrl` is referenced to the terminal stage's (post-decimation) rate,\n"
    "not the overall rate. It is meaningful only when the cascade actually\n"
    "ends in a Resampler stage; a pure integer HB/CIC cascade has no\n"
    "fractional stage to steer, so this **falls through to\n"
    "dp_RateConverter_execute()** (ctrl ignored).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    CF32 input block.\n"
    "ctrl : float\n"
    "    Rate deviation added to the terminal Resampler stage's rate.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; must hold at least max_out samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    CF32 output array; length tracks the accumulated effective rate.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import RateConverter\n"
    ">>> import numpy as np\n"
    ">>> rc = RateConverter(rate=0.8, compensate=0)  # -> Resampler(0.8)\n"
    ">>> x = np.ones(1000, dtype=np.complex64)\n"
    ">>> rc.execute_ctrl(x, 0.0).shape[0]    # base rate: 1000 -> 800\n"
    "800\n"
    ">>> rc2 = RateConverter(rate=0.8, compensate=0)\n"
    ">>> rc2.execute_ctrl(x, 0.05).shape[0]  # +ctrl speeds the tail up\n"
    "851\n" },
  { "execute_ctrl_max_out",
    (PyCFunction)(void *)MatchedRateConverterObj_execute_ctrl_max_out,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_max_out(x_len, ctrl) -> int\n"
    "\n"
    "Output samples dp_RateConverter_execute_ctrl() needs room for to\n"
    "take a whole block.\n"
    "\n"
    "dp_RateConverter_execute_max_out() for the steered call: it serves\n"
    "every block up to x_len at this rate and ctrl. On a matched converter,\n"
    "ask again after a call with another control: it can leave a sample\n"
    "whose output the next block gives.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples of the longest block.\n"
    "ctrl : float\n"
    "    The rate deviation the block gets.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity in samples; 0 for an empty block.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import RateConverter\n"
    ">>> RateConverter(rate=2.0).execute_ctrl_max_out(1000, 2.0)\n"
    "4000\n" },
  { "execute_ctrl_push",
    (PyCFunction)(void *)MatchedRateConverterObj_execute_ctrl_push,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_push(x, ctrl, out) -> ndarray\n"
    "\n"
    "Push ONE input sample; emit whatever outputs it completes.\n"
    "\n"
    "The per-input streaming form of dp_RateConverter_execute_ctrl(), and\n"
    "the only form a closed loop can use: a block call must know its whole\n"
    "`ctrl` history up front, whereas a timing loop computes each correction\n"
    "*from* the outputs already emitted. Feeding a stream one sample at a\n"
    "time through this reproduces dp_RateConverter_execute_ctrl() on the\n"
    "same block bit-for-bit when ctrl is held constant (the cascade is\n"
    "block-boundary invariant), so the cheap block form stays correct for\n"
    "open-loop use.\n"
    "\n"
    "The integer HB/CIC stages consume the sample and emit at most one\n"
    "intermediate sample each; the terminal Resampler stage then emits 0\n"
    "outputs (a decimator between strobes — the common case), 1, or several\n"
    "(an interpolator). A cascade with no terminal Resampler ignores ctrl.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    One CF32 input sample.\n"
    "ctrl : float\n"
    "    Rate deviation added to the terminal stage's rate for this input\n"
    "    (referenced to the terminal, post-decimation rate).\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer for any emitted samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    CF32 array of the outputs completed by this input (0, 1, or more).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import RateConverter\n"
    ">>> import numpy as np\n"
    ">>> rc = RateConverter(rate=0.8, compensate=0)  # -> Resampler(0.8)\n"
    ">>> x = (np.arange(10, dtype=np.float32) + 1).astype(np.complex64)\n"
    ">>> # a decimator emits 0 between strobes, 1 on a strobe:\n"
    ">>> [rc.execute_ctrl_push(complex(v), 0.0).shape[0] for v in x]\n"
    "[1, 1, 1, 1, 0, 1, 1, 1, 1, 0]\n" },
  { "execute_ctrl_push_max_out",
    (PyCFunction)(void *)MatchedRateConverterObj_execute_ctrl_push_max_out,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_push_max_out(ctrl) -> int\n"
    "\n"
    "Output bound for ONE pushed input.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ctrl : float\n"
    "    The rate deviation the input gets.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity, in samples, for one\n"
    "    dp_RateConverter_execute_ctrl_push() call.\n" },
  { "reset", (PyCFunction)MatchedRateConverterObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Zero all sub-stage filter memories. Rate, stage count, and stage\n"
    "types are preserved. Processing from a reset state produces the same\n"
    "output as a freshly created converter fed the same input. Use between\n"
    "signal bursts to suppress transient artefacts from prior filter memory.\n"
    "An enabled AGC is reset too (back to unity gain with its detector at\n"
    "the reference), and the clip flag read by\n"
    "dp_RateConverter_get_clipped() is cleared with the CIC stages.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import RateConverter\n"
    ">>> rc = RateConverter(rate=0.5, compensate=0)\n"
    ">>> rc.reset()\n"
    ">>> rc.rate\n"
    "0.5\n" },
  { "state_bytes", (PyCFunction)MatchedRateConverterObj_state_bytes,
    METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the MatchedRateConverter has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)MatchedRateConverterObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the MatchedRateConverter has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)MatchedRateConverterObj_set_state, METH_O,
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
    "``RuntimeError`` if the MatchedRateConverter has already been\n"
    "destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)MatchedRateConverterObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)MatchedRateConverterObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a MatchedRateConverter be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MatchedRateConverter\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)MatchedRateConverterObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the MatchedRateConverter.\n"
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

static PyTypeObject MatchedRateConverterObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name
  = "doppler.resample.MatchedRateConverter",
  .tp_basicsize = sizeof (MatchedRateConverterObject),
  .tp_dealloc   = (destructor)MatchedRateConverterObj_dealloc,
  .tp_flags     = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a rate converter whose terminal stage IS a matched filter,\n"
    "choosing which arms the bank is built from.\n"
    "\n"
    "Plans the same cheap cascade as dp_RateConverter_create(), then puts a\n"
    "pulse-shaped polyphase bank on the **terminal** stage instead of the\n"
    "default Kaiser one. The cascade therefore does rate conversion and "
    "matched\n"
    "filtering in a single dot product, and that stage's polyphase arm is "
    "the\n"
    "fractional timing delay — which is what makes\n"
    "dp_RateConverter_execute_ctrl() a timing control port rather than just "
    "a\n"
    "Doppler knob.\n"
    "\n"
    "Three things this does that plain create() cannot:\n"
    "\n"
    "- **The terminal fractional stage always exists.** The ordinary planner\n"
    "  drops it for an exact power-of-two decimation, and again when the\n"
    "  correction lands within 1e-6 of 1.0 — so `rate = 2/64` plans a bare\n"
    "  `CIC(32)` with nothing steerable at the end. Here the terminal stage "
    "is\n"
    "  simultaneously the matched filter and the timing element, so it is\n"
    "  appended (at rate 1.0 if there is no rate left to correct).\n"
    "- **The bank is sized by the POST-decimation rate.** Matched-filtering "
    "at\n"
    "  the input rate costs taps proportional to the input samples per "
    "symbol\n"
    "  (4225 taps/arm at 256 samples/symbol — 17 MB of bank); after the "
    "integer\n"
    "  stages have done the bulk decimation it is ~`2*span*pulse_sps` taps,\n"
    "  constant in the input rate.\n"
    "- **CIC droop folds into the bank**, exactly rather than approximately: "
    "the\n"
    "  Molnar-Vucic compensator (ciccompmf) runs at the decimated rate, which "
    "IS\n"
    "  the terminal stage's tap grid, so the fold is a per-arm convolution "
    "and\n"
    "  costs no extra stage. `compensate` therefore adds no FIR on this "
    "path.\n"
    "\n"
    "Measured on RRC-BPSK (beta 0.35, span 8, two outputs per symbol), "
    "best-case\n"
    "timing phase, noiseless: a halfband cascade reaches -60 dB EVM; a CIC\n"
    "cascade reaches **-50 dB with `compensate = 1` and only -22 dB "
    "without**,\n"
    "so on this path compensation is not a refinement — it is 28 dB, for six\n"
    "extra taps per arm and no extra pass over the data. Folded or appended\n"
    "agree to within 0.6 dB, i.e. the fold gives up nothing to a separate "
    "comp\n"
    "FIR.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rate : float, default 1.0\n"
    "    Output-to-input sample rate ratio (finite and > 0,\n"
    "    dp_resamp_rate_ok()). Rate-agnostic: this object never learns about\n"
    "    symbols — a caller wanting `m` samples per symbol asks for `rate =\n"
    "    m/sps`.\n"
    "compensate : int, default 1\n"
    "    Non-zero to correct CIC passband droop (folded into the bank here, "
    "not\n"
    "    appended as a stage).\n"
    "pulse : Literal[\"iandd\", \"rrc\"], default \"rrc\"\n"
    "    The matched-filter pulse. For no matched filter, use the plain\n"
    "    RateConverter.\n"
    "    One of ``\"iandd\"``, ``\"rrc\"``.\n"
    "beta : float, default 0.35\n"
    "    RRC roll-off in `[0, 1]` (ignored for the rectangle).\n"
    "span : int, default 8\n"
    "    One-sided RRC span in symbols (ignored for the rectangle, whose "
    "support\n"
    "    is always exactly one symbol).\n"
    "pulse_sps : float, default 2.0\n"
    "    The pulse's period measured in **output** samples (2 = two samples "
    "per\n"
    "    symbol out). This is a shape parameter, not a rate-planning one: a\n"
    "    matched filter has a symbol duration, and the planner still knows\n"
    "    nothing of symbols.\n"
    "num_phases : int, default 1024\n"
    "    Terminal-stage arms; a power of two from 2 to DP_RESAMP_MAX_PHASES\n"
    "    (2^32), the most the terminal resampler's 32-bit phase word can\n"
    "    address. Sets the fractional timing resolution to `1/num_phases` of "
    "an\n"
    "    output period.\n"
    "arms : Literal[\"sampled\", \"symbol\", \"unit_noise\"], default "
    "\"sampled\"\n"
    "    Which arms the bank is built from. \"sampled\" samples the pulse at "
    "each\n"
    "    arm's lag, which is what Gardner and the DTTL read. \"symbol\" and\n"
    "    \"unit_noise\" give the rectangle the optimum arm for each edge "
    "position,\n"
    "    solved from the converter's own response: \"symbol\" returns a lone\n"
    "    symbol as 1, and \"unit_noise\" passes white noise at unit power, so "
    "the\n"
    "    output's power peaks at the true timing. The root-raised cosine "
    "keeps\n"
    "    its sampled arms under all three.\n"
    "    One of ``\"sampled\"``, ``\"symbol\"``, ``\"unit_noise\"``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``RateConverter:\n"
    "    invalid parameter (need rate > 0, 0 <= beta <= 1, span >= 1, "
    "pulse_sps\n"
    "    > 0, num_phases a power of two in [2, 2^32])``.\n"
    "\n"
    "Warns\n"
    "-----\n"
    "UserWarning\n"
    "    Emitted after construction when ``narrow_pulse`` holds: "
    "``pulse=\"iandd\"\n"
    "    with pulse_sps < 4: the rectangle is one symbol wide, so its "
    "matched\n"
    "    filter is a 2-3 tap sum here and barely opens the eye (measured on "
    "the\n"
    "    timing loop this feeds: lock statistic -0.34 at 2 samples/symbol\n"
    "    against +0.95 at 4). Use pulse_sps >= 4, or pulse=\"rrc\".``.\n"
    "\n"
    "Notes\n"
    "-----\n"
    "Keep the INPUT inside dp_RateConverter_get_full_scale() whenever the "
    "plan\n"
    "contains a CIC stage — see the file header. The clip is silent, and it\n"
    "costs 25 dB of the EVM quoted above for reasons that have nothing to do\n"
    "with the matched filter.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.resample import MatchedRateConverter\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> b = 2 * rng.integers(0, 2, (2, 1 << 16)) - 1\n"
    ">>> x = ((b[0] + 1j * b[1]) / np.sqrt(2)).astype(np.complex64)\n"
    ">>> mf = MatchedRateConverter(0.99, compensate=0, pulse=\"iandd\",\n"
    "...                           pulse_sps=4, arms=\"unit_noise\")\n"
    ">>> y = mf.execute(x)\n"
    ">>> round(float(np.mean(np.abs(y[64:]) ** 2)), 2)\n"
    "1.0\n",
  .tp_methods = MatchedRateConverterObj_methods,
  .tp_getset  = MatchedRateConverter_getset,
  .tp_new     = MatchedRateConverterObj_new,
  .tp_init    = (initproc)MatchedRateConverterObj_init,
};
