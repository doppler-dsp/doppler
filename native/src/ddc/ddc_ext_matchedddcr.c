/* jm:generated ddc_ext_matchedddcr.c */
/*
 * ddc_ext_matchedddcr.c — MatchedDdcr type for the ddc module.
 *
 * Included by ddc_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in ddc_ext_matchedddcr_extra.c.
 * Do NOT compile this file directly — only ddc_ext.c is compiled.
 */
/* ======================================================== */
/* MatchedDdcrObject — wraps dp_ddcr_state_t *       */
/* ======================================================== */

#include "doppler/ddcr/ddcr_core.h"

typedef struct
{
  PyObject_HEAD dp_ddcr_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} MatchedDdcrObject;

static void
MatchedDdcrObj_dealloc (MatchedDdcrObject *self)
{
  if (self->handle)
    dp_ddcr_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
MatchedDdcrObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  MatchedDdcrObject *self = (MatchedDdcrObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
MatchedDdcrObj_init (MatchedDdcrObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "norm_freq", "rate",      "pulse",      "beta",
                             "span",      "pulse_sps", "num_phases", NULL };
  double       norm_freq = 0.0;
  double       rate      = 0.25;
  const char  *pulse_str = "rrc";
  double       beta      = 0.35;
  PyObject    *span_obj  = NULL;
  unsigned long long span_raw       = 8;
  double             pulse_sps      = 2.0;
  PyObject          *num_phases_obj = NULL;
  unsigned long long num_phases_raw = 1024;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|ddsdOdO", kwlist, &norm_freq,
                                    &rate, &pulse_str, &beta, &span_obj,
                                    &pulse_sps, &num_phases_obj))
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
  self->handle = dp_ddcr_create_matched (norm_freq, rate, pulse, beta, span,
                                         pulse_sps, num_phases);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Ddcr: invalid parameter (need 0 < rate < 0.5, 0 <= "
                       "beta <= 1, span >= 1, pulse_sps > 0, num_phases a "
                       "power of two >= 2)");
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
MatchedDdcrObj_execute_max_out (MatchedDdcrObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_ddcr_execute_max_out (self->handle, (size_t)x_len));
}

static PyObject *
MatchedDdcrObj_execute (MatchedDdcrObject *self, PyObject *args,
                        PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *x_obj     = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &x_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float *x     = (const float *)PyArray_DATA (x_arr);
  size_t       x_len = (size_t)PyArray_SIZE (x_arr);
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
          PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
          return NULL;
        }
      size_t _omax    = dp_ddcr_execute_max_out (self->handle,
                                                 (size_t)PyArray_SIZE (x_arr));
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
          PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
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
        n_out = dp_ddcr_execute (_jm_h, x, x_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_ddcr_consumed (_jm_h);
      Py_DECREF (x_arr);
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MatchedDdcr.execute: some of the %zu input samples were not "
              "processed, "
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
          PyErr_Format (
              PyExc_RuntimeError,
              "MatchedDdcr.execute: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap
      = dp_ddcr_execute_max_out (self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "MatchedDdcr.execute: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_ddcr_execute (_jm_h, x, x_len, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_ddcr_consumed (_jm_h);
  Py_DECREF (x_arr);
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedDdcr.execute: some of the %zu input samples were "
                    "not processed, "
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
      PyErr_Format (
          PyExc_RuntimeError,
          "MatchedDdcr.execute: wrote %zu elements into a buffer of %zu",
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
MatchedDdcrObj_execute_ctrl (MatchedDdcrObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "rate_ctrl", "freq_ctrl", "out", NULL };
  PyObject    *x_obj     = NULL;
  double       rate_ctrl = 0.0;
  double       freq_ctrl = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Odd|O", _kwlist, &x_obj,
                                    &rate_ctrl, &freq_ctrl, &out_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float *x     = (const float *)PyArray_DATA (x_arr);
  size_t       x_len = (size_t)PyArray_SIZE (x_arr);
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
          PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
          return NULL;
        }
      size_t _omax = dp_ddcr_execute_ctrl_max_out (
          self->handle, (size_t)PyArray_SIZE (x_arr), rate_ctrl);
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
          PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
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
        n_out = dp_ddcr_execute_ctrl (_jm_h, x, x_len, rate_ctrl, freq_ctrl,
                                      _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_ddcr_consumed (_jm_h);
      Py_DECREF (x_arr);
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MatchedDdcr.execute_ctrl: some of the %zu input samples were "
              "not processed, "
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
                        "MatchedDdcr.execute_ctrl: wrote %zu elements into a "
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_ddcr_execute_ctrl_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr), rate_ctrl);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "MatchedDdcr.execute_ctrl: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_ddcr_execute_ctrl (_jm_h, x, x_len, rate_ctrl, freq_ctrl, _d0,
                                  _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_ddcr_consumed (_jm_h);
  Py_DECREF (x_arr);
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedDdcr.execute_ctrl: some of the %zu input samples "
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
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "MatchedDdcr.execute_ctrl: wrote %zu elements into a buffer of %zu",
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
MatchedDdcrObj_execute_ctrl_max_out (MatchedDdcrObject *self, PyObject *args,
                                     PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  static char       *_kwlist[] = { "x_len", "rate_ctrl", NULL };
  PyObject          *x_len_obj = NULL;
  unsigned long long x_len_raw = 0ULL;
  double             rate_ctrl = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od", _kwlist, &x_len_obj,
                                    &rate_ctrl))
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t _mo_n = dp_ddcr_execute_ctrl_max_out (self->handle, x_len, rate_ctrl);
  return PyLong_FromSize_t (_mo_n);
}

