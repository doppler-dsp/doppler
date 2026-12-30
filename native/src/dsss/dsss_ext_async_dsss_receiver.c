/* jm:generated dsss_ext_async_dsss_receiver.c */
/*
 * dsss_ext_async_dsss_receiver.c — AsyncDsssReceiver type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_async_dsss_receiver_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* AsyncDsssReceiverObject — wraps dp_async_dsss_receiver_state_t *       */
/* ======================================================== */

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"

typedef struct
{
  PyObject_HEAD dp_async_dsss_receiver_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
  PyObject     *_frame_owner;
} AsyncDsssReceiverObject;

static void
AsyncDsssReceiverObj_dealloc (AsyncDsssReceiverObject *self)
{
  if (self->handle)
    dp_async_dsss_receiver_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_XDECREF (self->_frame_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
AsyncDsssReceiverObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  AsyncDsssReceiverObject *self
      = (AsyncDsssReceiverObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
AsyncDsssReceiverObj_init (AsyncDsssReceiverObject *self, PyObject *args,
                           PyObject *kwds)
{
  static char       *kwlist[]            = { "code",
                                             "chip_rate",
                                             "symbol_rate",
                                             "sample_rate",
                                             "m",
                                             "cn0_dbhz",
                                             "pfa",
                                             "pd",
                                             "doppler_uncertainty",
                                             "segments",
                                             "sps",
                                             "differential",
                                             "refine_max_error_db",
                                             "refine_samples_per_symbol",
                                             "refine_design_margin_db",
                                             "refine_n_fft",
                                             "refine_zero_pad",
                                             "refine_sequential",
                                             "refine_max_n_blocks",
                                             "carrier_freq_hz",
                                             "fade_hold_s",
                                             "reacquire",
                                             "frame",
                                             "doppler_rate",
                                             "refine",
                                             "max_errors",
                                             "target_errors",
                                             "conf",
                                             NULL };
  PyObject          *code_obj            = NULL;
  double             chip_rate           = 0.0;
  double             symbol_rate         = DP_CCSDS_415_SYM_TEST;
  double             sample_rate         = 0.0;
  int                m                   = 2;
  double             cn0_dbhz            = 0.0;
  double             pfa                 = 1e-3;
  double             pd                  = 0.9;
  double             doppler_uncertainty = DP_CCSDS_415_SPAN_HZ;
  PyObject          *segments_obj        = NULL;
  unsigned long long segments_raw        = 4;
  PyObject          *sps_obj             = NULL;
  unsigned long long sps_raw             = 8;
  int                differential        = 0;
  double             refine_max_error_db = 0.5;
  PyObject          *refine_samples_per_symbol_obj = NULL;
  unsigned long long refine_samples_per_symbol_raw = 4;
  double             refine_design_margin_db       = 14.0;
  PyObject          *refine_n_fft_obj              = NULL;
  unsigned long long refine_n_fft_raw              = 64;
  PyObject          *refine_zero_pad_obj           = NULL;
  unsigned long long refine_zero_pad_raw           = 8;
  int                refine_sequential_raw         = false;
  PyObject          *refine_max_n_blocks_obj       = NULL;
  unsigned long long refine_max_n_blocks_raw       = 100000;
  double             carrier_freq_hz               = DP_CCSDS_415_FC_LO;
  double             fade_hold_s                   = DP_CCSDS_415_FADE_HOLD_S;
  int                reacquire_raw                 = true;
  PyObject          *frame_obj                     = NULL;
  double             doppler_rate                  = DP_CCSDS_415_R_ENV_HZ_S;
  int                refine_raw                    = true;
  int                max_errors                    = -1;
  PyObject          *target_errors_obj             = NULL;
  unsigned long long target_errors_raw             = DP_BER_TARGET_ERRORS;
  double             conf                          = DP_BER_CONF;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "O|dddiddddOOidOdOOpOddpOdpiOd", kwlist, &code_obj,
          &chip_rate, &symbol_rate, &sample_rate, &m, &cn0_dbhz, &pfa, &pd,
          &doppler_uncertainty, &segments_obj, &sps_obj, &differential,
          &refine_max_error_db, &refine_samples_per_symbol_obj,
          &refine_design_margin_db, &refine_n_fft_obj, &refine_zero_pad_obj,
          &refine_sequential_raw, &refine_max_n_blocks_obj, &carrier_freq_hz,
          &fade_hold_s, &reacquire_raw, &frame_obj, &doppler_rate, &refine_raw,
          &max_errors, &target_errors_obj, &conf))
    return -1;
  if (segments_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (segments_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      segments_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((segments_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || segments_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "segments: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t segments = (size_t)segments_raw;
  if (sps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (sps_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      sps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((sps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || sps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "sps: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t sps = (size_t)sps_raw;
  if (refine_samples_per_symbol_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (refine_samples_per_symbol_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      refine_samples_per_symbol_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((refine_samples_per_symbol_raw == (unsigned long long)-1
           && PyErr_Occurred ())
          || refine_samples_per_symbol_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "refine_samples_per_symbol: %S is out of range for "
                        "size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t refine_samples_per_symbol = (size_t)refine_samples_per_symbol_raw;
  if (refine_n_fft_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (refine_n_fft_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      refine_n_fft_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((refine_n_fft_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || refine_n_fft_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "refine_n_fft: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t refine_n_fft = (size_t)refine_n_fft_raw;
  if (refine_zero_pad_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (refine_zero_pad_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      refine_zero_pad_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((refine_zero_pad_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || refine_zero_pad_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "refine_zero_pad: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t refine_zero_pad   = (size_t)refine_zero_pad_raw;
  bool   refine_sequential = (int)refine_sequential_raw;
  if (refine_max_n_blocks_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (refine_max_n_blocks_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      refine_max_n_blocks_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((refine_max_n_blocks_raw == (unsigned long long)-1
           && PyErr_Occurred ())
          || refine_max_n_blocks_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "refine_max_n_blocks: %S is out of range for size_t [0, %llu]",
              _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t refine_max_n_blocks       = (size_t)refine_max_n_blocks_raw;
  bool   reacquire                 = (int)reacquire_raw;
  const dp_wfm_frame_desc_t *frame = NULL;
  if (!frame_obj)
    {
      frame = dp_ccsds_415_frame_default ();
    }
  else if (frame_obj != Py_None)
    {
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
    }
  Py_XINCREF (frame_obj);
  Py_XSETREF (self->_frame_owner, frame_obj);
  bool refine = (int)refine_raw;
  if (target_errors_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (target_errors_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      target_errors_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((target_errors_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || target_errors_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "target_errors: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t         target_errors = (size_t)target_errors_raw;
  const char    *_why          = NULL;
  PyArrayObject *code_arr
      = jm_array_arg (code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      return -1;
    }
  size_t code_len = (size_t)PyArray_SIZE (code_arr);
  self->handle    = dp_async_dsss_receiver_create_why (
      (const uint8_t *)PyArray_DATA (code_arr), code_len, chip_rate,
      symbol_rate, sample_rate, m, cn0_dbhz, pfa, pd, doppler_uncertainty,
      segments, sps, differential, refine_max_error_db,
      refine_samples_per_symbol, refine_design_margin_db, refine_n_fft,
      refine_zero_pad, refine_sequential, refine_max_n_blocks, carrier_freq_hz,
      fade_hold_s, reacquire, frame, doppler_rate, refine, max_errors,
      target_errors, conf, &_why);
  Py_DECREF (code_arr);
  if (!self->handle)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError,
                         "AsyncDsssReceiver: refused: either the carrier "
                         "lock cannot be sized at this cn0_dbhz (the "
                         "design's update SNR, C/N0 x T, is too low for "
                         "any count up to 10^7 updates to reach Pd 0.99 "
                         "against Pfa 1e-3): raise cn0_dbhz; or a "
                         "parameter is invalid (need a code of at least 2 "
                         "chips, a finite chip_rate > 0, a finite "
                         "symbol_rate > 0 and <= chip_rate, sample_rate >= "
                         "chip_rate, m = 2 (BPSK), segments >= 1, sps >= "
                         "2, carrier_freq_hz 0 or finite and above "
                         "sample_rate / 2, fade_hold_s >= 0 (and at least "
                         "one input sample with reacquire), "
                         "refine_samples_per_symbol >= 1, refine_n_fft >= "
                         "1, refine_zero_pad >= 1, a symbol of at most "
                         "2^20 Dll partials, segments * chip_rate / "
                         "(code_len * symbol_rate) <= 1048576; and for the "
                         "searcher a finite cn0_dbhz whose update SNR over "
                         "a code period is finite and positive with a "
                         "carrier bandwidth the loop filter accepts, 0 < "
                         "pfa < 1, 0 < pd < 1, a finite "
                         "doppler_uncertainty >= 0; refine false needs a "
                         "search at least 1 / bn code periods deep, bn the "
                         "carrier loop's (about 101 / 135 at the 415.1-B-1 "
                         "floor); a symbol of at least a code period; with "
                         "refine, a fine hand-over whose estimate is "
                         "within DP_ASYNC_DSSS_RX_FINE_MAX_POINTS: another "
                         "sample_rate or a larger refine_max_error_db "
                         "gives it fewer sums a code period)");
      return -1;
    }
  return 0;
}

/* String-enum tables — order is the C int (the [[enum]] SSOT). */
static const char *const _enum_17_AsyncDsssReceiver_async_dsss_rx_state[] = {
  "searching", "refining", "tracking", "idle", "lost", NULL,
};
static const int _enumval_17_AsyncDsssReceiver_async_dsss_rx_state[] = {
  DP_ASYNC_DSSS_RX_SEARCHING, DP_ASYNC_DSSS_RX_REFINING,
  DP_ASYNC_DSSS_RX_TRACKING,  DP_ASYNC_DSSS_RX_IDLE,
  DP_ASYNC_DSSS_RX_LOST,
};
static inline const char *
_enumstr_17_AsyncDsssReceiver_async_dsss_rx_state (long v)
{
  for (int j = 0; j < 5; j++)
    if (_enumval_17_AsyncDsssReceiver_async_dsss_rx_state[j] == v)
      return _enum_17_AsyncDsssReceiver_async_dsss_rx_state[j];
  return NULL;
}

static PyObject *
AsyncDsssReceiverObj_steps_max_out (AsyncDsssReceiverObject *self,
                                    PyObject                *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_async_dsss_receiver_steps_max_out (self->handle, (size_t)x_len));
}

static PyObject *
AsyncDsssReceiverObj_steps (AsyncDsssReceiverObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_receiver_steps_max_out (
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
                           "AsyncDsssReceiver is destroyed");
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
        n_out = dp_async_dsss_receiver_steps (_jm_h, x, x_len, _ng0, _cap);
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
                        "AsyncDsssReceiver.steps: wrote %zu elements into a "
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
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_async_dsss_receiver_steps_max_out (
      self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "AsyncDsssReceiver.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_async_dsss_receiver_steps (_jm_h, x, x_len, _d0, _cap);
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
          "AsyncDsssReceiver.steps: wrote %zu elements into a buffer of %zu",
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
AsyncDsssReceiverObj_frames_max_out (AsyncDsssReceiverObject *self,
                                     PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_async_dsss_receiver_frames_max_out (self->handle));
}

static PyArray_Descr *AsyncDsssReceiverObj_frames_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
AsyncDsssReceiverObj_frames_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (AsyncDsssReceiverObj_frames_dtype)
    {
      Py_INCREF (AsyncDsssReceiverObj_frames_dtype);
      return AsyncDsssReceiverObj_frames_dtype;
    }
  names = Py_BuildValue ("[ssssssssss]", "at", "n_bits", "data_bits",
                         "checked", "units", "ok", "corrected", "symbols",
                         "inverted", "passed");
  if (!names)
    goto done;
  formats = PyList_New (10);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 4, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 5, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 6, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 7, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 8, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  PyList_SET_ITEM (formats, 9, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  offsets = Py_BuildValue (
      "[nnnnnnnnnn]", (Py_ssize_t)offsetof (dp_frame_reader_row_t, at),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, n_bits),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, data_bits),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, checked),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, units),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, ok),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, corrected),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, symbols),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, inverted),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, passed));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_frame_reader_row_t));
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
      AsyncDsssReceiverObj_frames_dtype = out;
      Py_INCREF (AsyncDsssReceiverObj_frames_dtype);
    }
  return out;
}

static PyObject *
AsyncDsssReceiverObj_frames (AsyncDsssReceiverObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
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
        PyArray_Descr *_want = AsyncDsssReceiverObj_frames_get_dtype ();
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      size_t _omax    = dp_async_dsss_receiver_frames_max_out (self->handle);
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      size_t n_out = dp_async_dsss_receiver_frames (
          self->handle, (size_t)n,
          (dp_frame_reader_row_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "AsyncDsssReceiver.frames: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = AsyncDsssReceiverObj_frames_get_dtype ();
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
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_async_dsss_receiver_frames_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "AsyncDsssReceiver.frames: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = AsyncDsssReceiverObj_frames_get_dtype ();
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
  dp_frame_reader_row_t *_d0
      = (dp_frame_reader_row_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_async_dsss_receiver_frames (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "AsyncDsssReceiver.frames: wrote %zu elements into a buffer of %zu",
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
AsyncDsssReceiverObj_frame_data_max_out (AsyncDsssReceiverObject *self,
                                         PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_async_dsss_receiver_frame_data_max_out (self->handle));
}

static PyObject *
AsyncDsssReceiverObj_frame_data (AsyncDsssReceiverObject *self, PyObject *args,
                                 PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "i", "out", NULL };
  PyObject          *i_obj     = NULL;
  unsigned long long i_raw     = 0ULL;
  PyObject          *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &i_obj,
                                    &out_obj))
    return NULL;
  if (i_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (i_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      i_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((i_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || i_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "i: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t i = (size_t)i_raw;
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_receiver_frame_data_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_async_dsss_receiver_frame_data_max_out (self->handle)
                ? _omax
                : (dp_async_dsss_receiver_frame_data_max_out (self->handle));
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_async_dsss_receiver_frame_data (
          self->handle, i, (uint8_t *)PyArray_DATA (out_arr), _cap, &_why);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "AsyncDsssReceiver.frame_data: wrote %zu elements "
                        "into a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "frame_data failed");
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
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  size_t _need = dp_async_dsss_receiver_frame_data_max_out (self->handle);
  size_t _cap  = dp_async_dsss_receiver_frame_data_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "AsyncDsssReceiver.frame_data: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t      n_out
      = dp_async_dsss_receiver_frame_data (self->handle, i, _d0, _cap, &_why);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "AsyncDsssReceiver.frame_data: wrote %zu elements into a "
                    "buffer of %zu",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "frame_data failed");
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
AsyncDsssReceiverObj_frame_bits_max_out (AsyncDsssReceiverObject *self,
                                         PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_async_dsss_receiver_frame_bits_max_out (self->handle));
}

static PyObject *
AsyncDsssReceiverObj_frame_bits (AsyncDsssReceiverObject *self, PyObject *args,
                                 PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "i", "out", NULL };
  PyObject          *i_obj     = NULL;
  unsigned long long i_raw     = 0ULL;
  PyObject          *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &i_obj,
                                    &out_obj))
    return NULL;
  if (i_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (i_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      i_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((i_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || i_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "i: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t i = (size_t)i_raw;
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_receiver_frame_bits_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_async_dsss_receiver_frame_bits_max_out (self->handle)
                ? _omax
                : (dp_async_dsss_receiver_frame_bits_max_out (self->handle));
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
                           "AsyncDsssReceiver is destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_async_dsss_receiver_frame_bits (
          self->handle, i, (uint8_t *)PyArray_DATA (out_arr), _cap, &_why);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "AsyncDsssReceiver.frame_bits: wrote %zu elements "
                        "into a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "frame_bits failed");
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
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  size_t _need = dp_async_dsss_receiver_frame_bits_max_out (self->handle);
  size_t _cap  = dp_async_dsss_receiver_frame_bits_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "AsyncDsssReceiver.frame_bits: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t      n_out
      = dp_async_dsss_receiver_frame_bits (self->handle, i, _d0, _cap, &_why);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "AsyncDsssReceiver.frame_bits: wrote %zu elements into a "
                    "buffer of %zu",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "frame_bits failed");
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
AsyncDsssReceiverObj_end (AsyncDsssReceiverObject *self,
                          PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  dp_async_dsss_receiver_end (self->handle);
  Py_RETURN_NONE;
}

static PyStructSequence_Field AsyncDsssReceiverObj_fer_fields[] = {
  { "p_hat", "Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = "
             "1, 0 at r = 0, NAN when N = 0." },
  { "lo", "Lower confidence limit." },
  { "hi", "Upper confidence limit." },
  { "rel", "Relative standard error `1/sqrt(r)`." },
  { "conf", "Confidence level used." },
  { "errors", "`r`." },
  { "symbols", "`N` (or bits, for a BER)." },
  { NULL, NULL },
};
static PyStructSequence_Desc AsyncDsssReceiverObj_fer_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        AsyncDsssReceiverObj_fer_fields, 7 };
static PyTypeObject *AsyncDsssReceiverObj_fer_type = NULL;

static PyObject *
AsyncDsssReceiverObj_fer (AsyncDsssReceiverObject *self,
                          PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  if (!AsyncDsssReceiverObj_fer_type)
    {
      AsyncDsssReceiverObj_fer_type
          = PyStructSequence_NewType (&AsyncDsssReceiverObj_fer_desc);
      if (!AsyncDsssReceiverObj_fer_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  dp_rate_interval_t _r = dp_async_dsss_receiver_fer (self->handle);
  PyObject          *_o = PyStructSequence_New (AsyncDsssReceiverObj_fer_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_hat));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.rel));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.conf));
  PyStructSequence_SET_ITEM (
      _o, 5, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  return _o;
}

static PyObject *
AsyncDsssReceiverObj_seed (AsyncDsssReceiverObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "chip_phase", "doppler_hz_est", "cn0_dbhz_est", NULL };
  double chip_phase     = 0.0;
  double doppler_hz_est = 0.0;
  double cn0_dbhz_est   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddd", _kwlist, &chip_phase,
                                    &doppler_hz_est, &cn0_dbhz_est))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_seed (self->handle, chip_phase,
                                         doppler_hz_est, cn0_dbhz_est);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "seed refused: the receiver already holds an assignment "
                    "(refining, tracking or lost -- reset() releases it), or "
                    "chip_phase is outside [0, code_len), or doppler_hz_est "
                    "is not finite and below sample_rate / 2 in magnitude",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyStructSequence_Field AsyncDsssReceiverObj_status_fields[] = {
  { "state", "DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is." },
  { "doppler_hz", "Where the emitter is NOW: the carrier loop's estimate, Hz "
                  "(the seed while refining, 0 while searching, frozen where "
                  "it was when lost). Only as good as `locked`: with the "
                  "carrier unlocked, the loop free-runs and this wanders." },
  { "chip_phase",
    "Code phase, chips, at the sample after the last one fed: the live Dll's, "
    "carried over the partial period the chain holds; while refining, the "
    "seed's advanced by the clock dilation since (what the hand-over starts "
    "from), so a refining receiver's signal can be excluded too." },
  { "code_rate",
    "The Dll's code rate, chips per nominal chip (~1.0 at lock), without the "
    "carrier aid; a coasting Dll's is its held rate." },
  { "cn0_dbhz_est", "C/N0 estimate, dB-Hz (the seed's)." },
  { "code_locked", "Presence flag: the Dll's lock detector." },
  { "locked",
    "A guide to how reliable the delivered symbols are. It has latency: those "
    "after it rises are deemed reliable, some before it may be as well, and "
    "some just before it falls may not be. Tracking, with `code_locked`, "
    "`carrier_locked`, `demod_carrier_locked`, `symbol_locked` and "
    "`sync_locked` all up. It says so of a signal at or above `cn0_dbhz`; a "
    "weaker one can decode with this at 0. With a frame that opens with a "
    "gap, take the bits once `polarity_known` is up as well, or take "
    "frames(), which needs neither." },
  { "symbol_locked", "The symbol detector alone, on `lock_metric`: what the "
                     "release and the coast act on, with `code_locked`." },
  { "carrier_locked",
    "The pre-despread carrier loop's lock detector (the NDA tracker), "
    "dp_carrier_nda_get_locked(). 0 in a coast, where it gets no new look." },
  { "demod_carrier_locked",
    "The demodulator's carrier lock detector: the symbol lock by another "
    "name, its own carrier loop being off, dp_mpsk_receiver_get_locked(); 0 "
    "with no demodulator built." },
  { "sync_locked",
    "The demodulator's timing (sync) lock detector, "
    "dp_mpsk_receiver_get_sync_locked(), once the loop's rate has settled too "
    "(dp_ratesync_settle_rule()). Only a symbol that differs from the one "
    "before shows the rate, so on a signal that repeats one symbol from the "
    "start this stays 0, and `locked` with it. 0 with no demodulator built. "
    "With `symbol_locked`, `code_locked`, `carrier_locked` and "
    "`demod_carrier_locked`, the five flags the error-rate window opens on, "
    "each read as up only while `state` is tracking: the flags of a receiver "
    "searching or refining are not its link's (dp_ber_lock_all(); "
    "async-dsss-receiver.md, \"The error-rate window\"). It is the slowest of "
    "the five: at the 415.1 point and 4 dB it comes up 408 ms after the "
    "hand-over (the median; the longest of 80 draws took 892 ms). When the "
    "signal goes it falls with the coast, about 45 ms on, though its detector "
    "alone would take about 260 ms: in a coast the loop runs on noise, and "
    "the rate has to settle again on the signal that returns. Read `locked` "
    "or `symbol_locked` for a loss: about 30 ms, at worst 47 and 59 ms of 160 "
    "measured." },
  { "lock_metric", "cos(2*phi) over the symbols, drives `symbol_locked`." },
  { "lock_threshold", "`symbol_locked` declares strictly above this." },
  { "car_last_error", "Pre-despread loop's residual, rad (slope 1)." },
  { "mpsk_last_error", "Post-despread carrier residual, rad." },
  { "state_samples", "Input samples since `state` was entered." },
  { "both_down_samples",
    "Input samples both flags have been down without a break (the release "
    "clock); in lost it keeps counting -- samples since the flags dropped. "
    "With reacquire, the symbol lock flag's clock alone." },
  { "refused_hits",
    "Hits refused as seeds by the seed domain (a Doppler at or past fs/2), "
    "and seeds the refine declined because neither estimator found a signal, "
    "since create or reset. The search went on over each one's tail." },
  { "carrier_lock_n_noncoh",
    "The carrier lock's non-coherent count, the updates one decision sums "
    "(dp_async_dsss_receiver_get_carrier_lock_n_noncoh()): fixed at create." },
  { "polarity_known", "The symbols' sign is known, so they are not inverted: "
                      "dp_async_dsss_receiver_get_polarity_known(). `locked` "
                      "does not wait for it. Always 0 with the reference off "
                      "(dp_async_dsss_receiver_configure_reference())." },
  { NULL, NULL },
};
static PyStructSequence_Desc AsyncDsssReceiverObj_status_desc
    = { "doppler.dsss.ReceiverStatus",
        "AsyncDsssReceiver's status record: state (0 searching, 1 refining, 2 "
        "tracking, 4 lost), the live estimates, the five lock flags, the two "
        "clocks in input samples, and whether the symbols' sign is known.",
        AsyncDsssReceiverObj_status_fields, 20 };
static PyTypeObject *AsyncDsssReceiverObj_status_type = NULL;

static PyObject *
AsyncDsssReceiverObj_status (AsyncDsssReceiverObject *self,
                             PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  if (!AsyncDsssReceiverObj_status_type)
    {
      AsyncDsssReceiverObj_status_type
          = PyStructSequence_NewType (&AsyncDsssReceiverObj_status_desc);
      if (!AsyncDsssReceiverObj_status_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  dp_async_dsss_receiver_status_t _r
      = dp_async_dsss_receiver_status (self->handle);
  PyObject *_o = PyStructSequence_New (AsyncDsssReceiverObj_status_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyLong_FromLong ((long)_r.state));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.doppler_hz));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.chip_phase));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.code_rate));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.cn0_dbhz_est));
  PyStructSequence_SET_ITEM (_o, 5, PyLong_FromLong ((long)_r.code_locked));
  PyStructSequence_SET_ITEM (_o, 6, PyLong_FromLong ((long)_r.locked));
  PyStructSequence_SET_ITEM (_o, 7, PyLong_FromLong ((long)_r.symbol_locked));
  PyStructSequence_SET_ITEM (_o, 8, PyLong_FromLong ((long)_r.carrier_locked));
  PyStructSequence_SET_ITEM (_o, 9,
                             PyLong_FromLong ((long)_r.demod_carrier_locked));
  PyStructSequence_SET_ITEM (_o, 10, PyLong_FromLong ((long)_r.sync_locked));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.lock_metric));
  PyStructSequence_SET_ITEM (_o, 12, PyFloat_FromDouble (_r.lock_threshold));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.car_last_error));
  PyStructSequence_SET_ITEM (_o, 14, PyFloat_FromDouble (_r.mpsk_last_error));
  PyStructSequence_SET_ITEM (
      _o, 15,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.state_samples));
  PyStructSequence_SET_ITEM (
      _o, 16,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.both_down_samples));
  PyStructSequence_SET_ITEM (
      _o, 17,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.refused_hits));
  PyStructSequence_SET_ITEM (
      _o, 18,
      PyLong_FromUnsignedLongLong (
          (unsigned long long)_r.carrier_lock_n_noncoh));
  PyStructSequence_SET_ITEM (_o, 19,
                             PyLong_FromLong ((long)_r.polarity_known));
  return _o;
}

