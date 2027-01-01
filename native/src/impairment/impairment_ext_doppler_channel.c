/* jm:generated impairment_ext_doppler_channel.c */
/*
 * impairment_ext_doppler_channel.c — DopplerChannel type for the impairment
 * module.
 *
 * Included by impairment_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in impairment_ext_doppler_channel_extra.c.
 * Do NOT compile this file directly — only impairment_ext.c is compiled.
 */
/* ======================================================== */
/* DopplerChannelObject — wraps dp_doppler_channel_state_t *       */
/* ======================================================== */

#include "doppler/doppler_channel/doppler_channel_core.h"

typedef struct
{
  PyObject_HEAD dp_doppler_channel_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} DopplerChannelObject;

static void
DopplerChannelObj_dealloc (DopplerChannelObject *self)
{
  if (self->handle)
    dp_doppler_channel_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DopplerChannelObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DopplerChannelObject *self
      = (DopplerChannelObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DopplerChannelObj_init (DopplerChannelObject *self, PyObject *args,
                        PyObject *kwds)
{
  static char *kwlist[]
      = { "fs", "carrier_hz", "doppler_ppm", "doppler_rate_ppm_s", NULL };
  double fs                 = 1000000.0;
  double carrier_hz         = 0.0;
  double doppler_ppm        = 0.0;
  double doppler_rate_ppm_s = 0.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dddd", kwlist, &fs,
                                    &carrier_hz, &doppler_ppm,
                                    &doppler_rate_ppm_s))
    return -1;
  self->handle = dp_doppler_channel_create (fs, carrier_hz, doppler_ppm,
                                            doppler_rate_ppm_s);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "DopplerChannel: invalid parameter (need fs > 0, a "
                       "time scale 1 + doppler_ppm * 1e-6 > 0, and an "
                       "initial rate 1 / scale the resampler accepts)");
      return -1;
    }
  return 0;
}

static PyObject *
DopplerChannelObj_execute_max_out (DopplerChannelObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_doppler_channel_execute_max_out (self->handle, (size_t)x_len));
}

