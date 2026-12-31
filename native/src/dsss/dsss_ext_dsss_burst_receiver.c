/* jm:generated dsss_ext_dsss_burst_receiver.c */
/*
 * dsss_ext_dsss_burst_receiver.c — DsssBurstReceiver type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_dsss_burst_receiver_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* DsssBurstReceiverObject — wraps dp_dsss_burst_receiver_state_t *       */
/* ======================================================== */

#include "doppler/dsss_burst_receiver/dsss_burst_receiver_core.h"

typedef struct
{
  PyObject_HEAD dp_dsss_burst_receiver_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_frame_owner;
} DsssBurstReceiverObject;

static void
DsssBurstReceiverObj_dealloc (DsssBurstReceiverObject *self)
{
  if (self->handle)
    dp_dsss_burst_receiver_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_frame_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DsssBurstReceiverObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DsssBurstReceiverObject *self
      = (DsssBurstReceiverObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DsssBurstReceiverObj_init (DsssBurstReceiverObject *self, PyObject *args,
                           PyObject *kwds)
{
  static char *kwlist[]
      = { "acq_code",     "data_code", "frame",      "reps",
          "spc",          "chip_rate", "cn0_dbhz",   "doppler_uncertainty",
          "pfa",          "pd",        "carrier_hz", "max_rate",
          "est_segments", NULL };
  PyObject          *acq_code_obj        = NULL;
  PyObject          *data_code_obj       = NULL;
  PyObject          *frame_obj           = NULL;
  PyObject          *reps_obj            = NULL;
  unsigned long long reps_raw            = 5;
  PyObject          *spc_obj             = NULL;
  unsigned long long spc_raw             = 4;
  double             chip_rate           = 1000000.0;
  double             cn0_dbhz            = DP_CORRELATOR_CN0_NONE;
  double             doppler_uncertainty = 0.0;
  double             pfa                 = 1e-3;
  double             pd                  = 0.9;
  double             carrier_hz          = 0.0;
  double             max_rate            = 0.0;
  PyObject          *est_segments_obj    = NULL;
  unsigned long long est_segments_raw    = 10;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOO|OOdddddddO", kwlist,
                                    &acq_code_obj, &data_code_obj, &frame_obj,
                                    &reps_obj, &spc_obj, &chip_rate, &cn0_dbhz,
                                    &doppler_uncertainty, &pfa, &pd,
                                    &carrier_hz, &max_rate, &est_segments_obj))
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
  if (reps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (reps_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      reps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((reps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || reps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "reps: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t reps = (size_t)reps_raw;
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
  size_t         est_segments = (size_t)est_segments_raw;
  PyArrayObject *acq_code_arr = jm_array_arg_hint (
      acq_code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "acq_code",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!acq_code_arr)
    {
      return -1;
    }
  size_t         acq_code_len  = (size_t)PyArray_SIZE (acq_code_arr);
  PyArrayObject *data_code_arr = jm_array_arg_hint (
      data_code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "data_code",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!data_code_arr)
    {
      Py_DECREF (acq_code_arr);
      return -1;
    }
  size_t data_code_len = (size_t)PyArray_SIZE (data_code_arr);
  self->handle         = dp_dsss_burst_receiver_create_frame (
      (const uint8_t *)PyArray_DATA (acq_code_arr), acq_code_len,
      (const uint8_t *)PyArray_DATA (data_code_arr), data_code_len, frame,
      reps, spc, chip_rate, cn0_dbhz, doppler_uncertainty, pfa, pd, carrier_hz,
      max_rate, est_segments);
  Py_DECREF (acq_code_arr);
  Py_DECREF (data_code_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "DsssBurstReceiver: invalid parameter (need non-empty "
                       "acq_code/data_code, reps >= 1, spc >= 1, chip_rate > "
                       "0, cn0_dbhz finite or NaN, 0 < pfa < 1, 0 < pd < 1, "
                       "and carrier_hz 0 or above the Doppler range "
                       "searched) or a frame description whose first field "
                       "is not known bits (empty, derived by a stage, a data "
                       "field, covered by a stage, or named \"preamble\"), "
                       "or whose stages emit a new stream (a convolutional "
                       "code)");
      return -1;
    }
  return 0;
}

static PyObject *
DsssBurstReceiverObj_push_max_out (DsssBurstReceiverObject *self,
                                   PyObject                *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_dsss_burst_receiver_push_max_out (self->handle, (size_t)x_len));
}

static PyObject *
DsssBurstReceiverObj_push (DsssBurstReceiverObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError,
                           "DsssBurstReceiver is destroyed");
          return NULL;
        }
      size_t _omax = dp_dsss_burst_receiver_push_max_out (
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
                           "DsssBurstReceiver is destroyed");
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
        n_out = dp_dsss_burst_receiver_push (_jm_h, x, x_len, _ng0, _cap);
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
          PyErr_Format (PyExc_RuntimeError,
                        "DsssBurstReceiver.push: wrote %zu elements into a "
                        "buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_dsss_burst_receiver_push_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "DsssBurstReceiver.push: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_dsss_burst_receiver_push (_jm_h, x, x_len, _d0, _cap);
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
          "DsssBurstReceiver.push: wrote %zu elements into a buffer of %zu",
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
DsssBurstReceiverObj_llrs_max_out (DsssBurstReceiverObject *self,
                                   PyObject                *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_dsss_burst_receiver_llrs_max_out (self->handle, (size_t)n));
}

static PyObject *
DsssBurstReceiverObj_llrs (DsssBurstReceiverObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError,
                           "DsssBurstReceiver is destroyed");
          return NULL;
        }
      size_t _omax
          = dp_dsss_burst_receiver_llrs_max_out (self->handle, (size_t)n);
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
                           "DsssBurstReceiver is destroyed");
          return NULL;
        }
      size_t n_out = dp_dsss_burst_receiver_llrs (
          self->handle, (size_t)n, (float *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "DsssBurstReceiver.llrs: wrote %zu elements into a "
                        "buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_dsss_burst_receiver_llrs_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "DsssBurstReceiver.llrs: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_dsss_burst_receiver_llrs (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "DsssBurstReceiver.llrs: wrote %zu elements into a buffer of %zu",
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
DsssBurstReceiverObj_events_max_out (DsssBurstReceiverObject *self,
                                     PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_dsss_burst_receiver_events_max_out (self->handle));
}

static PyArray_Descr *DsssBurstReceiverObj_events_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
DsssBurstReceiverObj_events_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (DsssBurstReceiverObj_events_dtype)
    {
      Py_INCREF (DsssBurstReceiverObj_events_dtype);
      return DsssBurstReceiverObj_events_dtype;
    }
  names = Py_BuildValue ("[ssssssssssssss]", "preamble_start",
                         "doppler_hz_est", "doppler_res_hz", "cn0_dbhz_est",
                         "est_freq_hz", "est_rate_hz", "demod_cn0_dbhz",
                         "demod_timing_chips", "frame_valid", "checked",
                         "units", "ok", "corrected", "symbols");
  if (!names)
    goto done;
  formats = PyList_New (14);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 4, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 5, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 6, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 7, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 8, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  PyList_SET_ITEM (formats, 9, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 10,
                   (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 11,
                   (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 12,
                   (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 13,
                   (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  offsets = Py_BuildValue (
      "[nnnnnnnnnnnnnn]",
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, preamble_start),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, doppler_hz_est),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, doppler_res_hz),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, cn0_dbhz_est),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, est_freq_hz),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, est_rate_hz),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, demod_cn0_dbhz),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, demod_timing_chips),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, frame_valid),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, checked),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, units),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, ok),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, corrected),
      (Py_ssize_t)offsetof (dp_dsss_br_event_t, symbols));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_dsss_br_event_t));
  if (!spec)
    goto done;
  /* numpy.record as the row type: rows[0].name reads a field as
     rows[0]["name"] does. The layout is unchanged. */
  numpy = PyImport_ImportModule ("numpy");
  if (!numpy)
    goto done;
  record = PyObject_GetAttrString (numpy, "record");
  if (!record)
    goto done;
  pair = PyTuple_Pack (2, record, spec);
  if (!pair)
    goto done;
  if (!PyArray_DescrConverter (pair, &out))
    out = NULL;