static PyObject *
MatchedDdcrObj_execute_ctrl_push (MatchedDdcrObject *self, PyObject *args,
                                  PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "rate_ctrl", "freq_ctrl", "out", NULL };
  float        x         = 0.0f;
  double       rate_ctrl = 0.0;
  double       freq_ctrl = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "fdd|O", _kwlist, &x,
                                    &rate_ctrl, &freq_ctrl, &out_obj))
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
          PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
          return NULL;
        }
      size_t _omax
          = dp_ddcr_execute_ctrl_push_max_out (self->handle, rate_ctrl);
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
          PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
          return NULL;
        }
      size_t n_out = dp_ddcr_execute_ctrl_push (
          self->handle, x, rate_ctrl, freq_ctrl,
          (float _Complex *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "MatchedDdcr.execute_ctrl_push: wrote %zu elements "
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t _need = dp_ddcr_execute_ctrl_push_max_out (self->handle, rate_ctrl);
  size_t _cap  = dp_ddcr_execute_ctrl_push_max_out (self->handle, rate_ctrl);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "MatchedDdcr.execute_ctrl_push: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t n_out = dp_ddcr_execute_ctrl_push (self->handle, x, rate_ctrl,
                                            freq_ctrl, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "MatchedDdcr.execute_ctrl_push: wrote %zu elements into a "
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
MatchedDdcrObj_execute_ctrl_push_max_out (MatchedDdcrObject *self,
                                          PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  static char *_kwlist[] = { "rate_ctrl", NULL };
  double       rate_ctrl = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &rate_ctrl))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t _mo_n = dp_ddcr_execute_ctrl_push_max_out (self->handle, rate_ctrl);
  return PyLong_FromSize_t (_mo_n);
}

static PyObject *
MatchedDdcrObj_reset (MatchedDdcrObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  dp_ddcr_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
MatchedDdcrObj_state_bytes (MatchedDdcrObject *self,
                            PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_ddcr_state_bytes (self->handle));
}