static PyObject *
DopplerChannelObj_execute (DopplerChannelObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
          return NULL;
        }
      size_t _omax = dp_doppler_channel_execute_max_out (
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
          PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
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
        n_out = dp_doppler_channel_execute (_jm_h, x, x_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_doppler_channel_consumed (_jm_h);
      Py_DECREF (x_arr);
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "DopplerChannel.execute: %zu of %zu input samples were not "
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
                        "DopplerChannel.execute: wrote %zu elements into a "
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
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_doppler_channel_execute_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "DopplerChannel.execute: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_doppler_channel_execute (_jm_h, x, x_len, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_doppler_channel_consumed (_jm_h);
  Py_DECREF (x_arr);
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "DopplerChannel.execute: %zu of %zu input samples were "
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
          "DopplerChannel.execute: wrote %zu elements into a buffer of %zu",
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
DopplerChannelObj_execute_profile_max_out (DopplerChannelObject *self,
                                           PyObject             *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_doppler_channel_execute_profile_max_out (
      self->handle, (size_t)x_len));
}

static PyObject *
DopplerChannelObj_execute_profile (DopplerChannelObject *self, PyObject *args,
                                   PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "ppm", "out", NULL };
  PyObject    *x_obj     = NULL;
  PyObject    *ppm_obj   = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO|O", _kwlist, &x_obj,
                                    &ppm_obj, &out_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  PyArrayObject        *ppm_arr
      = jm_array_arg (ppm_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "ppm");
  if (!ppm_arr)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  const double *ppm     = (const double *)PyArray_DATA (ppm_arr);
  size_t        ppm_len = (size_t)PyArray_SIZE (ppm_arr);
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
          Py_DECREF (ppm_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (x_arr);
          Py_DECREF (ppm_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ppm_arr);
          PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
          return NULL;
        }
      size_t _omax = dp_doppler_channel_execute_profile_max_out (
          self->handle, (size_t)PyArray_SIZE (x_arr));
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ppm_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ppm_arr);
          PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      int64_t         _rc;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        _rc = dp_doppler_channel_execute_profile (_jm_h, x, x_len, ppm,
                                                  ppm_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          Py_DECREF (ppm_arr);
          return NULL;
        }
      size_t _given = (size_t)PyArray_SIZE (x_arr);
      size_t _took  = dp_doppler_channel_consumed (_jm_h);
      Py_DECREF (x_arr);
      Py_DECREF (ppm_arr);
      if (_rc < 0)
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                        "execute_profile refused: x and ppm must be the same "
                        "length and every ppm sample finite and above -5e5",
                        (long long)_rc);
          return NULL;
        }
      size_t n_out = (size_t)_rc;
      if (_took < _given)
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "DopplerChannel.execute_profile: %zu of %zu input samples were "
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
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "DopplerChannel.execute_profile: wrote %zu elements "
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
      Py_DECREF (ppm_arr);
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_doppler_channel_execute_profile_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      Py_DECREF (ppm_arr);
      PyErr_Format (PyExc_OverflowError,
                    "DopplerChannel.execute_profile: output of %zu elements "
                    "is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (x_arr);
      Py_DECREF (ppm_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      Py_DECREF (ppm_arr);
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  int64_t _rc;
  void   *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _rc = dp_doppler_channel_execute_profile (_jm_h, x, x_len, ppm, ppm_len,
                                              _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      Py_DECREF (ppm_arr);
      return NULL;
    }
  size_t _given = (size_t)PyArray_SIZE (x_arr);
  size_t _took  = dp_doppler_channel_consumed (_jm_h);
  Py_DECREF (x_arr);
  Py_DECREF (ppm_arr);
  if (_rc < 0)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "execute_profile refused: x and ppm must be the same "
                    "length and every ppm sample finite and above -5e5",
                    (long long)_rc);
      return NULL;
    }
  size_t n_out = (size_t)_rc;
  if (_took < _given)
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "DopplerChannel.execute_profile: %zu of %zu input samples "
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
      PyErr_Format (PyExc_RuntimeError,
                    "DopplerChannel.execute_profile: wrote %zu elements into "
                    "a buffer of %zu",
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
DopplerChannelObj_reset (DopplerChannelObject *self,
                         PyObject             *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  dp_doppler_channel_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DopplerChannelObj_state_bytes (DopplerChannelObject *self,
                               PyObject             *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_doppler_channel_state_bytes (self->handle));
}

static PyObject *
DopplerChannelObj_get_state (DopplerChannelObject *self,
                             PyObject             *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  size_t    _n = dp_doppler_channel_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_doppler_channel_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
DopplerChannelObj_set_state (DopplerChannelObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_doppler_channel_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_doppler_channel_set_state (self->handle, PyBytes_AS_STRING (arg))
      != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
DopplerChannel_getprop_fs (DopplerChannelObject *self,
                           void                 *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->fs);
}
static PyObject *
DopplerChannel_getprop_carrier_hz (DopplerChannelObject *self,
                                   void                 *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->carrier_hz);
}
static PyObject *
DopplerChannel_getprop_doppler_ppm (DopplerChannelObject *self,
                                    void                 *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->doppler_ppm);
}
static PyObject *
DopplerChannel_getprop_doppler_rate_ppm_s (DopplerChannelObject *self,
                                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->doppler_rate_ppm_s);
}
static PyObject *
DopplerChannel_getprop_elapsed_s (DopplerChannelObject *self,
                                  void                 *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_doppler_channel_get_elapsed_s (self->handle));
}
static PyObject *
DopplerChannel_getprop_delay_samples (DopplerChannelObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_doppler_channel_get_delay_samples (self->handle));
}
static PyObject *
DopplerChannel_getprop_offset_hz (DopplerChannelObject *self,
                                  void                 *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DopplerChannel is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_doppler_channel_get_offset_hz (self->handle));
}