done:
  Py_XDECREF (pair);
  Py_XDECREF (record);
  Py_XDECREF (numpy);
  Py_XDECREF (names);
  Py_XDECREF (formats);
  Py_XDECREF (offsets);
  Py_XDECREF (spec);
  if (out)
    {
      DsssBurstReceiverObj_events_dtype = out;
      Py_INCREF (DsssBurstReceiverObj_events_dtype);
    }
  return out;
}

static PyObject *
DsssBurstReceiverObj_events (DsssBurstReceiverObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact record dtype AND C-contiguity. Compared with
       * EquivTypes against the generated descr: a structured array's type
       * num is NPY_VOID, so a scalar enum cannot say what layout is
       * wanted, and coercing to one would silently reinterpret the
       * caller's buffer. */
      {
        PyArray_Descr *_want = DsssBurstReceiverObj_events_get_dtype ();
        if (!_want)
          {
            return NULL;
          }
        if (!PyArray_Check (out_obj)
            || !PyArray_EquivTypes (PyArray_DESCR ((PyArrayObject *)out_obj),
                                    _want)
            || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
            || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
          {
            PyErr_Format (
                PyExc_TypeError,
                "out must be a writable, C-contiguous ndarray of"
                " dtype %R, not %R",
                _want,
                PyArray_Check (out_obj)
                    ? (PyObject *)PyArray_DESCR ((PyArrayObject *)out_obj)
                    : Py_None);
            Py_DECREF (_want);
            return NULL;
          }
        Py_DECREF (_want);
      }
      PyArrayObject *out_arr = (PyArrayObject *)out_obj;
      Py_INCREF (out_arr);
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError,
                           "DsssBurstReceiver is destroyed");
          return NULL;
        }
      size_t _omax    = dp_dsss_burst_receiver_events_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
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
                           "DsssBurstReceiver is destroyed");
          return NULL;
        }
      size_t n_out = dp_dsss_burst_receiver_events (
          self->handle, (size_t)n,
          (dp_dsss_br_event_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "DsssBurstReceiver.events: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = DsssBurstReceiverObj_events_get_dtype ();
      if (!_vdescr)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      PyObject *_oview
          = PyArray_NewFromDescr (&PyArray_Type, _vdescr, 1, &_odim, NULL,
                                  PyArray_DATA (out_arr), 0, NULL);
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
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_dsss_burst_receiver_events_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "DsssBurstReceiver.events: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = DsssBurstReceiverObj_events_get_dtype ();
  if (!_descr)
    {
      return NULL;
    }
  PyObject *arr0 = PyArray_NewFromDescr (&PyArray_Type, _descr, 1, &_adim,
                                         NULL, NULL, 0, NULL);
  if (!arr0)
    {
      return NULL;
    }
  dp_dsss_br_event_t *_d0
      = (dp_dsss_br_event_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_dsss_burst_receiver_events (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "DsssBurstReceiver.events: wrote %zu elements into a buffer of %zu",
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
DsssBurstReceiverObj_configure_search_raw (DsssBurstReceiverObject *self,
                                           PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[]        = { "doppler_bins", "n_noncoh", NULL };
  PyObject          *doppler_bins_obj = NULL;
  unsigned long long doppler_bins_raw = 0ULL;
  PyObject          *n_noncoh_obj     = NULL;
  unsigned long long n_noncoh_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist,
                                    &doppler_bins_obj, &n_noncoh_obj))
    return NULL;
  if (doppler_bins_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (doppler_bins_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      doppler_bins_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((doppler_bins_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || doppler_bins_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "doppler_bins: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t doppler_bins = (size_t)doppler_bins_raw;
  if (n_noncoh_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_noncoh_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_noncoh_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_noncoh_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_noncoh_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_noncoh: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n_noncoh = (size_t)n_noncoh_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_dsss_burst_receiver_configure_search_raw (
      self->handle, doppler_bins, n_noncoh);
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INVALID:
          PyErr_SetString (
              PyExc_ValueError,
              "configure_search_raw: doppler_bins must lie in 1..reps, "
              "n_noncoh in "
              "1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent "
              "looks "
              "(n_noncoh > 1) need rate_hypotheses 1; and n_noncoh x "
              "doppler_bins "
              "must not exceed the code periods refine reaches back (k_lo)");
          return NULL;
        case DP_ERR_MEMORY:
          PyErr_SetString (
              PyExc_MemoryError,
              "configure_search_raw: rebuilding the engine's grid could not "
              "allocate; the engine keeps its prior grid");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "configure_search_raw failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DsssBurstReceiverObj_reset (DsssBurstReceiverObject *self,
                            PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  dp_dsss_burst_receiver_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DsssBurstReceiverObj_state_bytes (DsssBurstReceiverObject *self,
                                  PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_dsss_burst_receiver_state_bytes (self->handle));
}

static PyObject *
DsssBurstReceiverObj_get_state (DsssBurstReceiverObject *self,
                                PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  size_t    _n = dp_dsss_burst_receiver_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_dsss_burst_receiver_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
DsssBurstReceiverObj_set_state (DsssBurstReceiverObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_dsss_burst_receiver_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_dsss_burst_receiver_set_state (self->handle, PyBytes_AS_STRING (arg))
      != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
DsssBurstReceiver_getprop_preamble_start (DsssBurstReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_preamble_start (
          self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_doppler_hz_est (DsssBurstReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_doppler_hz_est (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_doppler_res_hz (DsssBurstReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_doppler_res_hz (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_cn0_dbhz_est (DsssBurstReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_cn0_dbhz_est (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_est_freq_hz (DsssBurstReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_est_freq_hz (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_est_rate_hz (DsssBurstReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_est_rate_hz (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_demod_cn0_dbhz (DsssBurstReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_demod_cn0_dbhz (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_demod_timing_chips (DsssBurstReceiverObject *self,
                                              void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_dsss_burst_receiver_get_demod_timing_chips (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_frame_valid (DsssBurstReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyBool_FromLong (
      (long)(dp_dsss_burst_receiver_get_frame_valid (self->handle)));
}
static PyObject *
DsssBurstReceiver_getprop_min_gap (DsssBurstReceiverObject *self,
                                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_min_gap (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_refine_span (DsssBurstReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_refine_span (
          self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_retain_span (DsssBurstReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_retain_span (
          self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_pending (DsssBurstReceiverObject *self,
                                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_pending (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_dropped (DsssBurstReceiverObject *self,
                                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_dropped (self->handle));
}
static PyObject *
DsssBurstReceiver_getprop_n_bursts (DsssBurstReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssBurstReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_burst_receiver_get_n_bursts (self->handle));
}

static PyGetSetDef DsssBurstReceiver_getset[] = {
  { "preamble_start", (getter)DsssBurstReceiver_getprop_preamble_start, NULL,
    "Stream-absolute preamble start of the most recent burst, samples.\n",
    NULL },
  { "doppler_hz_est", (getter)DsssBurstReceiver_getprop_doppler_hz_est, NULL,
    "Signed coarse Doppler of the most recent burst, from acquisition.\n",
    NULL },
  { "doppler_res_hz", (getter)DsssBurstReceiver_getprop_doppler_res_hz, NULL,
    "Width of the coarse Doppler estimate (acquisition's bin), Hz.\n", NULL },
  { "cn0_dbhz_est", (getter)DsssBurstReceiver_getprop_cn0_dbhz_est, NULL,
    "Acquisition's C/N0 estimate for the most recent burst.\n", NULL },
  { "est_freq_hz", (getter)DsssBurstReceiver_getprop_est_freq_hz, NULL,
    "The demodulator's residual-frequency estimate, most recent burst.\n",
    NULL },
  { "est_rate_hz", (getter)DsssBurstReceiver_getprop_est_rate_hz, NULL,
    "The demodulator's Doppler-rate estimate, most recent burst.\n", NULL },
  { "demod_cn0_dbhz", (getter)DsssBurstReceiver_getprop_demod_cn0_dbhz, NULL,
    "The demodulator's C/N0 for the last completed burst, dB-Hz, referred to "
    "the CHANNEL: measured on the decoded symbols and corrected for the "
    "sub-chip start error `demod_timing_chips` reports. Distinct from "
    "`cn0_dbhz_est`, which is ACQUISITION's saturating lower bound from the "
    "hit; this one is a measurement, and the two are named for their stage "
    "rather than by word order so they cannot be confused. Replaces "
    "`est_snr_db`, which was never an SNR (doppler#1304).\n",
    NULL },
  { "demod_timing_chips", (getter)DsssBurstReceiver_getprop_demod_timing_chips,
    NULL,
    "Burst-start error the demodulator measured on the last completed burst, "
    "in chips, signed. Whole samples were removed before despreading; the "
    "remaining fraction of a sample is what `demod_cn0_dbhz` is corrected "
    "for. Acquisition resolves a start to one SAMPLE, so a non-zero residual "
    "here is structural.\n",
    NULL },
  { "frame_valid", (getter)DsssBurstReceiver_getprop_frame_valid, NULL,
    "Whether the most recent window's frame passed its check: the verdict of "
    "the frame's own `check()`, with a randomizer undone and a codeword "
    "repaired where it can be. The verdict that decides whether the window "
    "OWNS its span: a failed window is given back to the capture (`release`), "
    "so a decoy ahead of a real burst cannot swallow it (doppler#1181). A "
    "frame with nothing to check is never valid: its bits are still returned, "
    "and every window is released (doppler#1769). Per burst, read "
    "`events()['frame_valid']`.\n",
    NULL },
  { "min_gap", (getter)DsssBurstReceiver_getprop_min_gap, NULL,
    "Dead air to leave BETWEEN bursts, in samples — edge to edge.\n"
    "\n"
    "The number a caller placing bursts actually wants, derived by the "
    "capture\n"
    "rather than left as a rule to apply: `refine_span + reps*code_period -\n"
    "burst_len`, floored at zero. With `carrier_hz` set a burst's length "
    "moves with\n"
    "its Doppler, and the gap grows by the few samples between the longest "
    "and the\n"
    "shortest burst in the range searched. Bursts spaced by exactly this all "
    "decode:\n"
    "measured at a 255-chip code, `reps=5`, `spc=2` over 40 lead offsets, "
    "every\n"
    "burst at its exact sample (doppler#1514). It is a guarantee, not the "
    "edge:\n"
    "at that geometry bursts an eighth of it apart decode too "
    "(doppler#1530).\n",
    NULL },
  { "refine_span", (getter)DsssBurstReceiver_getprop_refine_span, NULL,
    "Coalescing window, in samples -- the reach over which two detections\n"
    "are ONE preamble.\n"
    "\n"
    "Both sides of that test are burst STARTS (resolved code epochs), so "
    "this\n"
    "bounds start-to-start separation, NOT the dead air between bursts: the "
    "two\n"
    "differ by a whole burst plus the detection lag. **Read `min_gap` for "
    "the\n"
    "gap to leave**; it is derived from this reach (doppler#1172). How much "
    "the\n"
    "reach matters depends on the burst: at a 255-chip code, `reps=5`, "
    "`spc=2`\n"
    "it is 12240 samples, and 8316-sample bursts with 600 samples of dead "
    "air\n"
    "between them (against the 3924 `min_gap` asks for) decode 2 of 7; the "
    "same\n"
    "code with a 2053-symbol frame gives 261228-sample bursts, 21.3x the "
    "reach,\n"
    "and every spacing down to zero dead air decodes 7 of 7 (doppler#1085).\n",
    NULL },
  { "retain_span", (getter)DsssBurstReceiver_getprop_retain_span, NULL,
    "History kept per anchor, in samples -- the MINIMUM TRAILING CONTEXT.\n"
    "\n"
    "`refine_span` plus one whole burst, the longest the Doppler search can "
    "find\n"
    "when `carrier_hz` is set. A burst closer than this to the end of\n"
    "what has been pushed is held rather than emitted, because refine cannot "
    "yet\n"
    "see the samples it needs. Feed at least this many more, or the last "
    "burst of\n"
    "a capture never comes out. At the geometry above the boundary is sharp: "
    "20500\n"
    "trailing samples against a `retain_span` of 20556 loses the burst.\n",
    NULL },
  { "pending", (getter)DsssBurstReceiver_getprop_pending, NULL,
    "Detections held because their burst window has not fully arrived.\n"
    "\n"
    "`push()` emits nothing for these on purpose -- a burst is returned when "
    "it\n"
    "is complete, not when it is guessed at. Feed more samples and it comes "
    "out\n"
    "bit-exact, wherever the split fell.\n"
    "\n"
    "Read it at the END of a stream. A caller closing a file or a socket "
    "while\n"
    "this is non-zero is discarding a burst that would have decoded, and "
    "nothing\n"
    "else distinguishes that from an empty capture: `dropped` counts "
    "look-back\n"
    "abandoned with a burst, `n_bursts` counts what was demodulated, and a\n"
    "truncated burst is neither.\n",
    NULL },
  { "dropped", (getter)DsssBurstReceiver_getprop_dropped, NULL,
    "Samples of look-back the capture discarded while a queued burst still "
    "needed them -- never refused input, which push() does not do. A LOST "
    "BURST, not a statistic -- a lifetime count that survives reset().\n",
    NULL },
  { "n_bursts", (getter)DsssBurstReceiver_getprop_n_bursts, NULL,
    "Bursts demodulated over this receiver's lifetime.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
DsssBurstReceiverObj_destroy (DsssBurstReceiverObject *self,
                              PyObject                *Py_UNUSED (ignored))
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
      dp_dsss_burst_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
DsssBurstReceiverObj_enter (DsssBurstReceiverObject *self,
                            PyObject                *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DsssBurstReceiverObj_exit (DsssBurstReceiverObject *self, PyObject *args)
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
      dp_dsss_burst_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef DsssBurstReceiverObj_methods[] = {

  { "push", (PyCFunction)(void *)DsssBurstReceiverObj_push,
    METH_VARARGS | METH_KEYWORDS,
    "push(x, out) -> ndarray\n"
    "\n"
    "Stream raw cf32 samples and get back the FRAME BITS of every burst that "
    "completed. Samples feed the embedded burst search (a Correlator) and are "
    "retained in a history ring; when a detection fires, the refine stage "
    "correlates the whole preamble to recover the exact preamble start -- the "
    "one quantity acquisition structurally cannot report, since its "
    "code_phase is a lag modulo one code period -- and the burst is "
    "demodulated the moment its last sample has arrived. Every sample is "
    "consumed and every burst that completes is returned by the call that "
    "completed it, with frames concatenated: burst i occupies frame_syms bits "
    "starting at i*frame_syms, and events() returns the matching record for "
    "each. The bits are the frame as RECEIVED -- sync word first, every "
    "symbol after it -- because this object stops at decisions: undoing the "
    "frame (a CRC, an outer code, a randomiser) needs its description and is "
    "`wfm.Frame.deframe`'s job. An empty return is normal, not an error: it "
    "means no burst completed in this call. Accepts any block size -- the "
    "history ring is a contiguous window over the stream and is never reset "
    "between bursts, so a payload whose tail falls outside one call is "
    "completed by a later one.\n"
    "\n"
    "Retains x in the history ring and feeds the embedded acquisition. When\n"
    "a detection fires, the refine stage correlates the whole preamble to\n"
    "recover the exact preamble start -- the quantity acquisition\n"
    "structurally cannot report, its code phase being a lag modulo one code\n"
    "period -- and the burst is demodulated once its last sample has\n"
    "arrived.\n"
    "\n"
    "EVERY SAMPLE OF x IS CONSUMED, and every burst that completes is\n"
    "returned by the call that completed it. Payloads are concatenated, so\n"
    "burst `i` occupies `out` from `i*frame_syms`, and `events()` returns\n"
    "the matching record for each. Returning 0 is normal, not an error: it\n"
    "means no burst completed in this call.\n"
    "\n"
    "This is the contract doppler#1008 broke. push() used to return at most\n"
    "one burst per call AND abandon the rest of its input to do it, so a\n"
    "block carrying several bursts lost all but the first -- measured at 6/6\n"
    "decoded with 333-sample blocks against 1/6 with one large one. The\n"
    "history ring is a contiguous window over the stream and is never reset\n"
    "between bursts, so a payload whose tail falls outside one call is\n"
    "completed by a later one.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples (cf32), x_len long.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Payload bits, caller-owned, max_out long.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written to out -- `n_bursts_returned * frame_syms`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssBurstReceiver\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, "
    "np.uint8),\n"
    "...              crc=\"crc16\")     # 13 + 3 + 16 = 32 symbols a burst\n"
    ">>> rx = DsssBurstReceiver(\n"
    "...     rng.integers(0, 2, 31).astype(np.uint8),\n"
    "...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)\n"
    ">>> bits = rx.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> bits.size            # silence carries no burst\n"
    "0\n" },
  { "push_max_out", (PyCFunction)DsssBurstReceiverObj_push_max_out,
    METH_VARARGS,
    "push_max_out(x_len) -> int\n"
    "\n"
    "Max bits push() can write for an input of x_len samples.\n"
    "\n"
    "push() returns EVERY burst it completed, so the bound scales with the\n"
    "input: distinct bursts cannot overlap, so they are at least one window\n"
    "apart, and a push of x_len samples can complete at most\n"
    "`x_len/window_len + 1` of them -- plus every detection already queued\n"
    "from an earlier call, which is `q_cap`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Number of input samples the caller is about to push.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `(x_len/window_len + 1 + q_cap) * frame_syms`.\n" },
  { "llrs", (PyCFunction)(void *)DsssBurstReceiverObj_llrs,
    METH_VARARGS | METH_KEYWORDS,
    "llrs(count=1, out=None) -> ndarray\n"
    "\n"
    "The SOFT bits of every burst the last push() returned, concatenated: "
    "burst i occupies llr[i*frame_syms:(i+1)*frame_syms], in the same order "
    "as push()'s payloads and events()' rows. `mpsk_soft_demap`'s convention "
    "— positive means bit 0, so `L < 0` reproduces exactly the bits push() "
    "returned, which is asserted rather than assumed. Spans the WHOLE frame "
    "rather than the payload alone, because a code covers what its "
    "description says it covers and a decoder needs the bits the code "
    "protects. Scaled by the burst's own noise estimate: a Viterbi is "
    "invariant to a positive scale, but LLRs from different bursts are not "
    "comparable without one. Valid until the next push(), reset() or "
    "set_state().\n"
    "\n"
    "`crealf(sym * derot)` IS the log-likelihood ratio up to a scale, and\n"
    "the demodulator used to compute it, slice it to one bit and free it. A\n"
    "hard decision throws away roughly 2 dB of the coding gain a soft-input\n"
    "decoder exists to deliver (`mpsk_soft_demap`'s own docstring), which is\n"
    "what makes a coded burst worth coding.\n"
    "\n"
    "Concatenated the same way push()'s payloads are, one row of\n"
    "`frame_syms` per burst: burst i starts at `i * frame_syms`, in the\n"
    "order events() reports. The convention is `mpsk_soft_demap`'s —\n"
    "positive means bit 0, so `L < 0` reproduces exactly the bits push()\n"
    "returned. Spans the WHOLE frame rather than the payload alone, because\n"
    "a code covers what its description says it covers.\n"
    "\n"
    "Valid until the next push(), reset() or set_state(); deliberately not\n"
    "serialized, for the same reason events() is not: it describes one call.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.float32] | None\n"
    "    Receives the LLRs.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    LLRs written.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssBurstReceiver\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, "
    "np.uint8),\n"
    "...              crc=\"crc16\")     # 13 + 3 + 16 = 32 symbols a burst\n"
    ">>> rx = DsssBurstReceiver(\n"
    "...     rng.integers(0, 2, 31).astype(np.uint8),\n"
    "...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)\n"
    ">>> bits = rx.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> len(bits), len(rx.llrs(rx.llrs_max_out(1)))   # nothing decoded\n"
    "(0, 0)\n" },
  { "llrs_max_out", (PyCFunction)DsssBurstReceiverObj_llrs_max_out,
    METH_VARARGS,
    "llrs_max_out(n) -> int\n"
    "\n"
    "Max LLRs llrs() writes: frame bits x the bursts the last push\n"
    "returned.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Ignored, as in llrs().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    LLRs the last push() produced (`bursts * frame_syms`); 0 after\n"
    "    create, reset() or set_state().\n" },
  { "events", (PyCFunction)(void *)DsssBurstReceiverObj_events,
    METH_VARARGS | METH_KEYWORDS,
    "events(count=1, out=None) -> ndarray\n"
    "\n"
    "The event record for each burst the last push() returned. Row i "
    "describes the frame at bits[i*frame_syms ...] of that push. Valid until "
    "the next push(), reset() or set_state().\n"
    "\n"
    "Row `i` describes the payload at `out[i*frame_syms ...]` of that push.\n"
    "A single push can complete many bursts and each needs its own event, so\n"
    "these are a list rather than the scalar read-backs -- those still exist\n"
    "and still describe the LAST burst, but they cannot speak for the\n"
    "others.\n"
    "\n"
    "`checked`, `units`, `ok`, `corrected` and `symbols` are what the\n"
    "frame's own `check()` counts. With an outer code, `symbols` rises\n"
    "before frames are lost. The bits push() returned are as received, not\n"
    "repaired: `deframe()` gives the repaired ones.\n"
    "\n"
    "Valid until the next push(), reset() or set_state(). Deliberately not\n"
    "serialized: it describes one call, and keeping it out of the blob is\n"
    "what holds state_bytes() to a pure function of configuration.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[Any] | None\n"
    "    Records, caller-owned, max_out long.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    Records written to out -- `min(events_max_out(), max_out)`.\n"
    "\n"
    "    One row per `dp_dsss_br_event_t` record, with fields:\n"
    "\n"
    "    preamble_start : int\n"
    "        Refined stream position of the preamble.\n"
    "    doppler_hz_est : float\n"
    "        Signed coarse Doppler, Hz.\n"
    "    doppler_res_hz : float\n"
    "        Acquisition's native bin width, Hz.\n"
    "    cn0_dbhz_est : float\n"
    "        C/N0 estimate from the hit, dB-Hz.\n"
    "    est_freq_hz : float\n"
    "        Demod's residual-frequency estimate.\n"
    "    est_rate_hz : float\n"
    "        Demod's chirp-rate estimate.\n"
    "    demod_cn0_dbhz : float\n"
    "        Demod's C/N0, dB-Hz, channel-referred.\n"
    "    demod_timing_chips : float\n"
    "        Start error the demod measured, chips.\n"
    "    frame_valid : int\n"
    "        1 when every check in the frame came out good, a repaired "
    "codeword included. 0 when one did not, or the frame has none.\n"
    "    checked : int\n"
    "        stages undone, as FrameCheck has it\n"
    "    units : int\n"
    "        checks made: one a CRC, one a codeword; 0 when nothing in the "
    "frame can be checked\n"
    "    ok : int\n"
    "        checks that came out good\n"
    "    corrected : int\n"
    "        codewords that needed and received repair\n"
    "    symbols : int\n"
    "        symbol errors repaired: margin being spent\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssBurstReceiver\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, "
    "np.uint8),\n"
    "...              crc=\"crc16\")     # 13 + 3 + 16 = 32 symbols a burst\n"
    ">>> rx = DsssBurstReceiver(\n"
    "...     rng.integers(0, 2, 31).astype(np.uint8),\n"
    "...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)\n"
    ">>> bits = rx.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> len(rx.events()) == bits.size // 32   # one record per payload\n"
    "True\n" },
  { "events_max_out", (PyCFunction)DsssBurstReceiverObj_events_max_out,
    METH_NOARGS,
    "events_max_out() -> int\n"
    "\n"
    "Max records events() writes: one per burst the last push() returned.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The number of bursts the most recent push() completed.\n" },
  { "configure_search_raw",
    (PyCFunction)(void *)DsssBurstReceiverObj_configure_search_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_search_raw(doppler_bins, n_noncoh) -> None\n"
    "\n"
    "Pin the embedded burst search (a Correlator)'s search grid directly, "
    "bypassing the auto-sizing -- the escape hatch for a caller who wants a "
    "specific (doppler_bins, n_noncoh). Forwards to the engine unchanged.\n"
    "\n"
    "The escape hatch for a caller who wants a specific (doppler_bins,\n"
    "n_noncoh) rather than the grid the cn0_dbhz/pfa/pd sizing chooses.\n"
    "Forwards to the embedded engine unchanged.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "doppler_bins : int\n"
    "    Coherent depth to pin, in `[1, reps]`.\n"
    "n_noncoh : int\n"
    "    Non-coherent looks to combine.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``DP_ERR_INVALID``. The exception message is\n"
    "    ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh\n"
    "    in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks\n"
    "    (n_noncoh > 1) need rate_hypotheses 1; and n_noncoh x doppler_bins\n"
    "    must not exceed the code periods refine reaches back (k_lo)``.\n"
    "MemoryError\n"
    "    If the C call returns ``DP_ERR_MEMORY``. The exception message is\n"
    "    ``configure_search_raw: rebuilding the engine's grid could not\n"
    "    allocate; the engine keeps its prior grid``.\n"
    "ValueError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``configure_search_raw failed``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssBurstReceiver\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, "
    "np.uint8),\n"
    "...              crc=\"crc16\")     # 13 + 3 + 16 = 32 symbols a burst\n"
    ">>> rx = DsssBurstReceiver(\n"
    "...     rng.integers(0, 2, 31).astype(np.uint8),\n"
    "...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)\n"
    ">>> rx.configure_search_raw(doppler_bins=1, n_noncoh=1)\n" },
  { "reset", (PyCFunction)DsssBurstReceiverObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Return to the searching state: resets the embedded acquisition, drops "
    "the history ring's contents and clears every read-back, so a fresh "
    "stream cannot inherit the previous burst's verdict. Construction "
    "parameters are untouched.\n"
    "\n"
    "Resets the embedded acquisition, discards the retained look-back, and\n"
    "clears all the event fields, so a fresh stream cannot inherit the\n"
    "previous burst's verdict. The lifetime counters (`n_bursts`, `dropped`)\n"
    "deliberately survive -- a reset that zeroed them could hide that this\n"
    "receiver had already lost samples. Construction parameters are\n"
    "untouched.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssBurstReceiver\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, "
    "np.uint8),\n"
    "...              crc=\"crc16\")     # 13 + 3 + 16 = 32 symbols a burst\n"
    ">>> rx = DsssBurstReceiver(\n"
    "...     rng.integers(0, 2, 31).astype(np.uint8),\n"
    "...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)\n"
    ">>> _ = rx.push(np.zeros(1024, dtype=np.complex64))\n"
    ">>> rx.reset()\n" },
  { "state_bytes", (PyCFunction)DsssBurstReceiverObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the DsssBurstReceiver has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)DsssBurstReceiverObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the DsssBurstReceiver has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)DsssBurstReceiverObj_set_state, METH_O,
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
    "``RuntimeError`` if the DsssBurstReceiver has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)DsssBurstReceiverObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)DsssBurstReceiverObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a DsssBurstReceiver be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "DsssBurstReceiver\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DsssBurstReceiverObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the DsssBurstReceiver.\n"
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

static PyTypeObject DsssBurstReceiverObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.DsssBurstReceiver",
  .tp_basicsize                           = sizeof (DsssBurstReceiverObject),
  .tp_dealloc = (destructor)DsssBurstReceiverObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Find each burst by its preamble, capture it and demodulate its frame,\n"
    "all behind one push().\n"
    "\n"
    "Give it the preamble and payload spreading codes and the frame "
    "description\n"
    "the transmitter spread (a `Frame` or `FrameDesc`): the frame's first "
    "field\n"
    "is the sync word the receiver correlates for and its layout is the "
    "frame's\n"
    "length, so no length is counted by hand. The description is copied, so "
    "it\n"
    "need not outlive the receiver. A description the receiver cannot use "
    "raises\n"
    "`ValueError` naming the rules. C: this is\n"
    "dp_dsss_burst_receiver_create_desc() without its `why` out-parameter, so "
    "a\n"
    "refusal is a NULL return; call the `_desc` form to be told why.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "acq_code : NDArray[np.uint8]\n"
    "    preamble code, 0/1 chips.\n"
    "data_code : NDArray[np.uint8]\n"
    "    payload spreading code, 0/1 chips.\n"
    "frame : Any\n"
    "    The frame description the transmitter spread (a Frame or a "
    "FrameDesc,\n"
    "    built or not): its first field is the sync word the receiver "
    "correlates\n"
    "    for, and its layout is the frame's length. Copied at construction, "
    "so\n"
    "    it need not outlive the receiver.\n"
    "reps : int, default 5\n"
    "    preamble code repetitions.\n"
    "spc : int, default 4\n"
    "    samples per chip.\n"
    "chip_rate : float, default 1000000.0\n"
    "    chips per second.\n"
    "cn0_dbhz : float, default DP_CORRELATOR_CN0_NONE\n"
    "    design C/N0 for the acquisition, dB-Hz (or NaN).\n"
    "doppler_uncertainty : float, default 0.0\n"
    "    Doppler search half-range, Hz (0 = native, half a cycle a code "
    "period).\n"
    "pfa : float, default 1e-3\n"
    "    false-alarm probability, in (0, 1).\n"
    "pd : float, default 0.9\n"
    "    detection probability, in (0, 1).\n"
    "carrier_hz : float, default 0.0\n"
    "    the RF carrier, Hz: the chip clock then moves with the Doppler "
    "found,\n"
    "    and the window captured for a burst holds the longest one in the "
    "range\n"
    "    searched. 0 = the clock is taken as nominal. Any other value must "
    "be\n"
    "    above the Doppler range searched, which is doppler_uncertainty and "
    "at\n"
    "    least half a cycle a code period.\n"
    "max_rate : float, default 0.0\n"
    "    the Doppler rate expected, cycles/sample^2.\n"
    "est_segments : int, default 10\n"
    "    partials per acquisition period.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is "
    "``DsssBurstReceiver:\n"
    "    invalid parameter (need non-empty acq_code/data_code, reps >= 1, spc "
    ">=\n"
    "    1, chip_rate > 0, cn0_dbhz finite or NaN, 0 < pfa < 1, 0 < pd < 1, "
    "and\n"
    "    carrier_hz 0 or above the Doppler range searched) or a frame\n"
    "    description whose first field is not known bits (empty, derived by "
    "a\n"
    "    stage, a data field, covered by a stage, or named \"preamble\"), or "
    "whose\n"
    "    stages emit a new stream (a convolutional code)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssBurstReceiver\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> acq = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> dat = rng.integers(0, 2, 8).astype(np.uint8)\n"
    ">>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, "
    "np.uint8),\n"
    "...              crc=\"crc16\")     # the 32-symbol frame the burst "
    "carries\n"
    ">>> rx = DsssBurstReceiver(acq, dat, desc, reps=4, spc=4)\n"
    ">>> rx.n_bursts\n"
    "0\n",
  .tp_methods = DsssBurstReceiverObj_methods,
  .tp_getset  = DsssBurstReceiver_getset,
  .tp_new     = DsssBurstReceiverObj_new,
  .tp_init    = (initproc)DsssBurstReceiverObj_init,
};