static PyObject *
AsyncDsssReceiverObj_configure_search_raw (AsyncDsssReceiverObject *self,
                                           PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_configure_search_raw (
      self->handle, doppler_bins, n_noncoh);
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INVALID:
          PyErr_SetString (PyExc_ValueError,
                           "configure_search_raw: doppler_bins must lie in "
                           "1..reps, n_noncoh in "
                           "1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and "
                           "non-coherent looks "
                           "(n_noncoh > 1) need rate_hypotheses 1");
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
AsyncDsssReceiverObj_set_refine_min_blocks (AsyncDsssReceiverObject *self,
                                            PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "n_blocks", NULL };
  PyObject          *n_blocks_obj = NULL;
  unsigned long long n_blocks_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &n_blocks_obj))
    return NULL;
  if (n_blocks_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_blocks_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_blocks_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_blocks_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_blocks_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_blocks: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n_blocks = (size_t)n_blocks_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc
      = dp_async_dsss_receiver_set_refine_min_blocks (self->handle, n_blocks);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "set_refine_min_blocks failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_configure_reference (AsyncDsssReceiverObject *self,
                                          PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[]      = { "window_len", NULL };
  PyObject          *window_len_obj = NULL;
  unsigned long long window_len_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &window_len_obj))
    return NULL;
  if (window_len_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (window_len_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      window_len_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((window_len_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || window_len_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "window_len: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t window_len = (size_t)window_len_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc
      = dp_async_dsss_receiver_configure_reference (self->handle, window_len);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "configure_reference failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_configure_lock_raw (AsyncDsssReceiverObject *self,
                                         PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "up_thresh", "down_thresh", "n_looks", "alpha",
                               "n_up",      "n_down",      NULL };
  double       up_thresh   = 0.0;
  double       down_thresh = 0.0;
  PyObject    *n_looks_obj = NULL;
  unsigned long long n_looks_raw = 0ULL;
  double             alpha       = 0.0;
  long long          n_up_raw    = 0LL;
  long long          n_down_raw  = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddOdLL", _kwlist, &up_thresh,
                                    &down_thresh, &n_looks_obj, &alpha,
                                    &n_up_raw, &n_down_raw))
    return NULL;
  if (n_looks_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_looks_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_looks_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_looks_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_looks_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_looks: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n_looks = (size_t)n_looks_raw;
  if (n_up_raw < 0 || n_up_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_up: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_up_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_up = (uint32_t)n_up_raw;
  if (n_down_raw < 0 || n_down_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_down: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_down_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_down = (uint32_t)n_down_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  dp_async_dsss_receiver_configure_lock_raw (
      self->handle, up_thresh, down_thresh, n_looks, alpha, n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_configure_chain_raw (AsyncDsssReceiverObject *self,
                                          PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "segments", "sps", "n", NULL };
  PyObject          *segments_obj = NULL;
  unsigned long long segments_raw = 0ULL;
  PyObject          *sps_obj      = NULL;
  unsigned long long sps_raw      = 0ULL;
  int                n            = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOi", _kwlist, &segments_obj,
                                    &sps_obj, &n))
    return NULL;
  if (segments_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (segments_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      segments_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((segments_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || segments_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "segments: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t segments = (size_t)segments_raw;
  if (sps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (sps_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      sps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((sps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || sps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "sps: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t sps = (size_t)sps_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_configure_chain_raw (self->handle, segments,
                                                        sps, n);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "configure_chain_raw failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_reset (AsyncDsssReceiverObject *self,
                            PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  dp_async_dsss_receiver_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_set_telemetry (AsyncDsssReceiverObject *self,
                                    PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "tlm", "prefix", "decim", NULL };
  PyObject    *tlm_obj   = Py_None;
  const char  *prefix    = NULL;
  long long    decim_raw = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Os|L", _kwlist, &tlm_obj,
                                    &prefix, &decim_raw))
    return NULL;
  dp_tlm_t *tlm = NULL;
  if (tlm_obj != Py_None)
    {
      PyObject *tlm_cap = tlm_obj;
      Py_INCREF (tlm_cap);
      if (!PyCapsule_CheckExact (tlm_cap))
        {
          Py_DECREF (tlm_cap);
          tlm_cap = PyObject_GetAttrString (tlm_obj, "_capsule");
          if (!tlm_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "tlm must be the doppler.telemetry.dp_tlm capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (tlm_obj)->tp_name);
              return NULL;
            }
        }
      tlm = (dp_tlm_t *)PyCapsule_GetPointer (tlm_cap,
                                              "doppler.telemetry.dp_tlm");
      Py_DECREF (tlm_cap);
      if (!tlm)
        return NULL;
    }
  if (decim_raw < 0 || decim_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "decim: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)decim_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t decim = (uint32_t)decim_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_set_telemetry (self->handle, tlm, prefix,
                                                  decim);
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_MEMORY:
          PyErr_SetString (PyExc_MemoryError,
                           "set_telemetry: the attach could not allocate (its "
                           "scratch context, "
                           "or a loop's own); the receiver is unchanged");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_telemetry failed",
                    (long long)_rc);
      return NULL;
    }
  /* retain: the kernel keeps `tlm`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (tlm_obj != Py_None)
    Py_INCREF (tlm_obj);
  Py_XSETREF (self->_jm_retain_set_telemetry_tlm,
              tlm_obj != Py_None ? tlm_obj : NULL);
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_set_threads (AsyncDsssReceiverObject *self,
                                  PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "n", NULL };
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_set_threads (self->handle, n);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_threads failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_set_rank (AsyncDsssReceiverObject *self, PyObject *args,
                               PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "rank", NULL };
  PyObject          *rank_obj  = NULL;
  unsigned long long rank_raw  = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &rank_obj))
    return NULL;
  if (rank_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (rank_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      rank_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((rank_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || rank_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "rank: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t rank = (size_t)rank_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_set_rank (self->handle, rank);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "rank refused: it must be below "
                    "DP_ASYNC_DSSS_RX_MAX_PEAKS (16), the peaks a dwell "
                    "reports",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_set_exclusions (AsyncDsssReceiverObject *self,
                                     PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  static char *_kwlist[]  = { "phases", NULL };
  PyObject    *phases_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &phases_obj))
    return NULL;
  PyArrayObject *phases_arr = jm_array_arg (phases_obj, NPY_DOUBLE,
                                            NPY_ARRAY_C_CONTIGUOUS, "phases");
  if (!phases_arr)
    {
      return NULL;
    }
  const double *phases     = (const double *)PyArray_DATA (phases_arr);
  size_t        phases_len = (size_t)PyArray_SIZE (phases_arr);
  if (!self->handle)
    {
      Py_DECREF (phases_arr);
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_receiver_set_exclusions (self->handle, phases,
                                                   phases_len);
  Py_DECREF (phases_arr);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "exclusions refused: every phase must be finite, and at "
                    "most DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS (64) of them",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_state_bytes (AsyncDsssReceiverObject *self,
                                  PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_async_dsss_receiver_state_bytes (self->handle));
}

static PyObject *
AsyncDsssReceiverObj_get_state (AsyncDsssReceiverObject *self,
                                PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  size_t    _n = dp_async_dsss_receiver_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_async_dsss_receiver_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
AsyncDsssReceiverObj_set_state (AsyncDsssReceiverObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_async_dsss_receiver_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_async_dsss_receiver_set_state (self->handle, PyBytes_AS_STRING (arg))
      != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
AsyncDsssReceiver_getprop_good_frames (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_good_frames (
          self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_bad_frames (AsyncDsssReceiverObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((
      unsigned long long)dp_async_dsss_receiver_get_bad_frames (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_enough (AsyncDsssReceiverObject *self,
                                  void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_enough (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_min_blocks (AsyncDsssReceiverObject *self,
                                             void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->refine_min_blocks);
}
static PyObject *
AsyncDsssReceiver_getprop_threads (AsyncDsssReceiverObject *self,
                                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_threads (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_consumed (AsyncDsssReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_consumed (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_window_len (AsyncDsssReceiverObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((
      unsigned long long)dp_async_dsss_receiver_get_window_len (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_polarity_known (AsyncDsssReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_polarity_known (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_polarity (AsyncDsssReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_polarity (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_rank (AsyncDsssReceiverObject *self,
                                void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_rank (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_n_exclusions (AsyncDsssReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_n_exclusions (
          self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_coherent_bins (AsyncDsssReceiverObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_coherent_bins (
          self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_carrier_lock_n_noncoh (AsyncDsssReceiverObject *self,
                                                 void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_carrier_lock_n_noncoh (
          self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_lifecycle (AsyncDsssReceiverObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  long        _v = (long)(self->handle->state);
  const char *_s = _enumstr_17_AsyncDsssReceiver_async_dsss_rx_state (_v);
  if (!_s)
    {
      PyErr_Format (
          PyExc_ValueError,
          "lifecycle holds async_dsss_rx_state value %ld, which is none of"
          " its choices",
          _v);
      return NULL;
    }
  return PyUnicode_FromString (_s);
}
static PyObject *
AsyncDsssReceiver_getprop_tracking (AsyncDsssReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_tracking (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_refining (AsyncDsssReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_refining (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_lost (AsyncDsssReceiverObject *self,
                                void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_lost (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_doppler_hz (AsyncDsssReceiverObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_doppler_hz (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_cn0_dbhz_est (AsyncDsssReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_cn0_dbhz_est (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_segments (AsyncDsssReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_segments (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_sps (AsyncDsssReceiverObject *self,
                               void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_sps (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_n (AsyncDsssReceiverObject *self,
                             void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_async_dsss_receiver_get_n (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_chip_phase (AsyncDsssReceiverObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_chip_phase (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_code_rate (AsyncDsssReceiverObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_code_rate (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_lock (AsyncDsssReceiverObject *self,
                                void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_async_dsss_receiver_get_lock (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_locked (AsyncDsssReceiverObject *self,
                                  void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_locked (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_symbol_locked (AsyncDsssReceiverObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_symbol_locked (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_lock_metric (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_lock_metric (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_lock_threshold (AsyncDsssReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_lock_threshold (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_car_last_error (AsyncDsssReceiverObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_car_last_error (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_car_nco_freq (AsyncDsssReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_car_nco_freq (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_mpsk_last_error (AsyncDsssReceiverObject *self,
                                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_mpsk_last_error (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_code_locked (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_code_locked (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_settle_time (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_settle_time (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_chip_rate (AsyncDsssReceiverObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->chip_rate));
}
static PyObject *
AsyncDsssReceiver_getprop_symbol_rate (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->symbol_rate));
}
static PyObject *
AsyncDsssReceiver_getprop_sample_rate (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->sample_rate));
}
static PyObject *
AsyncDsssReceiver_getprop_m (AsyncDsssReceiverObject *self,
                             void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)(self->handle->m));
}
static PyObject *
AsyncDsssReceiver_getprop_cn0_dbhz (AsyncDsssReceiverObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->cn0_dbhz));
}
static PyObject *
AsyncDsssReceiver_getprop_pfa (AsyncDsssReceiverObject *self,
                               void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->pfa));
}
static PyObject *
AsyncDsssReceiver_getprop_pd (AsyncDsssReceiverObject *self,
                              void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->pd));
}
static PyObject *
AsyncDsssReceiver_getprop_doppler_uncertainty (AsyncDsssReceiverObject *self,
                                               void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->acq->search->doppler_uncertainty));
}
static PyObject *
AsyncDsssReceiver_getprop_differential (AsyncDsssReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)(self->handle->differential));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_max_error_db (AsyncDsssReceiverObject *self,
                                               void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->refine_max_error_db));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_samples_per_symbol (
    AsyncDsssReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->refine_samples_per_symbol));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_design_margin_db (
    AsyncDsssReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->refine_design_margin_db));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_n_fft (AsyncDsssReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->refine_n_fft));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_zero_pad (AsyncDsssReceiverObject *self,
                                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->refine_zero_pad));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_sequential (AsyncDsssReceiverObject *self,
                                             void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)((self->handle->refine_sequential)));
}
static PyObject *
AsyncDsssReceiver_getprop_refine_max_n_blocks (AsyncDsssReceiverObject *self,
                                               void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->refine_max_n_blocks));
}
static PyObject *
AsyncDsssReceiver_getprop_carrier_freq_hz (AsyncDsssReceiverObject *self,
                                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->carrier_freq_hz));
}
static PyObject *
AsyncDsssReceiver_getprop_reacquire (AsyncDsssReceiverObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)((self->handle->reacquire)));
}
static PyObject *
AsyncDsssReceiver_getprop_doppler_rate (AsyncDsssReceiverObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->doppler_rate));
}
static PyObject *
AsyncDsssReceiver_getprop_refine (AsyncDsssReceiverObject *self,
                                  void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)((self->handle->refine)));
}
static PyObject *
AsyncDsssReceiver_getprop_fade_hold_s (AsyncDsssReceiverObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_receiver_get_fade_hold_s (self->handle));
}
static int
AsyncDsssReceiver_setprop_fade_hold_s (AsyncDsssReceiverObject *self,
                                       PyObject                *value,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return -1;
    }
  int _rc = dp_async_dsss_receiver_set_fade_hold_s (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "fade_hold_s must be finite and >= 0, and at least one "
                    "sample long with reacquire on",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
AsyncDsssReceiver_getprop_max_errors (AsyncDsssReceiverObject *self,
                                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_receiver_get_max_errors (self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_target_errors (AsyncDsssReceiverObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_receiver_get_target_errors (
          self->handle));
}
static PyObject *
AsyncDsssReceiver_getprop_conf (AsyncDsssReceiverObject *self,
                                void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AsyncDsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_async_dsss_receiver_get_conf (self->handle));
}

static PyGetSetDef AsyncDsssReceiver_getset[] = {
  { "good_frames", (getter)AsyncDsssReceiver_getprop_good_frames, NULL,
    "Frames given out whose check passed.\n", NULL },
  { "bad_frames", (getter)AsyncDsssReceiver_getprop_bad_frames, NULL,
    "Frames found whose check failed. One is counted once no good frame can "
    "cover its start: at most one longest frame after it.\n",
    NULL },
  { "enough", (getter)AsyncDsssReceiver_getprop_enough, NULL,
    "Non-zero once `target_errors` bad frames have been counted, enough for "
    "dp_async_dsss_receiver_fer() to be a good estimate.\n",
    NULL },
  { "refine_min_blocks", (getter)AsyncDsssReceiver_getprop_refine_min_blocks,
    NULL,
    "Floor on the refine's dwell, in blocks (default 7). The refine's "
    "detection sizing needs fewer blocks the higher the C/N0, but the "
    "estimate the carrier chain must pull in from does not sharpen with it "
    "(#1265). Set with set_refine_min_blocks(), which carries the "
    "measurement.\n",
    NULL },
  { "threads", (getter)AsyncDsssReceiver_getprop_threads, NULL,
    "Workers the searcher runs, the calling thread included; 1 = serial. At "
    "most four on a new receiver; set with "
    "dp_async_dsss_receiver_set_threads().\n",
    NULL },
  { "consumed", (getter)AsyncDsssReceiver_getprop_consumed, NULL,
    "Inputs the last dp_async_dsss_receiver_steps() call took: its x_len, or "
    "0 when it held its input back.\n",
    NULL },
  { "window_len", (getter)AsyncDsssReceiver_getprop_window_len, NULL,
    "The code-only reference's window: the `window_len` the last "
    "dp_async_dsss_receiver_configure_reference() took, 0 when off.\n",
    NULL },
  { "polarity_known", (getter)AsyncDsssReceiver_getprop_polarity_known, NULL,
    "Whether the sign of the outputs is known: a code-only window has been "
    "read since the symbol lock came up.\n",
    NULL },
  { "polarity", (getter)AsyncDsssReceiver_getprop_polarity, NULL,
    "The polarity the outputs are flipped by: +1, or -1 when the window "
    "summed negative.\n",
    NULL },
  { "rank", (getter)AsyncDsssReceiver_getprop_rank, NULL,
    "Which surviving peak of a dwell the search takes; 0 = the strongest. Set "
    "with dp_async_dsss_receiver_set_rank().\n",
    NULL },
  { "n_exclusions", (getter)AsyncDsssReceiver_getprop_n_exclusions, NULL,
    "Code phases set_exclusions() holds.\n", NULL },
  { "coherent_bins", (getter)AsyncDsssReceiver_getprop_coherent_bins, NULL,
    "The searcher's slow-time depth D: epochs per coherent dwell.\n", NULL },
  { "carrier_lock_n_noncoh",
    (getter)AsyncDsssReceiver_getprop_carrier_lock_n_noncoh, NULL,
    "The carrier lock's non-coherent count this receiver was built with, "
    "dp_async_dsss_receiver_carrier_lock_n_noncoh() at its `cn0_dbhz`.\n",
    NULL },
  { "lifecycle", (getter)AsyncDsssReceiver_getprop_lifecycle, NULL,
    "Where the receiver is in its lifecycle, by name: `\"searching\"`, "
    "`\"refining\"`, `\"tracking\"`, `\"idle\"` (a pooled receiver with no "
    "search of its own, waiting for the pool's controller to seed it) or "
    "`\"lost\"` (released, waiting for `reset()`). The same state as "
    "`status().state`, which carries it as the C integer. With `reacquire` a "
    "release goes back to `\"searching\"`, or to `\"idle\"` when pooled, and "
    "never reads `\"lost\"`.\n",
    NULL },
  { "tracking", (getter)AsyncDsssReceiver_getprop_tracking, NULL,
    "1 once the live tracking chain is built and demodulating; 0 in every "
    "other state.\n",
    NULL },
  { "refining", (getter)AsyncDsssReceiver_getprop_refining, NULL,
    "1 while refining: the carrier estimate's dwell; 0 in every other "
    "state.\n",
    NULL },
  { "lost", (getter)AsyncDsssReceiver_getprop_lost, NULL,
    "1 once the release rule has fired: both lock flags were down, "
    "continuously, for longer than `fade_hold_s` while tracking -- an emitter "
    "that left, or a seed that never locked. The loops have stopped and "
    "samples are consumed and discarded; the holder releases the assignment "
    "and calls reset(). 0 in every other state, and always 0 with "
    "`fade_hold_s = 0`.\n",
    NULL },
  { "doppler_hz", (getter)AsyncDsssReceiver_getprop_doppler_hz, NULL,
    "The HAND-OVER's Doppler, Hz: what the live chain was built from, frozen "
    "for the track's whole tenure -- the seed's while refining, the refine's "
    "estimate from the hand-over on. It does not follow the carrier: under a "
    "400 Hz/s ramp it is 400 Hz stale a second later. Where the emitter is "
    "now is status().doppler_hz, a field of the same name with the other "
    "meaning.\n",
    NULL },
  { "cn0_dbhz_est", (getter)AsyncDsssReceiver_getprop_cn0_dbhz_est, NULL,
    "The seed's C/N0 estimate, dB-Hz, unchanged until reset().\n", NULL },
  { "segments", (getter)AsyncDsssReceiver_getprop_segments, NULL,
    "The live-tracking Dll's partial correlations per code period.\n", NULL },
  { "sps", (getter)AsyncDsssReceiver_getprop_sps, NULL,
    "MpskReceiver's samples per symbol.\n", NULL },
  { "n", (getter)AsyncDsssReceiver_getprop_n, NULL,
    "MpskReceiver's terminal outputs per symbol (even, 2..8).\n", NULL },
  { "chip_phase", (getter)AsyncDsssReceiver_getprop_chip_phase, NULL,
    "The code phase, chips, at the sample after the last one fed, in the "
    "Dll's instantaneous convention -- the mirror of "
    "dp_correlator_hit_t::code_phase's correlation-lag convention "
    "(dp_correlator_build_handoff()). Tracking, it is the live Dll's phase "
    "carried over the partial period the chain holds (it runs whole periods), "
    "so it names the same sample a search's picks are carried to at any "
    "sample rate (#3063). While refining there is no live Dll: it is the "
    "seed's phase advanced by the clock dilation since, the phase the "
    "hand-over starts the live chain from.\n",
    NULL },
  { "code_rate", (getter)AsyncDsssReceiver_getprop_code_rate, NULL,
    "The Dll's code rate, chips per nominal chip (~1.0 at lock), without the "
    "carrier aid; a coasting Dll reports its held rate.\n",
    NULL },
  { "lock", (getter)AsyncDsssReceiver_getprop_lock, NULL,
    "The carrier lock statistic of the MpskReceiver this receiver tracks "
    "with: the EMA of its M-th-power lock signal, near 1 when locked and near "
    "0 on noise.\n",
    NULL },
  { "locked", (getter)AsyncDsssReceiver_getprop_locked, NULL,
    "A guide to the reliability of the delivered symbols: tracking, with all "
    "five lock flags up (code, carrier, demodulator carrier, symbol, and "
    "timing with its rate settled).\n",
    NULL },
  { "symbol_locked", (getter)AsyncDsssReceiver_getprop_symbol_locked, NULL,
    "The symbol lock's flag: get_lock_metric() over get_lock_threshold() for "
    "a run of blocks, and under it for another to drop "
    "(dp_async_dsss_receiver_get_sym_lock_rule() has both runs). The flag the "
    "release rule and a pool's holder act on.\n",
    NULL },
  { "lock_metric", (getter)AsyncDsssReceiver_getprop_lock_metric, NULL,
    "Symbol-lock metric: the last whole block's sum of `I^2 - Q^2` over its "
    "sum of `I^2 + Q^2`, cos(2*phi) weighted by power (near +1 locked, near 0 "
    "on noise). Drives `symbol_locked`.\n",
    NULL },
  { "lock_threshold", (getter)AsyncDsssReceiver_getprop_lock_threshold, NULL,
    "The lock-metric threshold `symbol_locked` is declared strictly above and "
    "dropped under: the ratio noise passes once in 1 / "
    "DP_ASYNC_DSSS_RX_SYM_LOCK_PFA blocks, never over "
    "DP_ASYNC_DSSS_RX_LOCK_UP.\n",
    NULL },
  { "car_last_error", (getter)AsyncDsssReceiver_getprop_car_last_error, NULL,
    "The pre-despread carrier loop's last phase error (rad): the residual "
    "carrier phase the loop (which de-rotates before the Dll) is not nulling, "
    "as its loop filter takes it -- carrier_nda's discriminator divided by "
    "its slope (dp_carrier_nda_loop_error()), so radians near lock. The "
    "\".car.e\" probe is the raw discriminator, twice this.\n",
    NULL },
  { "car_nco_freq", (getter)AsyncDsssReceiver_getprop_car_nco_freq, NULL,
    "The pre-despread carrier loop's output = NCO frequency command, "
    "cycles/sample of the front-end (chip_rate*spc) rate.\n",
    NULL },
  { "mpsk_last_error", (getter)AsyncDsssReceiver_getprop_mpsk_last_error, NULL,
    "The demodulator's carrier phase discriminator (rad): the phase left on "
    "the last symbol, which the pre-despread loop did not remove. No loop "
    "acts on it.\n",
    NULL },
  { "code_locked", (getter)AsyncDsssReceiver_getprop_code_locked, NULL,
    "Binary code-lock flag from the live tracking Dll's own verify-counted "
    "(pfa-tuned) lock detector — the fundamental DSSS \"am I despreading\" "
    "lock, de-chattered by up/down hysteresis.\n",
    NULL },
  { "settle_time", (getter)AsyncDsssReceiver_getprop_settle_time, NULL,
    "Symbols a track emits before its loops have settled: where a "
    "steady-state measurement of a track's symbols may start.\n",
    NULL },
  { "chip_rate", (getter)AsyncDsssReceiver_getprop_chip_rate, NULL,
    "Chips a second the receiver was built for; worked out from the carrier "
    "where 0 was given.\n",
    NULL },
  { "symbol_rate", (getter)AsyncDsssReceiver_getprop_symbol_rate, NULL,
    "The constructor's `symbol_rate`.\n", NULL },
  { "sample_rate", (getter)AsyncDsssReceiver_getprop_sample_rate, NULL,
    "Samples a second it is fed; worked out where 0 was given.\n", NULL },
  { "m", (getter)AsyncDsssReceiver_getprop_m, NULL, "The constructor's `m`.\n",
    NULL },
  { "cn0_dbhz", (getter)AsyncDsssReceiver_getprop_cn0_dbhz, NULL,
    "Design C/N0, dB-Hz; worked out from symbol_rate where 0 was given.\n",
    NULL },
  { "pfa", (getter)AsyncDsssReceiver_getprop_pfa, NULL,
    "The constructor's `pfa`.\n", NULL },
  { "pd", (getter)AsyncDsssReceiver_getprop_pd, NULL,
    "The constructor's `pd`.\n", NULL },
  { "doppler_uncertainty",
    (getter)AsyncDsssReceiver_getprop_doppler_uncertainty, NULL,
    "The constructor's `doppler_uncertainty`.\n", NULL },
  { "differential", (getter)AsyncDsssReceiver_getprop_differential, NULL,
    "The constructor's `differential`.\n", NULL },
  { "refine_max_error_db",
    (getter)AsyncDsssReceiver_getprop_refine_max_error_db, NULL,
    "The constructor's `refine_max_error_db`.\n", NULL },
  { "refine_samples_per_symbol",
    (getter)AsyncDsssReceiver_getprop_refine_samples_per_symbol, NULL,
    "The constructor's `refine_samples_per_symbol`.\n", NULL },
  { "refine_design_margin_db",
    (getter)AsyncDsssReceiver_getprop_refine_design_margin_db, NULL,
    "The constructor's `refine_design_margin_db`.\n", NULL },
  { "refine_n_fft", (getter)AsyncDsssReceiver_getprop_refine_n_fft, NULL,
    "The constructor's `refine_n_fft`.\n", NULL },
  { "refine_zero_pad", (getter)AsyncDsssReceiver_getprop_refine_zero_pad, NULL,
    "The constructor's `refine_zero_pad`.\n", NULL },
  { "refine_sequential", (getter)AsyncDsssReceiver_getprop_refine_sequential,
    NULL, "The constructor's `refine_sequential`.\n", NULL },
  { "refine_max_n_blocks",
    (getter)AsyncDsssReceiver_getprop_refine_max_n_blocks, NULL,
    "The constructor's `refine_max_n_blocks`.\n", NULL },
  { "carrier_freq_hz", (getter)AsyncDsssReceiver_getprop_carrier_freq_hz, NULL,
    "The constructor's `carrier_freq_hz`.\n", NULL },
  { "reacquire", (getter)AsyncDsssReceiver_getprop_reacquire, NULL,
    "The constructor's `reacquire`.\n", NULL },
  { "doppler_rate", (getter)AsyncDsssReceiver_getprop_doppler_rate, NULL,
    "The constructor's `doppler_rate`.\n", NULL },
  { "refine", (getter)AsyncDsssReceiver_getprop_refine, NULL,
    "The constructor's `refine`.\n", NULL },
  { "fade_hold_s", (getter)AsyncDsssReceiver_getprop_fade_hold_s,
    (setter)AsyncDsssReceiver_setprop_fade_hold_s,
    "The hold time in force, seconds: `fade_hold_s`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_async_dsss_receiver_set_fade_hold_s``\n"
    "    refuses the value by returning non-zero. The exception message is\n"
    "    ``fade_hold_s must be finite and >= 0, and at least one sample long\n"
    "    with reacquire on``, with the return code appended.\n",
    NULL },
  { "max_errors", (getter)AsyncDsssReceiver_getprop_max_errors, NULL,
    "Wrong bits a frame's marker may have and still be found.\n", NULL },
  { "target_errors", (getter)AsyncDsssReceiver_getprop_target_errors, NULL,
    "Bad frames after which `enough` reads true.\n", NULL },
  { "conf", (getter)AsyncDsssReceiver_getprop_conf, NULL,
    "Confidence of fer()'s interval.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
AsyncDsssReceiverObj_destroy (AsyncDsssReceiverObject *self,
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
      dp_async_dsss_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
AsyncDsssReceiverObj_enter (AsyncDsssReceiverObject *self,
                            PyObject                *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
AsyncDsssReceiverObj_exit (AsyncDsssReceiverObject *self, PyObject *args)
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
      dp_async_dsss_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef AsyncDsssReceiverObj_methods[] = {

  { "steps", (PyCFunction)(void *)AsyncDsssReceiverObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Stream raw cf32 samples; emit demodulated symbols once tracking.\n"
    "\n"
    "**No symbol is dropped** while the code loop stays within its rate\n"
    "headroom (dp_dll_steps_max_out(): twice nominal); a loop past it, as\n"
    "one acquiring can be, drops partials inside the Dll, before they reach\n"
    "this receiver. Symbols held by an earlier call are delivered first, in\n"
    "order. A call consumes its input only when nothing stays held after\n"
    "that and its symbols fit: `P(x_len)` (see\n"
    "dp_async_dsss_receiver_steps_max_out()) is at most the room left in out\n"
    "plus the store, which holds what one call of a code period can produce.\n"
    "What does not fit in out is held for the next call. A call that cannot\n"
    "consume returns what it delivered and takes nothing:\n"
    "dp_async_dsss_receiver_get_consumed() reads 0, and the caller calls\n"
    "again with the same x. A C caller that sizes out below\n"
    "dp_async_dsss_receiver_steps_max_out() for a call longer than a code\n"
    "period meets this every time, so it must check consumed() or size out\n"
    "from that function, as the Python binding does.\n"
    "\n"
    "Drives the state machine. It emits nothing while searching or refining\n"
    "(an empty return is normal, not an error): a hit seeds the refine\n"
    "chain, which sharpens the coarse Doppler estimate, and only once it has\n"
    "decided is the live tracking chain built and demodulation begins. A hit\n"
    "inside a call hands the rest of the call straight to the refine chain,\n"
    "so no sample is dropped there; at the refine's end, what the refine did\n"
    "not consume of the last call goes on to the live chain. Accepts any\n"
    "block size; state carries across calls, so a capture can be fed in\n"
    "frames of any length with no seam. Lost (after the release rule fires)\n"
    "consumes the samples and emit nothing, so the feeding loop is the same\n"
    "in every state; while tracking, the release clock runs on the two lock\n"
    "flags after every code period, or on the symbol lock flag alone with\n"
    "`reacquire` (see `fade_hold_s`). A release inside a call hands the rest\n"
    "of the call to the search, so nothing depends on how the input is cut\n"
    "into calls. Tracking emits symbols whether or not they are data: a\n"
    "noise false alarm can reach tracking and emit until the release rule\n"
    "lets it go -- or, at the default fade_hold_s of 0, until reset() -- and\n"
    "symbol lock (`symbol_locked`) is what says the symbols are a signal's,\n"
    "so read it rather than the count (#2439). Under the specification's\n"
    "coupled offset + 500 Hz/s Doppler ramp the pre-despread carrier loop\n"
    "removes the full carrier dynamics before the code loop, so the\n"
    "recovered constellation lands cleanly on the BPSK real axis.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input cf32 samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output symbols; caller provides max_out capacity.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of symbols written: held ones first, then this call's; 0\n"
    "    while searching, refining or lost with nothing held, or before a\n"
    "    full symbol's worth of input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> sf, chip, sym, spc = 1023, 3.069e6, 2700.0, 2\n"
    ">>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym\n"
    ">>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)\n"
    ">>> csign = np.where(code & 1, -1.0, 1.0)\n"
    ">>> rng = np.random.default_rng(21)\n"
    ">>> n = int(600 * tsym) + 4 * te            # 600 async BPSK symbols\n"
    ">>> idx = np.arange(n)\n"
    ">>> data = (rng.integers(0, 2, 604) * 2 - 1).astype(float)\n"
    ">>> si = np.clip((idx / tsym).astype(int), 0, 603)\n"
    ">>> t = idx / fs\n"
    "\n"
    "DSSS chips on a carrier sweeping at 500 Hz/s — the ramp the async\n"
    "receiver has to track:\n"
    "\n"
    ">>> sig = (data[si] * csign[(idx // spc) % sf]\n"
    "...        * np.exp(1j * 2 * np.pi * 0.5 * 500.0 * t * t))\n"
    ">>> cn0 = 20.0 + 10 * np.log10(sym)         # Es/N0 = 20 dB\n"
    ">>> sigma = np.sqrt(fs / 10 ** (cn0 / 10))\n"
    ">>> pre = 5 * te                            # noise-only lead-in\n"
    ">>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)\n"
    "...          + 1j * rng.standard_normal(pre + n))\n"
    ">>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)\n"
    "...      + noise.astype(np.complex64))\n"
    ">>> rx = AsyncDsssReceiver(\n"
    "...     code, chip_rate=chip, symbol_rate=sym, sample_rate=fs,\n"
    "...     cn0_dbhz=cn0, doppler_uncertainty=500.0, frame=None)\n"
    ">>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]\n"
    ">>> syms = np.concatenate([s for s in syms if len(s)])\n"
    ">>> rx.tracking                  # searched, refined, now tracking\n"
    "1\n"
    ">>> len(syms) > 300              # symbols recovered under the ramp\n"
    "True\n"
    "\n"
    "Nearly all the energy lands on I, so the BPSK phase is resolved:\n"
    "\n"
    ">>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))\n"
    "True\n" },
  { "steps_max_out", (PyCFunction)AsyncDsssReceiverObj_steps_max_out,
    METH_VARARGS,
    "steps_max_out(x_len) -> int\n"
    "\n"
    "The capacity that lets the next steps() call on x_len samples\n"
    "deliver everything it can: the symbols held, plus the most the call can\n"
    "produce.\n"
    "\n"
    "Sized to this, a call never holds and never refuses its input\n"
    "(dp_async_dsss_receiver_steps()), which is how the Python binding calls\n"
    "it. The most a call can produce, `P(x_len)`, is bounded by the chain's\n"
    "structure, not by the nominal rate:\n"
    "\n"
    "- the call runs at most `x_len + H` samples through the tracking chain,\n"
    "  `H = max(tsamps - 1, refine_hist_cap, srch_hist_cap)`: the carry, or\n"
    "  at a hand-over the refine ring's tail or the search history's;\n"
    "- the live Dll emits at most dp_dll_steps_max_out() of them, its own\n"
    "  bound, which carries its rate headroom;\n"
    "- the RateConverter emits at most `ceil(ratio x n) + 1` of `n` partials\n"
    "  (`ratio = sps x symbol_rate / (segments x chip_rate / code_len)`,\n"
    "  fixed by configuration), and MpskReceiver at most one symbol per\n"
    "  input;\n"
    "- a hand-over restarts the Dll and the RateConverter with fresh phases,\n"
    "  one more close and one more output: `ceil(segments x ratio) + 1`. A\n"
    "  call holds at most `N` of them: one, and with `reacquire` one more\n"
    "  for every `fade_hold_s` the call is long, since a signal handed over\n"
    "  inside the call is let go only past that.\n"
    "\n"
    "So `P(x_len) = ceil(ratio x dp_dll_steps_max_out(dll, x_len + H)) + 1 +\n"
    "N x (ceil(segments x ratio) + 1)`. It is 0 in a state that cannot reach\n"
    "the chain within a call: a search-only receiver\n"
    "(dp_async_dsss_receiver_set_search_only()) reports its hits and never\n"
    "seeds, a pooled receiver waits idle for a seed given between calls, and\n"
    "lost leaves only through reset(); so such a receiver consumes into any\n"
    "out, 0 included. A Debug build holds the bound to the chain: a call\n"
    "that produces more than it aborts (#2469).\n"
    "\n"
    "So it grows with the call: with its samples, and with `reacquire` by\n"
    "one hand-over's few symbols for each `fade_hold_s`. Ask again before a\n"
    "longer call; the answer for one length holds for every shorter one.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples the call will be given.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Held symbols plus `P(x_len)`; SIZE_MAX if that overflows.\n" },
  { "frames", (PyCFunction)(void *)AsyncDsssReceiverObj_frames,
    METH_VARARGS | METH_KEYWORDS,
    "frames(count=1, out=None) -> ndarray\n"
    "\n"
    "The good frames that ended in the last steps() call, one row each.\n"
    "\n"
    "The rows are FrameReader's, with one difference: `at` is the input\n"
    "sample the frame's marker begins at, counted from the first sample the\n"
    "receiver was given. It is counted back from the frame's last symbol and\n"
    "is as good as the timing loop: a small part of a symbol, more in a\n"
    "frame that arrives while the loop is still pulling in.\n"
    "\n"
    "A frame is given out by the call that brings its last symbol, whole and\n"
    "checked, whatever the calls were cut into, and also when steps() still\n"
    "holds that symbol because out was full. Frames are read from the first\n"
    "tracked symbol on: `locked` does not have to be up.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[Any] | None\n"
    "    Receives the rows.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    Rows written, 0 for a receiver with no frame. They are valid until\n"
    "    the next steps(), reset() or set_state().\n"
    "\n"
    "    One row per `dp_frame_reader_row_t` record, with fields:\n"
    "\n"
    "    at : int\n"
    "        the marker's first bit, counted from creation or reset()\n"
    "    n_bits : int\n"
    "        bits in the frame as described, the fields ahead of the marker "
    "included\n"
    "    data_bits : int\n"
    "        bits in its data field, 0 without one\n"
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
    "    inverted : int\n"
    "        the stream was complemented there\n"
    "    passed : int\n"
    "        1 when its check passed; 0 when it has none\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes\n"
    ">>> f = rx.frames()\n"
    ">>> f[\"data_bits\"].tolist()\n"
    "[16, 16, 16]\n"
    ">>> np.round(np.diff(f[\"at\"]) * 3000 / fs).tolist()    # in symbols\n"
    "[491.0, 491.0]\n" },
  { "frames_max_out", (PyCFunction)AsyncDsssReceiverObj_frames_max_out,
    METH_NOARGS,
    "frames_max_out() -> int\n"
    "\n"
    "Rows dp_async_dsss_receiver_frames() has ready.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The number of rows.\n" },
  { "frame_data", (PyCFunction)(void *)AsyncDsssReceiverObj_frame_data,
    METH_VARARGS | METH_KEYWORDS,
    "frame_data(i, out) -> ndarray\n"
    "\n"
    "A frame's payload: the bits of its data field, decoded.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    The frame's row in dp_async_dsss_receiver_frames().\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Receives the bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written, or 0 with why set: the last steps() gave out no such\n"
    "    frame, the receiver has no frame or its frame no data field, or out\n"
    "    is too short.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or ``frame_data\n"
    "    failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes\n"
    ">>> [np.packbits(rx.frame_data(i)).tobytes() for i in range(3)]\n"
    "[b'CD', b'EF', b'GH']\n" },
  { "frame_data_max_out", (PyCFunction)AsyncDsssReceiverObj_frame_data_max_out,
    METH_NOARGS,
    "frame_data_max_out() -> int\n"
    "\n"
    "Room for the data of any frame of the last steps(), in bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The length of the longest.\n" },
  { "frame_bits", (PyCFunction)(void *)AsyncDsssReceiverObj_frame_bits,
    METH_VARARGS | METH_KEYWORDS,
    "frame_bits(i, out) -> ndarray\n"
    "\n"
    "The whole frame, decoded, in the description's own layout.\n"
    "\n"
    "It is ready for the description's `read_field()`, and must not go\n"
    "through its `check()` or `deframe()` again. The bits ahead of the\n"
    "marker are the description's, not the signal's.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    The frame's row in dp_async_dsss_receiver_frames().\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Receives the bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written, or 0 with why set: the last steps() gave out no such\n"
    "    frame, the receiver has no frame, or out is too short.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or ``frame_bits\n"
    "    failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes\n"
    ">>> frame.read_field(rx.frame_bits(0), \"scid\")\n"
    "42\n" },
  { "frame_bits_max_out", (PyCFunction)AsyncDsssReceiverObj_frame_bits_max_out,
    METH_NOARGS,
    "frame_bits_max_out() -> int\n"
    "\n"
    "Room for any whole frame of the last steps(), in bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The length of the longest.\n" },
  { "end", (PyCFunction)AsyncDsssReceiverObj_end, METH_NOARGS,
    "end() -> None\n"
    "\n"
    "The recording is over: bring out what is still inside, and make\n"
    "good_frames, bad_frames and fer() final.\n"
    "\n"
    "A frame's last symbols are still in the receiver when its last sample\n"
    "has gone in. This brings them out, so read frames() once more after it:\n"
    "it has the frames that came out, as after steps(). A frame that failed\n"
    "its check waits in no count until no good one can cover its start; it\n"
    "counts as bad now. One the recording cut short is in no count: nobody\n"
    "can say whether it would have been good.\n"
    "\n"
    "The receiver then lets go of the signal, as when it is lost: it\n"
    "searches again, or with `reacquire` off stays lost until reset(), and\n"
    "the counts go on. The last symbols go to the frames only, not to the\n"
    "caller, and nothing of this is in the telemetry. When no signal is held\n"
    "there is nothing to bring out, and a search starts afresh.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)\n"
    ">>> n = int(4 * frame.nbits / 3000 * fs)     # four frames, no more\n"
    ">>> _ = rx.steps(tx.steps(n))\n"
    ">>> len(rx.frames())\n"
    "2\n"
    ">>> rx.end()\n"
    ">>> np.packbits(rx.frame_data(0)).tobytes()  # the last one\n"
    "b'GH'\n"
    ">>> rx.good_frames, rx.bad_frames\n"
    "(3, 0)\n" },
  { "fer", (PyCFunction)AsyncDsssReceiverObj_fer, METH_NOARGS,
    "fer() -> RateInterval record (p_hat, lo, hi, rel, conf, errors, "
    "symbols)\n"
    "\n"
    "Frame error rate of the frames found, with its exact interval.\n"
    "\n"
    "dp_frame_reader_fer() over everything received since creation or the\n"
    "last reset(), across losses of signal. Frames whose marker was missed\n"
    "are not in it, so take it as a lower limit. A signal that is lost adds\n"
    "to it: the frame under way counts as bad.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    The rate with its interval; 0 to 1 while no frame was counted.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes\n"
    ">>> r = rx.fer()\n"
    ">>> (r.errors, r.symbols)      # none bad of three\n"
    "(0, 3)\n" },
  { "seed", (PyCFunction)(void *)AsyncDsssReceiverObj_seed,
    METH_VARARGS | METH_KEYWORDS,
    "seed(chip_phase, doppler_hz_est, cn0_dbhz_est) -> None\n"
    "\n"
    "Take a detection from outside and start refining from it.\n"
    "\n"
    "The hand-off of docs/design/async-dsss-receiver.md §2.2: the three\n"
    "numbers a searcher's hit carries that this receiver uses --\n"
    "`dp_correlator_handoff_t`'s `chip_phase`, `doppler_hz_est` and\n"
    "`cn0_dbhz_est` -- exactly as its own hit would have produced them\n"
    "(`steps()` calls this on its own hit). `chip_phase` is the code's\n"
    "instantaneous phase in chips, Dll's convention, at the FIRST sample of\n"
    "the next `steps()` call; dp_correlator_build_handoff() makes it from a\n"
    "hit's lag. The refine chain is restarted from the seed and the state\n"
    "becomes refining; the unconsumed tail is the caller's to feed.\n"
    "\n"
    "Accepted is not tracked: with the fine hand-over on, a seed that its\n"
    "check does not confirm is refused at the refine's decision, counted in\n"
    "status().refused_hits, and the receiver goes back to searching (idle,\n"
    "in a pool), where seed() is accepted again. A false alarm ends that\n"
    "way, and so does a signal that has gone. A real signal can too: the\n"
    "fine hand-over is designed to miss at most 1 -\n"
    "DP_ASYNC_DSSS_RX_FINE_P_HO of them at the design C/N0, and misses more\n"
    "below it. The search restarts at the sample tracking would have started\n"
    "from, and its first dwell at the next block boundary\n"
    "(dp_async_dsss_receiver_get_coherent_bins()); from there it is the\n"
    "search any receiver on that stream runs. What the refine used, and what\n"
    "lies before the boundary, is not searched. A caller that seeds from its\n"
    "own search watches for that state. An estimator's check can pass on\n"
    "noise, each at a rate designed to be the receiver's `pfa`; such a seed\n"
    "is tracked until the release rule frees the receiver. With `refine`\n"
    "false, or on a receiver with no fine hand-over (`m` other than 2), the\n"
    "seed is tracked without being confirmed.\n"
    "\n"
    "Refused (`DP_ERR_INVALID`, nothing changes) on a receiver that is not\n"
    "waiting for one -- refining, tracking or lost -- because \"assigned\n"
    "once\" is a property of the object, not of the caller's bookkeeping;\n"
    "`reset()` releases it. Accepted while searching: an outside hit simply\n"
    "beats the receiver's own. Also refused outside the seed domain,\n"
    "dp_async_dsss_receiver_seed_ok().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "chip_phase : float\n"
    "    Code phase at the next sample, chips, in `[0, code_len)`.\n"
    "doppler_hz_est : float\n"
    "    Coarse Doppler estimate, Hz (the refine stage sharpens it).\n"
    "cn0_dbhz_est : float\n"
    "    The hit's C/N0 estimate, dB-Hz; reported back by\n"
    "    get_cn0_dbhz_est(), unchanged until reset().\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``seed refused: the receiver already holds an assignment (refining,\n"
    "    tracking or lost -- reset() releases it), or chip_phase is outside\n"
    "    [0, code_len), or doppler_hz_est is not finite and below\n"
    "    sample_rate / 2 in magnitude``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,\n"
    "...                        symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                        frame=None)\n"
    ">>> rx.seed(chip_phase=512.25, doppler_hz_est=-1500.0,\n"
    "...         cn0_dbhz_est=48.0)\n"
    ">>> (rx.refining, rx.doppler_hz, rx.cn0_dbhz_est)\n"
    "(1, -1500.0, 48.0)\n"
    "\n"
    "Already assigned -- refused until reset():\n"
    "\n"
    ">>> rx.seed(0.0, 0.0, 48.0)      # doctest: +ELLIPSIS\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: seed refused: ...\n"
    ">>> rx.reset()\n"
    "\n"
    "A chip phase must be inside the code, `[0, code_len)`:\n"
    "\n"
    ">>> rx.seed(1023.0, 0.0, 48.0)   # doctest: +ELLIPSIS\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: seed refused: ...\n" },
  { "status", (PyCFunction)AsyncDsssReceiverObj_status, METH_NOARGS,
    "status() -> ReceiverStatus record (state, doppler_hz, chip_phase, "
    "code_rate, cn0_dbhz_est, code_locked, locked, symbol_locked, "
    "carrier_locked, demod_carrier_locked, sync_locked, lock_metric, "
    "lock_threshold, car_last_error, mpsk_last_error, state_samples, "
    "both_down_samples, refused_hits, carrier_lock_n_noncoh, polarity_known)\n"
    "\n"
    "Read the status record, by value: the state; where the emitter is\n"
    "now (the live carrier), its chip phase, code rate and C/N0; the five\n"
    "lock flags with the symbol-lock metric and threshold; both carrier\n"
    "residuals; and the two clocks in input samples (since the state was\n"
    "entered; both flags down without a break).\n"
    "\n"
    "Cheap and allocation-free: every field is a read of live state. The\n"
    "one-at-a-time getters report the same fields, `doppler_hz` apart (see\n"
    "the record), and the three loop flags past `locked` are published here\n"
    "alone; this is the face a controller reads. No timestamp: the clocks\n"
    "are in input samples, and the holder, which owns the sample clock,\n"
    "stamps the record.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "ReceiverStatus\n"
    "    The record, by value.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,\n"
    "...                        symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                        frame=None)\n"
    ">>> st = rx.status()\n"
    ">>> (st.state, st.doppler_hz, st.code_locked, st.locked)   # searching\n"
    "(0, 0.0, 0, 0)\n"
    ">>> (st.carrier_locked, st.demod_carrier_locked, st.sync_locked)\n"
    "(0, 0, 0)\n"
    ">>> rx.seed(chip_phase=100.0, doppler_hz_est=-250.0, cn0_dbhz_est=50.0)\n"
    ">>> st = rx.status()\n"
    ">>> (st.state, round(st.doppler_hz, 6), st.cn0_dbhz_est)  # refining\n"
    "(1, -250.0, 50.0)\n"
    ">>> _ = rx.steps(np.zeros(2046, np.complex64))\n"
    ">>> rx.status().state_samples                             # since seed\n"
    "2046\n" },
  { "configure_search_raw",
    (PyCFunction)(void *)AsyncDsssReceiverObj_configure_search_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_search_raw(doppler_bins, n_noncoh) -> None\n"
    "\n"
    "Pin the embedded search's grid directly. Forwards to\n"
    "`dp_correlator_configure_search_raw()` -- the escape hatch under this\n"
    "object's `symbol_rate`-driven auto-sizing, for a power user who wants a\n"
    "specific `(doppler_bins, n_noncoh)`. The pin replaces the whole\n"
    "auto-sized grid, the window-tiled search included. Only meaningful\n"
    "while searching; the search does not run again until the next\n"
    "`reset()`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "doppler_bins : int\n"
    "    The coherent depth to pin, in `[1, reps]`: 1, as the receiver's\n"
    "    continuous engine has `reps = 1`.\n"
    "n_noncoh : int\n"
    "    Non-coherent looks accumulated per grid cell (1..256); more looks\n"
    "    buys sensitivity at the cost of dwell, replacing the auto-sized\n"
    "    count.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``DP_ERR_INVALID``. The exception message is\n"
    "    ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh\n"
    "    in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks\n"
    "    (n_noncoh > 1) need rate_hypotheses 1``.\n"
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
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> rx.configure_search_raw(doppler_bins=1, n_noncoh=16)  # pin it\n"
    ">>> rx.refining                # still searching, on the pinned grid\n"
    "0\n" },
  { "set_refine_min_blocks",
    (PyCFunction)(void *)AsyncDsssReceiverObj_set_refine_min_blocks,
    METH_VARARGS | METH_KEYWORDS,
    "set_refine_min_blocks(n_blocks) -> None\n"
    "\n"
    "Floor the refine's dwell at n_blocks, whatever the detection sizing\n"
    "asks (docs/design/async-dsss-receiver-measurements.md §12.16, #1265).\n"
    "\n"
    "A block is `refine_n_fft / refine_samples_per_symbol` symbols of time\n"
    "(16 by default, 5.33 ms at 3 ksym/s).\n"
    "\n"
    "With the fine estimate on, the dwell is that estimate's design or this\n"
    "floor, whichever is the longer, rounded up to whole code periods. At\n"
    "the CCSDS 415.1-B-1 point the design is 41 blocks at 2.2 GHz and 44 at\n"
    "2.8 GHz, so the default floor does nothing there. A longer floor waits\n"
    "longer; the estimate is still of the latest dwell the design asks for.\n"
    "\n"
    "With it off, CarrierAcquisition's dwell is sized for DETECTION at the\n"
    "derated C/N0 (`cn0_dbhz - refine_design_margin_db`), so it shortens as\n"
    "the C/N0 rises -- two blocks at 45 dB-Hz with the shipped margin --\n"
    "while the noise of the estimate it hands the tracking chain does not\n"
    "shorten with it: 210 Hz at two blocks against a chain that pulls in\n"
    "from a few hundred, so one hand-over in sixty landed outside and\n"
    "tracked the code with the carrier never locked. Seven blocks (the\n"
    "default and the floor dwell of\n"
    "docs/design/async-dsss-receiver-measurements.md §12.10) hold the\n"
    "estimate to 77 Hz.\n"
    "\n"
    "Applied to the next seed -- a receiver already refining keeps its\n"
    "dwell. A mutator's value, so it travels in the state blob (#2022).\n"
    "`n_blocks` of 0 removes the floor; the value is clamped by\n"
    "`refine_max_n_blocks` where that cap is lower.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_blocks : int\n"
    "    The floor, blocks.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_refine_min_blocks failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,\n"
    "...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, "
    "cn0_dbhz=60.0,\n"
    "...                        frame=None)\n"
    ">>> rx.refine_min_blocks                     # the default floor\n"
    "7\n"
    ">>> rx.set_refine_min_blocks(12)\n"
    ">>> rx.refine_min_blocks\n"
    "12\n" },
  { "configure_reference",
    (PyCFunction)(void *)AsyncDsssReceiverObj_configure_reference,
    METH_VARARGS | METH_KEYWORDS,
    "configure_reference(window_len) -> None\n"
    "\n"
    "Resolve the 180 degree ambiguity from a known code-only window.\n"
    "\n"
    "A frame opens with `window_len` code-only symbols (the code alone, data\n"
    "bit 0), whose truth the receiver knows. The carrier can lock at either\n"
    "0 or pi, so the demodulated payload may arrive inverted. This finds the\n"
    "window in the output: the decisions of the most recent `min(window_len,\n"
    "126)` symbols are counted for transitions, and a count below the\n"
    "threshold sized by dp_det_transition_threshold() at a decision error of\n"
    "0.019 and a 5e-4 target declares a window. The polarity is the sign of\n"
    "the summed real parts over that same span, and the receiver's outputs\n"
    "from there on are multiplied by it. The window is data bit 0, which the\n"
    "library's 1 - 2b map reads +1, so a window that sums negative is an\n"
    "inverted lock. It is recomputed at every detection and held in between.\n"
    "Until the first one the outputs are unflipped. Losing the symbol lock\n"
    "starts the search for a window over\n"
    "(dp_async_dsss_receiver_get_polarity_known()).\n"
    "\n"
    "A decision is one output of the receiver, which emits one output per\n"
    "symbol.\n"
    "\n"
    "The bound. The receiver knows only \"a data-free window of N symbols\",\n"
    "so it cannot tell a code window from payload with the same run, and it\n"
    "does not try: any run of identical decisions at least `span` long is\n"
    "taken as a window. Three cases follow from that.\n"
    "\n"
    "- A run of zeros is harmless: it reads as the gap does, so the polarity\n"
    "  it sets is the one the frame had.\n"
    "- A run of ones of at least `span` decisions inverts the output until\n"
    "  the next window is declared.\n"
    "- Random payload has about half its pairs transitioning, far above the\n"
    "  threshold, and never declares.\n"
    "\n"
    "The span is the design choice that sets how long a run it takes, so it\n"
    "is measured, not argued. Gating the declaration on the frame position\n"
    "was considered and refused: it needs the frame period, which varies\n"
    "with the data length and the user's framing, and it would tie the\n"
    "receiver to one frame layout.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "window_len : int\n"
    "    Code-only symbols at a frame's start: 0 switches the reference off\n"
    "    (the default). Otherwise the window is refused when no transition\n"
    "    count meets the target at its span, min(window_len, 126). Every\n"
    "    window of 43 or more is taken, and 1 is always refused; the windows\n"
    "    below 43 are the threshold's answer and are not a contract. The 415\n"
    "    frame passes DP_CCSDS_415_CODE_ONLY_SYM (275).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``configure_reference failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> rx.configure_reference(window_len=275)  # the 415 frame's window\n"
    ">>> rx.configure_reference(window_len=0)    # and off again\n" },
  { "configure_lock_raw",
    (PyCFunction)(void *)AsyncDsssReceiverObj_configure_lock_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock_raw(up_thresh, down_thresh, n_looks, alpha, n_up, n_down) "
    "-> None\n"
    "\n"
    "Re-tune the live-tracking Dll's code-lock detector directly.\n"
    "Forwards to `dp_dll_configure_lock_raw()` on the live tracking Dll (the\n"
    "one behind `get_code_locked()`), NOT the refine-stage collection Dll.\n"
    "It retunes the pass the receiver is in: every start of the chain (a\n"
    "seed, the hand-over, reset() or configure_chain_raw()) puts back the\n"
    "rule sized for the grid, so call it once tracking. The detector is the\n"
    "hysteretic lockdet over the DLL's per-N-look CFAR statistic — the\n"
    "levels and verify counts trade declare latency against false-alarm\n"
    "rate.\n"
    "\n"
    "The rule this replaces is sized when the chain is built, from rates the\n"
    "application chooses, by the detection module and not here: the\n"
    "non-coherent count by dp_det_n_noncoh() (at the detection and\n"
    "false-alarm probabilities, and the design C/N0) and the drop count by\n"
    "dp_det_verify_count() (at its miss probability and false-drop budget),\n"
    "handed to dp_dll_configure_lock(). The values are set in\n"
    "adr_build_track_chain() (async_dsss_receiver_core.c); this header does\n"
    "not restate them.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "up_thresh : float\n"
    "    CFAR-statistic level to declare code lock (hit when the statistic\n"
    "    exceeds it).\n"
    "down_thresh : float\n"
    "    Level below which a look is a miss; choose <= up_thresh for level\n"
    "    hysteresis.\n"
    "n_looks : int\n"
    "    Looks per decision — the DLL's non-coherent integration depth\n"
    "    feeding one statistic.\n"
    "alpha : float\n"
    "    EMA smoothing coefficient on the lock statistic (0..1); smaller is\n"
    "    smoother/slower.\n"
    "n_up : int\n"
    "    Consecutive hits required to declare lock.\n"
    "n_down : int\n"
    "    Consecutive misses required to drop lock.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> rx.configure_lock_raw(up_thresh=0.4, down_thresh=0.2, n_looks=20,\n"
    "...                       alpha=0.1, n_up=5, n_down=3)\n"
    ">>> rx.tracking                       # undone at the next hand-over\n"
    "0\n" },
  { "configure_chain_raw",
    (PyCFunction)(void *)AsyncDsssReceiverObj_configure_chain_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_chain_raw(segments, sps, n) -> None\n"
    "\n"
    "Pin the live-tracking despread/resample/demod grid directly. The\n"
    "escape hatch for the composition-specific knob: `segments` (the live\n"
    "Dll's tracking parameter) and `sps`/`n` (MpskReceiver's samples and\n"
    "terminal outputs per symbol) are independently overridable, still\n"
    "bridged by a freshly-sized `RateConverter` and never coupled to each\n"
    "other. While searching/refining it re-pins the grid used to build the\n"
    "next tracking chain; once tracking it rebuilds `dll`/`rc`/`rx` in\n"
    "place, allocating every replacement before adopting it, and re-seeds\n"
    "the rebuilt chain from the carrier status() reports, so a retune keeps\n"
    "the signal it was tracking.\n"
    "\n"
    "The new grid is checked as create() checked the first, before anything\n"
    "is rebuilt, and refused with the receiver left on its prior grid: the\n"
    "Dll's domain at segments, sps >= 2, a symbol period of at most 2^20 Dll\n"
    "partials, which the Dll's aid would otherwise refuse mid-build\n"
    "(doppler#2103), and an n MpskReceiver would refuse (#2421). Still an\n"
    "abort: an allocation failure in the rebuild (doppler#2112).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "segments : int\n"
    "    Live-tracking Dll segments per code period.\n"
    "sps : int\n"
    "    MpskReceiver samples per symbol (the resample target), >= 2.\n"
    "n : int\n"
    "    MpskReceiver's terminal outputs per symbol (`m_out`): inside\n"
    "    dp_ratesync_m_ok() (even, 2..8) and at most sps --\n"
    "    dp_mpsk_rx_m_out_ok(), the rule create()'s own derived `n`\n"
    "    satisfies, so get_n() always re-applies (doppler#2650). It need not\n"
    "    divide sps.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``configure_chain_raw failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> rx.configure_chain_raw(segments=6, sps=8, n=8)  # re-pin the chain\n"
    ">>> rx.segments                       # tracking grid updated in place\n"
    "6\n" },
  { "reset", (PyCFunction)AsyncDsssReceiverObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Return to the searching state. Resets the embedded search and\n"
    "restarts the refine-stage chain and the live tracking chain from their\n"
    "placeholder seed (phase 0, no Doppler). A receiver that has locked\n"
    "cannot be \"reset back to tracking the same signal,\" only back to\n"
    "searching -- every object's reset() semantics in this codebase.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> rx.reset()                 # abort any lock, hunt from scratch\n"
    ">>> (rx.tracking, rx.refining, rx.chip_phase)   # all cleared\n"
    "(0, 0, 0.0)\n" },
  { "set_telemetry", (PyCFunction)(void *)AsyncDsssReceiverObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context across the receiver's loops,\n"
    "and register the receiver's own lifecycle and symbol-lock decision.\n"
    "\n"
    "A record's sample is the input sample on which what it reports\n"
    "happened, whatever blocks the input came in; dp_tlm_set_now() gives a\n"
    "block's first sample its number. What is reported once a call is only\n"
    "the AGC of the demodulator, \".demod.agc.*\", on the call's first "
    "sample.\n"
    "\n"
    "The receiver's status, under the prefix, once a code period of its\n"
    "nominal length, counted from its first sample, and again at each change\n"
    "of state, on the last sample before it. While it searches, a period is\n"
    "reported once no hit can reach back to it, so up to a push or two after\n"
    "its samples went in, and with its own sample all the same:\n"
    "\n"
    "- \"<prefix>.state\" -- the state on that sample, the "
    "DP_ASYNC_DSSS_RX_*\n"
    "  value: 0 searching, 1 refining, 2 tracking, 3 idle (a pooled receiver\n"
    "  holding nothing), 4 lost (status().state);\n"
    "- \"<prefix>.handover_hz\" -- the Doppler the chain was built from, Hz\n"
    "  (dp_async_dsss_receiver_get_doppler_hz()): 0 before a seed, the\n"
    "  seed's while refining, the refined value from the hand-over on, and 0\n"
    "  again after a refused hand-over or a reset(), which return the\n"
    "  receiver to searching (idle in a pool). A record is a float, so it\n"
    "  resolves about 0.5 Hz near 5 MHz. Not the live carrier:\n"
    "  status().doppler_hz reads that, and \".car.freq\" and \".car.nco\" "
    "are\n"
    "  the carrier loop's own view of it, in cycles a sample at the input\n"
    "  rate, so times chip_rate * spc for Hz;\n"
    "- \"<prefix>.refused\" -- the hits refused as seeds and the seeds the\n"
    "  refine declined, so far (status().refused_hits);\n"
    "- \"<prefix>.ho_src\" -- which estimate the live chain was built from, "
    "a\n"
    "  DP_ASYNC_DSSS_RX_HO_* value (0 none since the seed, 1 the seed's, 2\n"
    "  CarrierAcquisition's, 3 the fine estimate's);\n"
    "- \"<prefix>.ref_fine.hz\", \".snr_db\", \".thr_db\", \".n\" -- the "
    "fine\n"
    "  hand-over's estimate (Hz, against the seed), its peak-to-mean, the\n"
    "  threshold that is checked against and how many sums it was made of,\n"
    "  once at the refine's decision, whether or not the check passed;\n"
    "- \"<prefix>.acq.fill\" -- how much of the search's current dwell is "
    "in,\n"
    "  0 to 1, while searching: it falls back when a dwell is decided, which\n"
    "  is when the \".acq\" records come;\n"
    "- \"<prefix>.cn0\" -- the C/N0 while tracking, dB-Hz, once per decision\n"
    "  of the code lock, on the sample that closed the code period it was\n"
    "  made in. It is \"<prefix>.code.lock\" in dB-Hz and not a second\n"
    "  reading: the two rise and fall together. dp_dll_get_sample_snr() is\n"
    "  the ratio, with its spread, and dp_det_snr_to_cn0() puts it over the\n"
    "  sample rate. It is the signal as despread, so it goes down with a\n"
    "  fade and through a coast; an estimate of 1 Hz or less, which noise\n"
    "  alone gives about half the time, reads 0. The seed's own estimate is\n"
    "  in status().cn0_dbhz_est;\n"
    "- \"<prefix>.phase.car\" -- the pre-despread carrier NCO's phase on the\n"
    "  record's sample, cycles in [0, 1), exact: the loop steers only at a\n"
    "  period's end. Only while tracking;\n"
    "- \"<prefix>.phase.code\" -- the code NCO's prompt phase on the "
    "record's\n"
    "  sample, chips, exact to within a code-loop update inside the period.\n"
    "  Only while tracking. It is the code NCO's word, the START of a\n"
    "  sample's dwell; the Dll takes its prompt at the dwell's CENTRE, half\n"
    "  an increment later (dp_dll_tap_base(), dp_nco_dwell_center(): the\n"
    "  zero-order-hold rule). So a prompt on the continuous code phase reads\n"
    "  here half a sample BEFORE it (0.5 chip_rate / fs chips), with no\n"
    "  correlation lost -- measured in the pull-in captures, -0.186 chip at\n"
    "  2.69 samples a chip (0.500 sample) and -0.148 at 3.42 (0.505).\n"
    "\n"
    "A caller who knows the transmitted carrier and code phase on that\n"
    "sample subtracts the two phases for the loops' true errors -- the\n"
    "stress the discriminator outputs \".car.e\" and \".code.e\" only "
    "estimate.\n"
    "\n"
    "The axis every stage shares is the code epoch:\n"
    "\n"
    "- \"<prefix>.epoch.n\" -- the number of each code period, from the "
    "first\n"
    "sample after the attach, on the sample that closed it. While the\n"
    "receiver searches the count runs on the nominal period; while it\n"
    "refines or tracks each close is where the running despreader's code NCO\n"
    "wrapped, so the number follows the emitter's code, Doppler and all. A\n"
    "number is the distance from the last placed close in nominal periods,\n"
    "not one more than the last: where a despreader starts, at a seed and at\n"
    "a hand-over, it can skip one, and at a hand-over repeat one. A close\n"
    "that cannot be placed (the hand-over moved the code across its wrap)\n"
    "takes the next number. The count starts over at an attach, a reset()\n"
    "and a set_state(), and is not in the blob. A record is a float, so the\n"
    "number is exact to 2^24, over an hour at 4,000 epochs a second.\n"
    "\n"
    "Every other record is the same with and without a set_state() in\n"
    "between, when the telemetry is attached before it, but for one: a\n"
    "reset(), a pool's included, or a seed() of the caller's own is not told\n"
    "when the state was taken before the next sample. The next code period's\n"
    "status has the new state, and \".polarity_known\" goes without its 0. A\n"
    "seed a pool gave is told, but not the reset() it may have given the\n"
    "same receiver just before.\n"
    "\n"
    "A record belongs to the first epoch that closes on its sample or later.\n"
    "The code loop's are on the sample that closes one; a symbol,\n"
    "asynchronous to the code, is on the sample of the partial sum it came\n"
    "out with. That is when the receiver finished it, on the grid of its\n"
    "partials, each a code period / `segments` long, and not the sample it\n"
    "was sent on: it was sent earlier, by the filters' delay.\n"
    "\n"
    "While the receiver refines, once a sum and in order:\n"
    "\n"
    "- \"<prefix>.ref_fine.i\" and \".ref_fine.q\" -- the despread sums the "
    "fine\n"
    "  estimate is made from, before they are squared, in units of the\n"
    "  refine Dll's running output level. An epoch has as many as the fine\n"
    "  design chose (dp_async_dsss_receiver_fine_t::k), each the mean of an\n"
    "  equal share of the refine Dll's segments, and the k-th record in the\n"
    "  epoch's group is sum k: Ccsds415Receiver has 5, each the mean of 2 of\n"
    "  its 10 segments. A dwell longer than the estimate keeps\n"
    "  (\".ref_fine.n\") used its last ones;\n"
    "- \"<prefix>.ref_fine.fill\" -- how much of the refine's dwell is in, 0\n"
    "  to 1, once an epoch.\n"
    "\n"
    "Each loop reports under the prefix, at its own update rate:\n"
    "\n"
    "- \"<prefix>.car\" -- the chip-domain carrier loop\n"
    "  (dp_carrier_nda_set_telemetry(): \".lock\", \".e\", \".freq\", "
    "\".locked\",\n"
    "  \".nco\"; \".e\" is the raw discriminator, slope 2, so twice the "
    "phase\n"
    "  error in radians near lock, and \".lock\" the last block's ratio of\n"
    "  sums), once per carrier update: once a code period. While it coasts\n"
    "  nothing is measured, and only \".freq\" and \".locked\" are reported,\n"
    "  once a code period, each the value held;\n"
    "- \"<prefix>.code\" -- the code loop (dp_dll_set_telemetry(): \".e\",\n"
    "  \".rate\", \".lock\", \".locked\", \".nco\", the lock statistic's two "
    "terms\n"
    "  \".prompt_amp\" and \".offset_pwr\", and the correlation beside the\n"
    "  prompt, \".early\" and \".late\"), once per code period (with the "
    "symbol\n"
    "  aid on, the last steer held);\n"
    "- \"<prefix>.code.steer\" -- the code loop's filter at each steer of "
    "the\n"
    "  symbol aid (dp_dll_set_steer_telemetry(): \".e\", \".prop\", "
    "\".integ\",\n"
    "  \".ctrl\", \".aid\"), the loop's own cadence;\n"
    "- \"<prefix>.demod\" -- the symbol-domain demodulator\n"
    "  (dp_mpsk_receiver_set_telemetry(): its lock, the symbols' phase error\n"
    "  \".demod.car.e\" and its flag \".demod.car.locked\", its timing loop, "
    "the\n"
    "  symbols, its AGC), once per recovered symbol (the AGC's pair once per\n"
    "  gain update);\n"
    "- \"<prefix>.acq\" -- the acquisition engine\n"
    "  (dp_correlator_set_telemetry()), once per decided dwell;\n"
    "- \"<prefix>.rc\" -- the rate converter between the code loop and the\n"
    "  demodulator (dp_RateConverter_set_telemetry()). It reports only an\n"
    "  AGC, and this receiver builds it without one, so it registers no\n"
    "  probes;\n"
    "- \"<prefix>.sym.lock\" and \"<prefix>.sym.locked\" -- the receiver's "
    "own\n"
    "  symbol-lock metric (dp_async_dsss_receiver_get_lock_metric()) and its\n"
    "  decision (dp_async_dsss_receiver_get_symbol_locked()), the one its\n"
    "  users act on, once per emitted symbol; \"<prefix>.sym.num\" and\n"
    "  \"<prefix>.sym.den\", the two sums of the block now filling (0 at a\n"
    "  block's end, when their ratio becomes \".sym.lock\"), on the same\n"
    "  symbols;\n"
    "- \"<prefix>.despread.i\" and \".despread.q\" -- the despread signal "
    "while\n"
    "  tracking, after the carrier is taken off and before the demodulator,\n"
    "  in units of the code loop's running output level: the sums a code\n"
    "  period that \".ref_fine.i\" and \".q\" are while refining, each the "
    "mean\n"
    "  of an equal share of the loop's segments and on the sample that\n"
    "  closed it; a segment each where the refine makes no such sums. A\n"
    "  phase jump turns them, a residual carrier spins them, and data flips\n"
    "  their sign. They go on through a coast;\n"
    "- \"<prefix>.ref\" -- CarrierAcquisition's\n"
    "  (dp_carrier_acq_set_telemetry(): \".stat\", \".thr\", \".hz\", "
    "\".n\",\n"
    "  \".ready\"), once per tested block while refining: registered only on "
    "a\n"
    "  receiver whose refine runs it, the fine estimate off.\n"
    "- \"<prefix>.state\", \"<prefix>.handover_hz\", \"<prefix>.refused\",\n"
    "  \"<prefix>.ho_src\", \"<prefix>.phase.car\" and "
    "\"<prefix>.phase.code\" --\n"
    "  the lifecycle (a dp_async_dsss_rx_state_t), the Doppler the chain was\n"
    "  built from (Hz), the refused hits, the hand-over's source\n"
    "  (DP_ASYNC_DSSS_RX_HO_*) and, while tracking, the loops' NCO phases\n"
    "  (cycles, chips), with the status;\n"
    "- \"<prefix>.had_lock\", \"<prefix>.coast\" and \"<prefix>.hold\" -- the "
    "loop\n"
    "  control the receiver decides once a code period from the code and\n"
    "  symbol flags, each 0 or 1: whether both have been up together since\n"
    "  the seed (from then on the loops coast rather than run free), whether\n"
    "  this period coasts (both down: the carrier restored to its hold\n"
    "  point's frequency, running on from the phase it has, the code loop\n"
    "  dead-reckoning -- one decision drives both loops), and whether this\n"
    "  period re-marked the code loop's hold point (both up; always 0 with\n"
    "  carrier_freq_hz set, where the seed's stays; the carrier's moves\n"
    "  whenever both are up); once per code period while tracking;\n"
    "- \"<prefix>.polarity_known\" -- whether the sign of the symbols is\n"
    "  known, 0 or 1 (dp_async_dsss_receiver_get_polarity_known()), as each\n"
    "  period begins; always 0 with the reference off; once per code period\n"
    "  while tracking, and with the change of state after a reset();\n"
    "- \"<prefix>.release\" -- the release clock: how long both flags have\n"
    "  been down (the symbol flag alone with reacquire), as a fraction of\n"
    "  the hold time, so the receiver is released once it passes 1; 0 while\n"
    "  a flag is up and when there is no release rule. With the status, and\n"
    "  on the last sample of the code period that released it.\n"
    "\n"
    "The carrier and code loops report their filters two ways: \".car.freq\"\n"
    "and \".code.rate\" are the integrators, each loop's frequency memory,\n"
    "which a coast holds; \".car.nco\" and \".code.nco\" are the complete\n"
    "commands the NCOs run at, the proportional term (and the code loop's\n"
    "carrier aid) included. \".demod.sync.rate\" is the timing loop's "
    "output,\n"
    "and \".e\" is each discriminator's input to its filter.\n"
    "\n"
    "The attachment is a REQUEST kept on the receiver: a seed restarts the\n"
    "loops it holds, attached as they are, and a new grid's loops\n"
    "(configure_chain_raw()) are attached again under the same names (so the\n"
    "same probe ids). Records are therefore continuous across re-seeds, and\n"
    "a reset keeps the attachment too.\n"
    "\n"
    "Setup path, never hot; the context is borrowed and must outlive the\n"
    "attachment, and the receiver must step on one thread (SPSC rules in\n"
    "dp_tlm/dp_tlm_core.h). Passing NULL detaches every loop.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix; NULL means \"rx\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th event on each probe; >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "MemoryError\n"
    "    If the C call returns ``DP_ERR_MEMORY``. The exception message is\n"
    "    ``set_telemetry: the attach could not allocate (its scratch\n"
    "    context, or a loop's own); the receiver is unchanged``.\n"
    "ValueError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``set_telemetry failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> rx.set_telemetry(tlm, \"rx\")\n"
    ">>> sorted(p for p in tlm.probe_names if p.startswith((\"rx.car\",\n"
    "...                                                    \"rx.code\")))\n"
    "['rx.car.e', 'rx.car.freq', 'rx.car.freq_rate', 'rx.car.freq_rate_held', "
    "'rx.car.lock', 'rx.car.locked', 'rx.car.nco', 'rx.code.e', "
    "'rx.code.early', 'rx.code.late', 'rx.code.lock', 'rx.code.locked', "
    "'rx.code.nco', 'rx.code.offset_pwr', 'rx.code.prompt_amp', "
    "'rx.code.rate', 'rx.code.steer.aid', 'rx.code.steer.ctrl', "
    "'rx.code.steer.e', 'rx.code.steer.integ', 'rx.code.steer.prop']\n"
    ">>> sorted(p for p in tlm.probe_names if p.startswith((\"rx.s\", "
    "\"rx.h\",\n"
    "...                                                    \"rx.refu\")))\n"
    "['rx.had_lock', 'rx.handover_hz', 'rx.ho_src', 'rx.hold', 'rx.refused', "
    "'rx.state', 'rx.sym.den', 'rx.sym.lock', 'rx.sym.locked', 'rx.sym.num']\n"
    ">>> sorted(p for p in tlm.probe_names if p.startswith((\"rx.p\", "
    "\"rx.cn\")))\n"
    "['rx.cn0', 'rx.phase.car', 'rx.phase.code', 'rx.polarity_known']\n"
    ">>> sorted(p for p in tlm.probe_names if p.startswith(\"rx.ref\"))\n"
    "['rx.ref_fine.fill', 'rx.ref_fine.hz', 'rx.ref_fine.i', 'rx.ref_fine.n', "
    "'rx.ref_fine.q', 'rx.ref_fine.snr_db', 'rx.ref_fine.thr_db', "
    "'rx.refused']\n"
    ">>> sorted(p for p in tlm.probe_names if p.startswith(\"rx.ep\"))\n"
    "['rx.epoch.n']\n"
    ">>> rx.set_telemetry(None, \"rx\")      # detach\n" },
  { "set_threads", (PyCFunction)(void *)AsyncDsssReceiverObj_set_threads,
    METH_VARARGS | METH_KEYWORDS,
    "set_threads(n) -> None\n"
    "\n"
    "Set the workers the searcher fans its Doppler tiles across.\n"
    "\n"
    "Forwards to dp_correlator_set_threads() on the receiver's searcher, and\n"
    "at the hand-over to dp_ppe_set_threads() on the fine estimate. Where\n"
    "that searches chirp rates, create() has already started it at the\n"
    "default count; another count's threads start at the next hand-over.\n"
    "Both are bit-identical at every count, so this changes the cost of a\n"
    "steps() call and nothing about its output.\n"
    "\n"
    "A new receiver asks for four threads (DP_ASYNC_DSSS_RX_SEARCH_THREADS),\n"
    "or the online cores when there are fewer, so a searching receiver may\n"
    "keep up to four cores awake. The searcher's workers start at the first\n"
    "steps() call, so set to 1 before that it never starts any. The fine\n"
    "estimate's, where create() started them, stay idle until the next\n"
    "hand-over takes the new count. 0 asks for every online core.\n"
    "\n"
    "A pool that steps its receivers in parallel sets each one to 1. A\n"
    "mutator's value, so it travels in the state blob (#2022), in one place:\n"
    "the searcher's own blob, as the request, which\n"
    "dp_correlator_set_state() applies through dp_correlator_set_threads().\n"
    "A pool's 1 restores as 1 everywhere; a writer's 0 restores as 0, which\n"
    "the reader runs on its own online cores. The default travels as the\n"
    "count its writer asked for: a 2 from a two-core machine stays 2 on a\n"
    "larger one, and a 4 stays 4 on a smaller one, until this is called\n"
    "there. Setup path; not while another thread is inside steps().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Thread count; 0 = online cores, 1 = serial.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_threads failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,\n"
    "...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, "
    "cn0_dbhz=60.0,\n"
    "...                        frame=None)\n"
    ">>> 1 <= rx.threads <= 4     # the default\n"
    "True\n"
    ">>> rx.set_threads(1)\n"
    ">>> rx.threads\n"
    "1\n" },
  { "set_rank", (PyCFunction)(void *)AsyncDsssReceiverObj_set_rank,
    METH_VARARGS | METH_KEYWORDS,
    "set_rank(rank) -> None\n"
    "\n"
    "Take the rank-th surviving peak of a dwell, not the strongest.\n"
    "\n"
    "The searcher reports up to DP_ASYNC_DSSS_RX_MAX_PEAKS peaks per dwell,\n"
    "strongest first. The receiver drops every peak within one chip\n"
    "(circularly) of a stronger one, so one signal's neighbouring cells hold\n"
    "one place; then every peak a stronger signal's own sidelobes could\n"
    "explain; then every peak within one chip of an excluded code phase\n"
    "(set_exclusions()). The survivors are ranked from 0. A dwell with no\n"
    "peak at this rank hands nothing off and the search goes on.\n"
    "\n"
    "The sidelobe rule, per cell: a strong signal's list also holds its\n"
    "code's Doppler-offset sidelobes, up to dp_correlator_dsl_db() below it\n"
    "and hundreds of chips from its phase (design acq-surface.md §8). A peak\n"
    "counts as a second signal only if its test_stat exceeds what the\n"
    "stronger signals' sidelobes can read AT ITS CELL by more than the\n"
    "detector's own gate (dp_correlator_gate_stat()). Each stronger signal\n"
    "reads its statistic on its own lag\n"
    "(dp_correlator_hit_t::test_stat_peak) times the code's cross-ambiguity\n"
    "from it to this cell (dp_correlator_sidelobe_ratio()), which reaches\n"
    "dp_correlator_dsl_db() only at the worst cells. The bound is the\n"
    "strongest of these; on a deep block (get_coherent_bins() > 1) it is the\n"
    "sum over the stronger signals on the peak's own Doppler row, modulo the\n"
    "epoch rate, when that is larger, since their fixed sidelobes can stack\n"
    "on one cell, and each is floored at dp_correlator_dsl_db() until a\n"
    "strong signal's data splatter is modelled (doppler#2730). So the range\n"
    "does not narrow with the number of signals on the air (doppler#2554),\n"
    "and a sidelobe passes only when the noise on it alone would have\n"
    "cleared the gate, the rate the search already runs at. A second signal\n"
    "is taken well past dp_correlator_dsl_db() below a stronger one at most\n"
    "cells: on a one-epoch search, measured, in every stream to 10 dB below\n"
    "and in a fifth of them at 20 dB (design async-dsss-receiver.md §7.2,\n"
    "the near-far limit). The model is one clean code period: when a data\n"
    "transition falls inside the stronger signal's epoch -- common, 55% of\n"
    "epochs at the specification's 1.8 epochs a symbol -- its sidelobes read\n"
    "far above it at some cells (20.4 dB at one, measured by\n"
    "native/validation/acq_emitter_floor.c), and only the gate stands\n"
    "between them and a false second signal. Over the operating range the\n"
    "gate held (the near-far sweep, data on both, took no sidelobe); past\n"
    "it, or on a one-epoch search of a much stronger signal, it is not\n"
    "bounded (doppler#2734). Searchers that share a stream and its block\n"
    "grid (get_coherent_bins()) and hold ranks 0..k-1 therefore take k\n"
    "different signals in one dwell. Takes effect at the next dwell. A\n"
    "mutator's value, so it travels in the state blob (#2022).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rank : int\n"
    "    0 (the strongest, the default) to DP_ASYNC_DSSS_RX_MAX_PEAKS - 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``rank refused: it must be below DP_ASYNC_DSSS_RX_MAX_PEAKS (16),\n"
    "    the peaks a dwell reports``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,\n"
    "...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, "
    "cn0_dbhz=60.0,\n"
    "...                        frame=None)\n"
    ">>> rx.set_rank(1)\n"
    ">>> rx.rank\n"
    "1\n" },
  { "set_exclusions", (PyCFunction)(void *)AsyncDsssReceiverObj_set_exclusions,
    METH_VARARGS | METH_KEYWORDS,
    "set_exclusions(phases) -> None\n"
    "\n"
    "Code phases the search must not take: signals another receiver\n"
    "already tracks.\n"
    "\n"
    "Replaces the list. A peak within one chip, circularly, of any of them\n"
    "is dropped from a dwell's list at any Doppler, before ranking\n"
    "(set_rank()). Phases are chips in status().chip_phase's convention, at\n"
    "the sample after the last one fed when they are set, and are folded\n"
    "into [0, code_len); a dwell decided calls later carries them from that\n"
    "sample to its own. An empty list (the default) excludes nothing. A\n"
    "tracking receiver is not affected: the list applies to its next search.\n"
    "A mutator's value, so it travels in the state blob (#2022).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "phases : npt.NDArray[np.float64]\n"
    "    Code phases, chips; finite. May be NULL when phases_len is 0.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``exclusions refused: every phase must be finite, and at most\n"
    "    DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS (64) of them``, with the return\n"
    "    code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,\n"
    "...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, "
    "cn0_dbhz=60.0,\n"
    "...                        frame=None)\n"
    ">>> rx.set_exclusions(np.array([2.5, 9.0]))   # 9 folds to 2\n"
    ">>> rx.n_exclusions\n"
    "2\n" },
  { "state_bytes", (PyCFunction)AsyncDsssReceiverObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the AsyncDsssReceiver has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)AsyncDsssReceiverObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the AsyncDsssReceiver has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)AsyncDsssReceiverObj_set_state, METH_O,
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
    "``RuntimeError`` if the AsyncDsssReceiver has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)AsyncDsssReceiverObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)AsyncDsssReceiverObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a AsyncDsssReceiver be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "AsyncDsssReceiver\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)AsyncDsssReceiverObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the AsyncDsssReceiver.\n"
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

static PyTypeObject AsyncDsssReceiverObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.AsyncDsssReceiver",
  .tp_basicsize                           = sizeof (AsyncDsssReceiverObject),
  .tp_dealloc = (destructor)AsyncDsssReceiverObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Receive the CCSDS 415.1-B-1 link and read its frames:\n"
    "`AsyncDsssReceiver(code)` is the whole call.\n"
    "\n"
    "Every other argument changes something about that link: its rates, its\n"
    "carrier and Doppler, its frame, or how the receiver searches and lets "
    "go.\n"
    "The receiver starts out searching.\n"
    "\n"
    "The `refine_*` defaults are sized to close the specification's 4-5 dB, "
    "500\n"
    "Hz/s combined scenario as they are; a power user can override each one.\n"
    "\n"
    "Three of them, `refine_design_margin_db`, `refine_zero_pad` and\n"
    "`refine_sequential`, are CarrierAcquisition's alone, and act only where "
    "the\n"
    "refine runs it: where the fine estimate is off, which is M other than 2 "
    "or\n"
    "a design with no dwell under the cap. With the fine estimate on they "
    "change\n"
    "nothing.\n"
    "\n"
    "The call runs the search and the fine estimate once each on zeros, so "
    "that\n"
    "the first use of their memory is paid here and not by the push that "
    "ends\n"
    "the first dwell or the one that starts tracking (doppler#4048). At the\n"
    "CCSDS 415.1-B-1 point that is about a fifth of the call: 47 ms with it "
    "and\n"
    "39 without at 2.2 GHz, 56 and 45 at 2.8 GHz, on one x86-64 machine (the\n"
    "benchmark's `create[...]` rows). To start over, reset() a receiver "
    "rather\n"
    "than create another. Where the fine estimate searches chirp rates, its "
    "run\n"
    "starts its threads (set_threads()); the search's starts none. Nothing a\n"
    "caller can read is changed by either.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : NDArray[np.uint8]\n"
    "    Spreading code, one 0/1 chip per element (0 -> +1, 1 -> -1 BPSK; "
    "only\n"
    "    the low bit is used, so pass 0/1, not +/-1).\n"
    "chip_rate : float, default 0.0\n"
    "    Chip rate, Hz. 0 takes the CCSDS 415.1-B-1 one, 31/21216 of\n"
    "    carrier_freq_hz, and is refused without a carrier.\n"
    "symbol_rate : float, default DP_CCSDS_415_SYM_TEST\n"
    "    Data-symbol rate, Hz: finite, > 0, at most `chip_rate`, and at most\n"
    "    2^20 Dll partials per symbol at `segments`.\n"
    "sample_rate : float, default 0.0\n"
    "    The rate of the samples pushed, Hz: any ratio to chip_rate of at "
    "least\n"
    "    one. 0 is two samples a chip, or DP_CCSDS_415_FS where chip_rate is "
    "0\n"
    "    too. Refine and tracking run at this rate. The search runs at it "
    "too\n"
    "    when one code period is a whole number of samples\n"
    "    (dp_correlator_search_period()); a fractional period is resampled, "
    "for\n"
    "    the search alone, to a power of two.\n"
    "m : int, default 2\n"
    "    PSK order: 2 (BPSK). Any other is refused, and why names it: QPSK "
    "and\n"
    "    8PSK are not supported yet (doppler#4159). For those, despread the\n"
    "    signal and give the result to MpskReceiver, which decodes both.\n"
    "cn0_dbhz : float, default 0.0\n"
    "    Design C/N0, dB-Hz; 0 is an Es/N0 of 4 dB at symbol_rate. It feeds "
    "BOTH\n"
    "    the embedded search's own sizing AND (derated by\n"
    "    `refine_design_margin_db`) CarrierAcquisition's `design_snr`, AND "
    "the\n"
    "    fine estimate's dwell.\n"
    "pfa : float, default 1e-3\n"
    "    Acquisition false-alarm target; default 1e-3. Also "
    "CarrierAcquisition's\n"
    "    own `pfa`.\n"
    "pd : float, default 0.9\n"
    "    Acquisition detection-probability target; default 0.9. Also\n"
    "    CarrierAcquisition's own `pd`.\n"
    "doppler_uncertainty : float, default DP_CCSDS_415_SPAN_HZ\n"
    "    One-sided Doppler search half-range, Hz; default 100.0.\n"
    "segments : int, default 4\n"
    "    Live-tracking Dll's own segments; default 4.\n"
    "sps : int, default 8\n"
    "    MpskReceiver's samples/symbol; default 8.\n"
    "differential : int, default 0\n"
    "    MpskReceiver's differential demap; default 0 (coherent). It acts in\n"
    "    MpskReceiver's bits(), which this object does not offer, so "
    "steps()'\n"
    "    symbols are the same either way (#2471).\n"
    "refine_max_error_db : float, default 0.5\n"
    "    Max tolerable async-lookback correlation-power loss driving the\n"
    "    refine-stage collection Dll's coherent-I&D window count via\n"
    "    dp_dll_lookback_segments(). Oversampling the epoch is required for "
    "the\n"
    "    asynchronous data: the residual carrier rides a ~symbol_rate-wide\n"
    "    data-modulated spectrum, so segments>1 (the default yields 10) "
    "samples\n"
    "    it above Nyquist; segments=1 undersamples and aliases it. Default "
    "0.5.\n"
    "refine_samples_per_symbol : int, default 4\n"
    "    With `refine_n_fft`, the refine's block, its unit of time:\n"
    "    `refine_n_fft / refine_samples_per_symbol` symbols (16 by default, "
    "5.33\n"
    "    ms at 3 ksym/s). Also CarrierAcquisition's operating rate, this *\n"
    "    symbol_rate; default 4.\n"
    "refine_design_margin_db : float, default 14.0\n"
    "    Fine estimate off only: derating of cn0_dbhz before\n"
    "    CarrierAcquisition's design_snr; default 14.0.\n"
    "refine_n_fft : int, default 64\n"
    "    With `refine_samples_per_symbol`, the refine's block. Also\n"
    "    CarrierAcquisition's own block size; default 64.\n"
    "refine_zero_pad : int, default 8\n"
    "    Fine estimate off only: CarrierAcquisition's own zero_pad; default "
    "8.\n"
    "refine_sequential : bool, default False\n"
    "    Fine estimate off only: CarrierAcquisition's sequential mode; "
    "default\n"
    "    false -- its early per-block test fires on far too little averaging "
    "at\n"
    "    the specification's Es/N0 floor (as few as 4 blocks, 150-200+ Hz "
    "off),\n"
    "    so false waits the full design_snr-derived dwell.\n"
    "refine_max_n_blocks : int, default 100000\n"
    "    Cap on the dwell, blocks, with either estimator (the fine estimate "
    "is\n"
    "    off where its design needs more), and CarrierAcquisition's give-up "
    "cap\n"
    "    in sequential mode; default 100000.\n"
    "carrier_freq_hz : float, default DP_CCSDS_415_FC_LO\n"
    "    Nominal RF carrier frequency, Hz, enabling carrier->code aiding; "
    "0.0\n"
    "    (default) = off. When > 0, the coupled code-rate Doppler\n"
    "    (carrier_offset/carrier_freq) is fed to the tracking Dll via\n"
    "    dp_dll_set_rate_aid() so the code loop rides a dilated clock the\n"
    "    discriminator alone can't pull in at low SNR. Set to the receiver's "
    "own\n"
    "    downlink RF frequency for a physically-coupled Doppler capture.\n"
    "    Coupled, it is above half the sample rate\n"
    "    (dp_correlator_carrier_freq_ok()).\n"
    "fade_hold_s : float, default DP_CCSDS_415_FADE_HOLD_S\n"
    "    Release rule: both lock flags down, continuously, for longer than "
    "this\n"
    "    many seconds puts the receiver in the lost state (see get_lost()). "
    "Size\n"
    "    it past the longest fade the link must ride. The clock also runs "
    "from\n"
    "    the first tracking sample, when neither flag is up yet, so a "
    "hand-off\n"
    "    that never locks is released too. Until the first lock the interval "
    "is\n"
    "    longer by the symbols the symbol lock needs to declare\n"
    "    (get_sym_lock_rule()'s run of blocks), so a short one still lets "
    "it,\n"
    "    and a track that never locks is released that much later than this.\n"
    "    Default 0.0 = never -- the exit is then reset().\n"
    "reacquire : bool, default True\n"
    "    Release on symbol lock alone, and search again by itself. With it "
    "set,\n"
    "    the release clock counts samples of tracking with the SYMBOL lock "
    "flag\n"
    "    down (code lock is not consulted), and when it passes fade_hold_s "
    "the\n"
    "    receiver resets itself to searching instead of entering lost: it "
    "never\n"
    "    waits for reset(). A pool of receivers that are always online uses "
    "it.\n"
    "    The clock runs from the first tracking sample, as above, so a track\n"
    "    that never locks (a noise false alarm) is released too; size\n"
    "    fade_hold_s past the loops' pull-in, or a slow lock is released "
    "before\n"
    "    it comes. Requires a fade_hold_s of at least one input sample, since "
    "a\n"
    "    release that never fires would never search again; a blob in the "
    "lost\n"
    "    state is refused by set_state(). Default false: the release rule "
    "above.\n"
    "frame : Any, default dp_ccsds_415_frame_default ()\n"
    "    What a frame of the signal looks like, or NULL for symbols only. "
    "The\n"
    "    receiver copies it, and reads the frames out of its own symbols:\n"
    "    frames(), frame_data() and fer(). The gap a frame opens with is "
    "code\n"
    "    alone, and is used twice. It sets how deep the search goes:\n"
    "    `code_only_epochs = floor(gap / symbol_rate * chip_rate / code_len) "
    "-\n"
    "    1` (at least 1), and `coherent_bins = D`, at most `(code_only_epochs "
    "+\n"
    "    1)/2`, rounded down to a 7-smooth length\n"
    "    (dp_correlator_create_continuous()). And it gives the symbols their\n"
    "    sign, as dp_async_dsss_receiver_configure_reference() does, where it "
    "is\n"
    "    long enough to: they can turn over once, when the sign is decided, "
    "so\n"
    "    read `polarity_known`. NULL, or a frame with no gap: D = 1, and the\n"
    "    symbols' sign is not known.\n"
    "doppler_rate : float, default DP_CCSDS_415_R_ENV_HZ_S\n"
    "    Doppler rate in Hz/s, >= 0 and finite, that the slow-time depth is\n"
    "    bounded against: at most `f_epoch / sqrt(2 * doppler_rate)` epochs\n"
    "    (dp_correlator_create_continuous()). Default 0: the window is the "
    "only\n"
    "    bound. Above 0, with refine, it also makes the carrier loop third\n"
    "    order, which follows a steady rate with no lag, and the refine "
    "searches\n"
    "    the rate wherever the loop could not start without it. A faster "
    "carrier\n"
    "    than this is outside what the receiver is built for. With no refine "
    "to\n"
    "    start it, the loop is second order, and a rate steeper than\n"
    "    dp_async_dsss_receiver_max_doppler_rate() is refused.\n"
    "refine : bool, default True\n"
    "    Whether a seed refines its Doppler before tracking. True (the "
    "default):\n"
    "    a seed enters refining, the residual is estimated over the refine's\n"
    "    dwell, and tracking starts from the refined Doppler (the `refine_*`\n"
    "    parameters). False: a seed builds the tracking chain at once, at "
    "the\n"
    "    seed's own sample, from the seed's code phase and Doppler; the "
    "receiver\n"
    "    goes from searching (or idle) to tracking and never reads refining, "
    "and\n"
    "    the `refine_*` parameters are unused. The Doppler handed over is "
    "the\n"
    "    search's: the block's mean, within one Doppler row of it, since the\n"
    "    peak is one of the rows bracketing it and at a near tie noise "
    "decides\n"
    "    which, not always the nearer one; so within a row plus "
    "`doppler_rate`\n"
    "    times half the dwell (`coherent_bins` code periods) of the Doppler "
    "at\n"
    "    the hand-over sample. Past half a row, the carrier loop meets it\n"
    "    outside its budgeted edge, and its lock time is the pull-in's, not "
    "the\n"
    "    budget's (the design page, §2.3). False is sized on the nearer row: "
    "it\n"
    "    is accepted only while half the search's Doppler row, `chip_rate / "
    "(2 *\n"
    "    code_len * coherent_bins)`, is inside the carrier loop's "
    "acquisition\n"
    "    bound, DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ: that is `coherent_bins "
    ">=\n"
    "    DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS(bn)`, with `bn` the receiver's\n"
    "    carrier bandwidth (dp_async_dsss_receiver_carrier_bn()): 25 at 0.04, "
    "at\n"
    "    any chip rate. A receiver configured outside it (a one-epoch search, "
    "D\n"
    "    = 1, among them) is refused, and a blob in the refining state is\n"
    "    refused by set_state(). The name is a placeholder\n"
    "    (async-dsss-receiver.md §4.4).\n"
    "max_errors : int, default -1\n"
    "    Leave it at -1. Most wrong bits a frame's marker may have and still "
    "be\n"
    "    found; -1 works it out from the frame. dp_frame_reader_create()'s.\n"
    "target_errors : int, default DP_BER_TARGET_ERRORS\n"
    "    Leave it at 0. Bad frames after which `enough` reads true; 0 is\n"
    "    #DP_BER_TARGET_ERRORS.\n"
    "conf : float, default DP_BER_CONF\n"
    "    Leave it at 0. Confidence of fer()'s interval; 0 is #DP_BER_CONF. "
    "With\n"
    "    frame NULL, a value given for any of these three is refused.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is the reason the\n"
    "    constructor gives, or ``AsyncDsssReceiver: refused: either the "
    "carrier\n"
    "    lock cannot be sized at this cn0_dbhz (the design's update SNR, C/N0 "
    "x\n"
    "    T, is too low for any count up to 10^7 updates to reach Pd 0.99 "
    "against\n"
    "    Pfa 1e-3): raise cn0_dbhz; or a parameter is invalid (need a code of "
    "at\n"
    "    least 2 chips, a finite chip_rate > 0, a finite symbol_rate > 0 and "
    "<=\n"
    "    chip_rate, sample_rate >= chip_rate, m = 2 (BPSK), segments >= 1, "
    "sps\n"
    "    >= 2, carrier_freq_hz 0 or finite and above sample_rate / 2,\n"
    "    fade_hold_s >= 0 (and at least one input sample with reacquire),\n"
    "    refine_samples_per_symbol >= 1, refine_n_fft >= 1, refine_zero_pad "
    ">=\n"
    "    1, a symbol of at most 2^20 Dll partials, segments * chip_rate /\n"
    "    (code_len * symbol_rate) <= 1048576; and for the searcher a finite\n"
    "    cn0_dbhz whose update SNR over a code period is finite and positive\n"
    "    with a carrier bandwidth the loop filter accepts, 0 < pfa < 1, 0 < "
    "pd <\n"
    "    1, a finite doppler_uncertainty >= 0; refine false needs a search "
    "at\n"
    "    least 1 / bn code periods deep, bn the carrier loop's (about 101 / "
    "135\n"
    "    at the 415.1-B-1 floor); a symbol of at least a code period; with\n"
    "    refine, a fine hand-over whose estimate is within\n"
    "    DP_ASYNC_DSSS_RX_FINE_MAX_POINTS: another sample_rate or a larger\n"
    "    refine_max_error_db gives it fewer sums a code period)`` when it "
    "gives\n"
    "    none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                        sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                        frame=None)\n"
    ">>> (rx.tracking, rx.refining, rx.lost)       # searching\n"
    "(0, 0, 0)\n"
    "\n"
    "With `refine` false a seed goes straight to tracking; that needs a\n"
    "search at least 1 / bn code periods deep (bn the carrier loop's;\n"
    "DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS), here from a frame that opens with\n"
    "270 symbols, 0.1 s, of code alone:\n"
    "\n"
    ">>> from doppler.wfm import Ccsds415Frame\n"
    ">>> fast = AsyncDsssReceiver(code, chip_rate=3.069e6, "
    "symbol_rate=2700.0,\n"
    "...                          sample_rate=6.138e6, "
    "doppler_uncertainty=500.0,\n"
    "...                          frame=Ccsds415Frame(gap_sym=270),\n"
    "...                          refine=False)\n"
    ">>> fast.coherent_bins\n"
    "150\n"
    ">>> fast.seed(chip_phase=512.25, doppler_hz_est=-150.0, "
    "cn0_dbhz_est=48.0)\n"
    ">>> (fast.tracking, fast.refining, fast.doppler_hz)\n"
    "(1, 0, -150.0)\n"
    ">>> try:                                       # one epoch deep: "
    "refused\n"
    "...     AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                       sample_rate=6.138e6, frame=None, "
    "refine=False)\n"
    "... except ValueError:\n"
    "...     print(\"refused\")\n"
    "refused\n",
  .tp_methods = AsyncDsssReceiverObj_methods,
  .tp_getset  = AsyncDsssReceiver_getset,
  .tp_new     = AsyncDsssReceiverObj_new,
  .tp_init    = (initproc)AsyncDsssReceiverObj_init,
};