static PyGetSetDef DopplerChannel_getset[] = {
  { "fs", (getter)DopplerChannel_getprop_fs, NULL,
    "receive sample rate, Hz (config)\n", NULL },
  { "carrier_hz", (getter)DopplerChannel_getprop_carrier_hz, NULL,
    "RF carrier fc, Hz — drives the offset (config; 0 = clocks only)\n",
    NULL },
  { "doppler_ppm", (getter)DopplerChannel_getprop_doppler_ppm, NULL,
    "d0, ppm of nominal (config)\n", NULL },
  { "doppler_rate_ppm_s", (getter)DopplerChannel_getprop_doppler_rate_ppm_s,
    NULL, "d-dot, ppm/s (config)\n", NULL },
  { "elapsed_s", (getter)DopplerChannel_getprop_elapsed_s, NULL,
    "Receive time in seconds consumed so far, the `t` every Doppler quantity "
    "is evaluated at. Advances by `n/fs` per `execute(x)` call and is zeroed "
    "by `reset()`.\n",
    NULL },
  { "delay_samples", (getter)DopplerChannel_getprop_delay_samples, NULL,
    "The resampler's group delay in samples (10.5 for the built-in bank), "
    "constant and in addition to the dilation: output `k` at receive time `t "
    "= k/fs` carries the input at `t + excess(t) - delay_samples/fs`. A "
    "receiver started at the input's phase is this far from the peak.\n",
    NULL },
  { "offset_hz", (getter)DopplerChannel_getprop_offset_hz, NULL,
    "Instantaneous carrier offset `fc * d(t)` in Hz at the current "
    "`elapsed_s` -- the frequency a receiver would have to tune out right "
    "now. Read-only diagnostic; with a non-zero `doppler_rate_ppm_s` it ramps "
    "as the stream advances.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
DopplerChannelObj_destroy (DopplerChannelObject *self,
                           PyObject             *Py_UNUSED (ignored))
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
      dp_doppler_channel_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
DopplerChannelObj_enter (DopplerChannelObject *self,
                         PyObject             *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DopplerChannelObj_exit (DopplerChannelObject *self, PyObject *args)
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
      dp_doppler_channel_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef DopplerChannelObj_methods[] = {

  { "execute", (PyCFunction)(void *)DopplerChannelObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, out) -> ndarray\n"
    "\n"
    "Apply clock Doppler to a block of complex baseband.\n"
    "\n"
    "Resamples x by `1/(1+d(t))` and multiplies the result by the coherent\n"
    "carrier `exp(j*2*pi*fc*excess(t))`. State persists across calls, so\n"
    "feeding a stream in blocks of any length gives the same samples as one\n"
    "large call.\n"
    "\n"
    "Output length is approximately `x_len/(1+d)` and varies by a sample\n"
    "from call to call as the fractional resampling accumulator crosses —\n"
    "that variation is the dilation itself, not a defect.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input block.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Samples written to out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.impairment import DopplerChannel\n"
    ">>> ch = DopplerChannel(fs=1e6, carrier_hz=2.5e9, doppler_ppm=20.0)\n"
    ">>> y = ch.execute(np.ones(1000, dtype=np.complex64))\n"
    ">>> y.shape                   # 20 ppm is 0.02 samples over this block\n"
    "(1000,)\n"
    ">>> round(ch.offset_hz, 1)    # fc * d = 2.5e9 * 20e-6, in Hz\n"
    "50000.0\n" },
  { "execute_max_out", (PyCFunction)DopplerChannelObj_execute_max_out,
    METH_VARARGS,
    "execute_max_out(x_len) -> int\n"
    "\n"
    "The room the next execute() call needs in its output buffer.\n"
    "\n"
    "A closing range (positive Doppler) gives fewer samples than it takes,\n"
    "an opening one gives more: x_len samples at a time-base scale of `1+d`\n"
    "come out as about `x_len/(1+d)`. The answer uses the smallest scale\n"
    "over the x_len samples that come next, so it also holds while\n"
    "`doppler_rate_ppm_s` moves the Doppler through the call. With a ramp\n"
    "the answer changes as the stream advances: ask again before each call.\n"
    "Without one it holds for every call of up to x_len samples.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples the next execute() call will get.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Samples to allocate, 0 for an x_len of 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.impairment import DopplerChannel\n"
    ">>> ch = DopplerChannel(fs=1e6, doppler_ppm=-1000.0)\n"
    ">>> x = np.ones(300_000, dtype=np.complex64)\n"
    ">>> len(ch.execute(x)), ch.execute_max_out(len(x))\n"
    "(300301, 300302)\n" },
  { "execute_profile", (PyCFunction)(void *)DopplerChannelObj_execute_profile,
    METH_VARARGS | METH_KEYWORDS,
    "execute_profile(x, ppm, out) -> ndarray\n"
    "\n"
    "Apply a per-sample Doppler PROFILE to a block of complex baseband.\n"
    "\n"
    "The array form of dp_doppler_channel_execute(): instead of the\n"
    "create-time `(doppler_ppm, doppler_rate_ppm_s)` closed form -- a\n"
    "straight line, which a real pass is not -- the Doppler is supplied as\n"
    "one value per INPUT sample. The length contract is the one\n"
    "`dp_resamp_execute_ctrl()` underneath already has (`ctrl` parallel to\n"
    "`in`), so a profile is handed to the resampler rather than reduced to\n"
    "fit it.\n"
    "\n"
    "**The profile is ABSOLUTE.** `ppm[i]` is the total instantaneous\n"
    "Doppler at input sample `i`; the create-time scalars do not add to it.\n"
    "They cancel exactly rather than by convention: the resampler's rate is\n"
    "`base + ctrl`, and this fills `ctrl = ratio(ppm[i]) - base` with the\n"
    "same `base` it was built with. Creating with zeros and supplying a\n"
    "profile is the ordinary use.\n"
    "\n"
    "**The carrier is read off the resampler, not integrated beside it.**\n"
    "The excess delay at output `k` is `(p_k - k + 1)/fs`, where `p_k` is\n"
    "the input position the resampler's own accumulator reports for that\n"
    "output (dp_resamp_execute_ctrl_pos()). So the carrier\n"
    "`exp(j*2*pi*fc*excess)` is derived from the dilation the resampler\n"
    "actually performed:\n"
    "\n"
    "- It cannot disagree with the dilation, and there is no second\n"
    "  accumulator to drift from the first.\n"
    "- It cannot depend on how the stream was chunked: nothing here maps a\n"
    "  profile index to an output index, which is what made the first\n"
    "  attempt at this (reverted) chunk-dependent. Output `k` has the\n"
    "  carrier of the position it was interpolated at, whatever call it fell\n"
    "  in.\n"
    "- It has no cancellation: the integer part of `p_k - k` is exact, and\n"
    "  only a fraction below one input sample is floating point.\n"
    "\n"
    "Mixing the two calls on one stream is permitted and coherent -- both\n"
    "advance the same clocks -- and dp_doppler_channel_get_offset_hz()\n"
    "reports whichever drove the most recent call: the profile's last value\n"
    "after this, the closed form again after the next\n"
    "dp_doppler_channel_execute(). The profile is in the serialized state\n"
    "(layout version 2) only as that last value; the carrier needs none.\n"
    "\n"
    "A sign change mid-record is the point: no `(doppler_ppm,\n"
    "doppler_rate_ppm_s)` pair produces it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input CF32 samples, x_len of them.\n"
    "ppm : npt.NDArray[np.float64]\n"
    "    Doppler in ppm, parallel to x.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Samples written (>= 0); in Python, the array's length. A refused\n"
    "    call writes nothing, leaves the clocks alone and returns\n"
    "    DP_ERR_INVALID (negative), so a refusal is never mistaken for an\n"
    "    empty answer: 0 is a valid result (a one-sample call returns it\n"
    "    about half the time at +1e6 ppm). Refused: a NULL pointer, a\n"
    "    ppm_len that differs from x_len, or a profile sample that is\n"
    "    non-finite or below -5e5 ppm (a scale under 1/2: past the 2x\n"
    "    expansion the output is sized for, and at -1e6 ppm time stops,\n"
    "    which create() already refuses for the scalar). Also refused: a\n"
    "    max_out too large to size the position scratch (`max_out * sizeof\n"
    "    (double)` overflows a `size_t`, i.e. above `SIZE_MAX / 8`), which\n"
    "    no real buffer can be. All checked BEFORE any output is produced,\n"
    "    so a bad call writes nothing rather than a valid prefix: elapsed_s\n"
    "    is unchanged and dp_doppler_channel_consumed() reads 0.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``execute_profile refused: x and ppm must be the same length and\n"
    "    every ppm sample finite and above -5e5``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.impairment import DopplerChannel\n"
    ">>> ch = DopplerChannel(fs=1e6, carrier_hz=2.5e9)\n"
    ">>> n = 1000\n"
    ">>> ppm = np.where(np.arange(n) < n // 2, 20.0, -20.0)\n"
    ">>> y = ch.execute_profile(np.ones(n, dtype=np.complex64), ppm)\n"
    ">>> y.shape          # closing then opening: the record STRETCHES "
    "overall\n"
    "(1001,)\n"
    ">>> round(ch.offset_hz, 1)   # fc * d at the last profile sample\n"
    "-50000.0\n" },
  { "execute_profile_max_out",
    (PyCFunction)DopplerChannelObj_execute_profile_max_out, METH_VARARGS,
    "execute_profile_max_out(x_len) -> int\n"
    "\n"
    "The BINDING's output bound for execute_profile() (jm pass_capacity).\n"
    "\n"
    "The generated binding knows the INPUT LENGTH n -- it passes it -- but\n"
    "has not looked at the profile array, so it knows how many samples go in\n"
    "and not how far they dilate. With the profile unseen there is no exact\n"
    "answer: the bound scales n by a floor on the scale and the kernel\n"
    "clamps to the caller's real capacity, as\n"
    "`Resampler_execute_ctrl_max_out` does for its equally arbitrary `ctrl`.\n"
    "The floor allows a 2x expansion, i.e. a Doppler of -500000 ppm -- half\n"
    "the speed of light closing, six orders of magnitude past any geometry\n"
    "this object models.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The capacity the binding allocates.\n" },
  { "reset", (PyCFunction)DopplerChannelObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Reset DopplerChannel to its post-create state.\n"
    "\n"
    "Zeroes both sample clocks (so `elapsed_s` and the carrier phase restart\n"
    "at zero) and clears the resampler's delay line and fractional\n"
    "accumulator. The configured\n"
    "`fs`/`carrier_hz`/`doppler_ppm`/`doppler_rate_ppm_s` are kept.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.impairment import DopplerChannel\n"
    ">>> ch = DopplerChannel(fs=1e6, carrier_hz=2.5e9, doppler_ppm=20.0)\n"
    ">>> _ = ch.execute(np.ones(1000, dtype=np.complex64))\n"
    ">>> round(ch.elapsed_s, 6)    # receive time consumed: 1000 / 1e6\n"
    "0.001\n"
    ">>> ch.reset()                # both sample clocks back to zero\n"
    ">>> ch.elapsed_s\n"
    "0.0\n" },
  { "state_bytes", (PyCFunction)DopplerChannelObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the DopplerChannel has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)DopplerChannelObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the DopplerChannel has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)DopplerChannelObj_set_state, METH_O,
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
    "``RuntimeError`` if the DopplerChannel has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)DopplerChannelObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)DopplerChannelObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a DopplerChannel be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "DopplerChannel\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DopplerChannelObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the DopplerChannel.\n"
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

static PyTypeObject DopplerChannelObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name
  = "doppler.impairment.DopplerChannel",
  .tp_basicsize = sizeof (DopplerChannelObject),
  .tp_dealloc   = (destructor)DopplerChannelObj_dealloc,
  .tp_flags     = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "DopplerChannel component.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fs : float, default 1000000.0\n"
    "    fs constructor parameter.\n"
    "carrier_hz : float, default 0.0\n"
    "    carrier_hz constructor parameter.\n"
    "doppler_ppm : float, default 0.0\n"
    "    doppler_ppm constructor parameter.\n"
    "doppler_rate_ppm_s : float, default 0.0\n"
    "    doppler_rate_ppm_s constructor parameter.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``DopplerChannel:\n"
    "    invalid parameter (need fs > 0, a time scale 1 + doppler_ppm * 1e-6 "
    ">\n"
    "    0, and an initial rate 1 / scale the resampler accepts)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.impairment import DopplerChannel\n"
    ">>> obj = DopplerChannel()\n",
  .tp_methods = DopplerChannelObj_methods,
  .tp_getset  = DopplerChannel_getset,
  .tp_new     = DopplerChannelObj_new,
  .tp_init    = (initproc)DopplerChannelObj_init,
};