static PyObject *
MatchedDdcrObj_get_state (MatchedDdcrObject *self,
                          PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t    _n = dp_ddcr_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_ddcr_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
MatchedDdcrObj_set_state (MatchedDdcrObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_ddcr_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_ddcr_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
MatchedDdcr_getprop_norm_freq (MatchedDdcrObject *self,
                               void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ddcr_get_norm_freq (self->handle));
}
static int
MatchedDdcr_setprop_norm_freq (MatchedDdcrObject *self, PyObject *value,
                               void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return -1;
    }
  dp_ddcr_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
MatchedDdcr_getprop_rate (MatchedDdcrObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ddcr_get_rate (self->handle));
}
static PyObject *
MatchedDdcr_getprop_clipped (MatchedDdcrObject *self,
                             void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_ddcr_get_clipped (self->handle)));
}
static PyObject *
MatchedDdcr_getprop_group_delay (MatchedDdcrObject *self,
                                 void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ddcr_get_group_delay (self->handle));
}
static PyObject *
MatchedDdcr_getprop_stages (MatchedDdcrObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  size_t    _n = dp_ddcr_num_stages (self->handle);
  PyObject *_c = PyList_New ((Py_ssize_t)_n);
  if (!_c)
    return NULL;
  for (size_t _i = 0; _i < _n; _i++)
    {
      const char *_r = dp_ddcr_stages_value (self->handle, _i);
      if (!_r)
        {
          PyErr_Format (
              PyExc_RuntimeError,
              "stages: dp_ddcr_stages_value returned NULL at index %zu", _i);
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
MatchedDdcr_getprop_narrow_pulse (MatchedDdcrObject *self,
                                  void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatchedDdcr is closed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_ddcr_get_narrow_pulse (self->handle)));
}

static PyGetSetDef MatchedDdcr_getset[]
    = { { "norm_freq", (getter)MatchedDdcr_getprop_norm_freq,
          (setter)MatchedDdcr_setprop_norm_freq,
          "Return the current fine NCO normalised frequency at the "
          "intermediate rate (fs_in/2, cycles/sample).\n",
          NULL },
        { "rate", (getter)MatchedDdcr_getprop_rate, NULL,
          "Return the total configured rate (fs_out / fs_in, read-only). This "
          "is the end-to-end ratio from ADC input to CF32 output.  Change it "
          "by destroying and recreating the DDCR.\n",
          NULL },
        { "clipped", (getter)MatchedDdcr_getprop_clipped, NULL,
          "Has the cascade's CIC clipped its input since the last reset?\n",
          NULL },
        { "group_delay", (getter)MatchedDdcr_getprop_group_delay, NULL,
          "The DDCR's group delay, in its INPUT samples.\n", NULL },
        { "stages", (getter)MatchedDdcr_getprop_stages, NULL,
          "Stage labels: `HalfbandDecimatorR2C`, then the cascade's, e.g. "
          "`['HalfbandDecimatorR2C', 'CIC(32)+FIR']` with `compensate=1`.\n",
          NULL },
        { "narrow_pulse", (getter)MatchedDdcr_getprop_narrow_pulse, NULL,
          "Is this object's rectangular matched filter degenerately narrow?\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
MatchedDdcrObj_destroy (MatchedDdcrObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_ddcr_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
MatchedDdcrObj_enter (MatchedDdcrObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
MatchedDdcrObj_exit (MatchedDdcrObject *self, PyObject *args)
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
      dp_ddcr_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef MatchedDdcrObj_methods[] = {

  { "execute", (PyCFunction)(void *)MatchedDdcrObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, out) -> ndarray\n"
    "\n"
    "Down-convert a block of real float32 samples to CF32 baseband.\n"
    "\n"
    "Uses a scratch buffer kept in the state (about n_in complex samples),\n"
    "grown when a block is larger than any before it. The growth aborts on\n"
    "out-of-memory, as every library allocation does (dp_xrealloc()), so a\n"
    "return of 0 always means \"no output yet\", never a failure.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float32]\n"
    "    Real float32 input block.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    CF32 output buffer (C-only, hidden from Python).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of output samples written (C-only); 0 for n_in == 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ddc import Ddcr\n"
    ">>> import numpy as np\n"
    ">>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)\n"
    ">>> t = np.arange(4096)\n"
    ">>> x = np.cos(2 * np.pi * 0.1 * t).astype(np.float32)\n"
    ">>> out = np.empty(len(x), dtype=np.complex64)\n"
    ">>> y = ddcr.execute(x, out)\n"
    ">>> y.shape\n"
    "(1024,)\n"
    ">>> y.dtype\n"
    "dtype('complex64')\n"
    ">>> round(float(abs(y[500])), 2)   # analytic signal of a unit cosine\n"
    "1.0\n" },
  { "execute_max_out", (PyCFunction)MatchedDdcrObj_execute_max_out,
    METH_VARARGS,
    "execute_max_out(x_len) -> int\n"
    "\n"
    "Maximum output samples one execute() of x_len inputs can produce.\n"
    "\n"
    "What the cascade answers for the halfband's half of the block,\n"
    "dp_RateConverter_execute_max_out(). It can be more than the block: one\n"
    "sample can complete a CIC's sum, and a resampler behind it then gives\n"
    "two. A buffer sized once serves every block up to that length. On a\n"
    "matched Ddcr, ask again after a steered call: it can leave a sample\n"
    "whose output the next block gives.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Real input samples the matching execute() call sees.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Room for that call's output, in samples; 0 for 0.\n" },
  { "execute_ctrl", (PyCFunction)(void *)MatchedDdcrObj_execute_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl(x, rate_ctrl, freq_ctrl, out) -> ndarray\n"
    "\n"
    "Process a real block, steering both control ports.\n"
    "\n"
    "The control-port form of dp_ddcr_execute(); see dp_ddc_execute_ctrl()\n"
    "for the semantics, which are identical except for where the LO lives.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float32]\n"
    "    Real float32 input block.\n"
    "rate_ctrl : float\n"
    "    Rate deviation added to the terminal Resampler stage's rate\n"
    "    (referenced to the terminal, post-decimation rate).\n"
    "freq_ctrl : float\n"
    "    Frequency deviation added to the fine LO, in cycles/sample at the\n"
    "    INTERMEDIATE rate (fs_in/2) — the halfband has already decimated by\n"
    "    two by the time the mix happens, so a discriminator working in\n"
    "    cycles per ADC sample must be doubled before it lands here.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    CF32 output buffer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of output samples written.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ddc import Ddcr\n"
    ">>> import numpy as np\n"
    ">>> ddcr = Ddcr(norm_freq=-0.5, rate=0.25)  # LO 0.2 short of tune\n"
    ">>> t = np.arange(4096)\n"
    ">>> x = np.cos(2 * np.pi * 0.1 * t).astype(np.float32)\n"
    ">>> y = ddcr.execute_ctrl(x, 0.0, -0.2)     # ctrl completes the tune\n"
    ">>> y.shape\n"
    "(1024,)\n"
    ">>> round(float(abs(y[100:].mean())), 2)    # real tone -> DC, amp 1.0\n"
    "1.0\n" },
  { "execute_ctrl_max_out",
    (PyCFunction)(void *)MatchedDdcrObj_execute_ctrl_max_out,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_max_out(x_len, rate_ctrl) -> int\n"
    "\n"
    "Output samples dp_ddcr_execute_ctrl() needs room for to take a whole\n"
    "block: more than it takes in, when the control asks for it. It serves\n"
    "every block up to that length at this control. On a matched Ddcr, ask\n"
    "again after a call with another control: it can leave a sample whose\n"
    "output the next block gives.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Real input samples of the block.\n"
    "rate_ctrl : float\n"
    "    The rate deviation it gets.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity in samples; 0 for an empty block.\n" },
  { "execute_ctrl_push", (PyCFunction)(void *)MatchedDdcrObj_execute_ctrl_push,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_push(x, rate_ctrl, freq_ctrl, out) -> ndarray\n"
    "\n"
    "Push ONE real input sample; emit whatever outputs it completes.\n"
    "\n"
    "The per-input streaming form of dp_ddcr_execute_ctrl(), for a closed\n"
    "loop. The halfband consumes two inputs per intermediate sample, so\n"
    "every other push does no mixing and emits nothing at all — the LO\n"
    "advances (and its control is applied) once per *intermediate* sample,\n"
    "which is the rate the LO runs at.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    One real float32 input sample.\n"
    "rate_ctrl : float\n"
    "    Rate deviation for this input (terminal-stage rate).\n"
    "freq_ctrl : float\n"
    "    Frequency deviation, cycles/sample at fs_in/2.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer for any emitted samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of outputs written (0, 1, or more).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ddc import Ddcr\n"
    ">>> import numpy as np\n"
    ">>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)\n"
    ">>> x = np.cos(2 * np.pi * 0.1 * np.arange(128)).astype(np.float32)\n"
    ">>> outs = [ddcr.execute_ctrl_push(float(s), 0.0, 0.0) for s in x]\n"
    ">>> int(sum(len(o) for o in outs))  # 128 real inputs, rate 1/4 -> 32\n"
    "32\n"
    ">>> [len(o) for o in outs[:4]]      # halfband: 0 until a strobe\n"
    "[0, 0, 0, 1]\n" },
  { "execute_ctrl_push_max_out",
    (PyCFunction)(void *)MatchedDdcrObj_execute_ctrl_push_max_out,
    METH_VARARGS | METH_KEYWORDS,
    "execute_ctrl_push_max_out(rate_ctrl) -> int\n"
    "\n"
    "Output-buffer size for ONE pushed input.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rate_ctrl : float\n"
    "    The rate deviation it gets.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Output capacity in samples.\n" },
  { "reset", (PyCFunction)MatchedDdcrObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Zero halfband history, LO phase and filter history.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ddc import Ddcr\n"
    ">>> import numpy as np\n"
    ">>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)\n"
    ">>> x = np.ones(64, dtype=np.float32)\n"
    ">>> out = np.empty(64, dtype=np.complex64)\n"
    ">>> y1 = ddcr.execute(x, out).copy()\n"
    ">>> ddcr.reset()\n"
    ">>> y2 = ddcr.execute(x, out)\n"
    ">>> bool(np.array_equal(y1, y2))\n"
    "True\n" },
  { "state_bytes", (PyCFunction)MatchedDdcrObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the MatchedDdcr has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)MatchedDdcrObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the MatchedDdcr has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)MatchedDdcrObj_set_state, METH_O,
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
    "``RuntimeError`` if the MatchedDdcr has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "close", (PyCFunction)MatchedDdcrObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "destroy", (PyCFunction)MatchedDdcrObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)MatchedDdcrObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a MatchedDdcr be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MatchedDdcr\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)MatchedDdcrObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the MatchedDdcr.\n"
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

static PyTypeObject MatchedDdcrObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.ddc.MatchedDdcr",
  .tp_basicsize                           = sizeof (MatchedDdcrObject),
  .tp_dealloc                             = (destructor)MatchedDdcrObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a real-input DDC whose terminal stage IS a matched filter.\n"
    "\n"
    "The matched flavor of DdcR (Python: `MatchedDdcr`), and identical to\n"
    "dp_ddc_create_matched() from the LO onwards — the halfband R2C front end "
    "is\n"
    "a fixed 2:1 integer stage, so the pulse still lands on the cascade's\n"
    "terminal stage and both control ports mean exactly what they mean "
    "there.\n"
    "\n"
    "Note the rate arithmetic the halfband imposes: the cascade behind it "
    "runs\n"
    "at `2*rate`, and this function does that on the caller's behalf, so a\n"
    "caller wanting `m` outputs per symbol still passes the TOTAL `rate =\n"
    "m/sps`. `pulse_sps` is in **output** samples, so the front end does not\n"
    "affect it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "norm_freq : float, default 0.0\n"
    "    Fine NCO frequency at the INTERMEDIATE rate (fs_in/2) — the same\n"
    "    reference dp_ddcr_create() uses.\n"
    "rate : float, default 0.25\n"
    "    Total output/input rate; must be in (0, 0.5).\n"
    "pulse : Literal[\"iandd\", \"rrc\"], default \"rrc\"\n"
    "    The matched-filter pulse. For no matched filter, use the plain "
    "Ddcr.\n"
    "    One of ``\"iandd\"``, ``\"rrc\"``.\n"
    "beta : float, default 0.35\n"
    "    RRC roll-off in `[0, 1]` (ignored for the rectangle).\n"
    "span : int, default 8\n"
    "    One-sided RRC span in symbols (ignored for the rectangle).\n"
    "pulse_sps : float, default 2.0\n"
    "    The pulse's period in **output** samples.\n"
    "num_phases : int, default 1024\n"
    "    Terminal-stage arms; a power of two.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Ddcr: invalid\n"
    "    parameter (need 0 < rate < 0.5, 0 <= beta <= 1, span >= 1, pulse_sps "
    ">\n"
    "    0, num_phases a power of two >= 2)``.\n"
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
    "Examples\n"
    "--------\n"
    ">>> from doppler.ddc import MatchedDdcr\n"
    ">>> rx = MatchedDdcr(norm_freq=-0.6875, rate=2 / 16, pulse=\"rrc\")\n"
    ">>> rx.rate\n"
    "0.125\n",
  .tp_methods = MatchedDdcrObj_methods,
  .tp_getset  = MatchedDdcr_getset,
  .tp_new     = MatchedDdcrObj_new,
  .tp_init    = (initproc)MatchedDdcrObj_init,
};
