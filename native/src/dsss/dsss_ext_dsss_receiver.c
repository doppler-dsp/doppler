/* jm:generated dsss_ext_dsss_receiver.c */
/*
 * dsss_ext_dsss_receiver.c — DsssReceiver type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_dsss_receiver_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* DsssReceiverObject — wraps dp_dsss_receiver_state_t *       */
/* ======================================================== */

#include "doppler/dsss_receiver/dsss_receiver_core.h"

typedef struct
{
  PyObject_HEAD dp_dsss_receiver_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} DsssReceiverObject;

static void
DsssReceiverObj_dealloc (DsssReceiverObject *self)
{
  if (self->handle)
    dp_dsss_receiver_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DsssReceiverObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DsssReceiverObject *self = (DsssReceiverObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DsssReceiverObj_init (DsssReceiverObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "code",        "chip_rate", "symbol_rate",
                             "sample_rate", "m",         "cn0_dbhz",
                             "pfa",         "pd",        "doppler_uncertainty",
                             "segments",    "sps",       "differential",
                             NULL };
  PyObject    *code_obj  = NULL;
  double       chip_rate = 1000000.0;
  double       symbol_rate         = 1000.0;
  double       sample_rate         = 0.0;
  int          m                   = 2;
  double       cn0_dbhz            = 55.0;
  double       pfa                 = 1e-3;
  double       pd                  = 0.9;
  double       doppler_uncertainty = 100.0;
  PyObject    *segments_obj        = NULL;
  unsigned long long segments_raw  = 4;
  PyObject          *sps_obj       = NULL;
  unsigned long long sps_raw       = 8;
  int                differential  = 0;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "O|dddiddddOOi", kwlist, &code_obj, &chip_rate,
          &symbol_rate, &sample_rate, &m, &cn0_dbhz, &pfa, &pd,
          &doppler_uncertainty, &segments_obj, &sps_obj, &differential))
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
  size_t         sps  = (size_t)sps_raw;
  const char    *_why = NULL;
  PyArrayObject *code_arr
      = jm_array_arg (code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      return -1;
    }
  size_t code_len = (size_t)PyArray_SIZE (code_arr);
  self->handle    = dp_dsss_receiver_create_why (
      (const uint8_t *)PyArray_DATA (code_arr), code_len, chip_rate,
      symbol_rate, sample_rate, m, cn0_dbhz, pfa, pd, doppler_uncertainty,
      segments, sps, differential, &_why);
  Py_DECREF (code_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError,
                         "DsssReceiver: invalid parameter (need a code of "
                         "at least 2 chips, a finite chip_rate > 0, a "
                         "finite symbol_rate > 0 and <= chip_rate, a "
                         "sample_rate that is a whole number >= 1 of "
                         "samples a chip, m = 2 (BPSK), segments >= 1, sps "
                         ">= 2 -- sps = 1 cannot carry an m_out, whose "
                         "smallest legal value is 2 and which MpskReceiver "
                         "requires sps to reach; a chain resampling ratio, "
                         "sps * symbol_rate * code_len / (chip_rate * "
                         "segments), that is a normal double; and for the "
                         "searcher a finite cn0_dbhz, 0 < pfa < 1, 0 < pd "
                         "< 1, a finite doppler_uncertainty >= 0)");
      return -1;
    }
  return 0;
}

static PyObject *
DsssReceiverObj_steps_max_out (DsssReceiverObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_dsss_receiver_steps_max_out (self->handle, (size_t)x_len));
}

static PyObject *
DsssReceiverObj_steps (DsssReceiverObject *self, PyObject *args,
                       PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
          return NULL;
        }
      size_t _omax = dp_dsss_receiver_steps_max_out (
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
          PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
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
        n_out = dp_dsss_receiver_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "DsssReceiver.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_dsss_receiver_steps_max_out (self->handle,
                                                 (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "DsssReceiver.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_dsss_receiver_steps (_jm_h, x, x_len, _d0, _cap);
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
          "DsssReceiver.steps: wrote %zu elements into a buffer of %zu",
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
DsssReceiverObj_configure_search_raw (DsssReceiverObject *self, PyObject *args,
                                      PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  int _rc = dp_dsss_receiver_configure_search_raw (self->handle, doppler_bins,
                                                   n_noncoh);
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
DsssReceiverObj_configure_lock_raw (DsssReceiverObject *self, PyObject *args,
                                    PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  dp_dsss_receiver_configure_lock_raw (self->handle, up_thresh, down_thresh,
                                       n_looks, alpha, n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
DsssReceiverObj_configure_chain_raw (DsssReceiverObject *self, PyObject *args,
                                     PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  int _rc
      = dp_dsss_receiver_configure_chain_raw (self->handle, segments, sps, n);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "configure_chain_raw failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DsssReceiverObj_reset (DsssReceiverObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  dp_dsss_receiver_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DsssReceiverObj_state_bytes (DsssReceiverObject *self,
                             PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_dsss_receiver_state_bytes (self->handle));
}

static PyObject *
DsssReceiverObj_get_state (DsssReceiverObject *self,
                           PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  size_t    _n = dp_dsss_receiver_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_dsss_receiver_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
DsssReceiverObj_set_state (DsssReceiverObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_dsss_receiver_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_dsss_receiver_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
DsssReceiver_getprop_consumed (DsssReceiverObject *self,
                               void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_receiver_get_consumed (self->handle));
}
static PyObject *
DsssReceiver_getprop_tracking (DsssReceiverObject *self,
                               void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_dsss_receiver_get_tracking (self->handle));
}
static PyObject *
DsssReceiver_getprop_doppler_hz (DsssReceiverObject *self,
                                 void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_doppler_hz (self->handle));
}
static PyObject *
DsssReceiver_getprop_cn0_dbhz_est (DsssReceiverObject *self,
                                   void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_cn0_dbhz_est (self->handle));
}
static PyObject *
DsssReceiver_getprop_segments (DsssReceiverObject *self,
                               void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_receiver_get_segments (self->handle));
}
static PyObject *
DsssReceiver_getprop_sps (DsssReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dsss_receiver_get_sps (self->handle));
}
static PyObject *
DsssReceiver_getprop_n (DsssReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_dsss_receiver_get_n (self->handle));
}
static PyObject *
DsssReceiver_getprop_chip_phase (DsssReceiverObject *self,
                                 void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_chip_phase (self->handle));
}
static PyObject *
DsssReceiver_getprop_code_rate (DsssReceiverObject *self,
                                void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_code_rate (self->handle));
}
static PyObject *
DsssReceiver_getprop_lock (DsssReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_lock (self->handle));
}
static PyObject *
DsssReceiver_getprop_norm_freq (DsssReceiverObject *self,
                                void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_norm_freq (self->handle));
}
static PyObject *
DsssReceiver_getprop_settle_time (DsssReceiverObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DsssReceiver is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dsss_receiver_get_settle_time (self->handle));
}

static PyGetSetDef DsssReceiver_getset[] = {
  { "consumed", (getter)DsssReceiver_getprop_consumed, NULL,
    "Inputs the last dp_dsss_receiver_steps() call took: its x_len, or 0 when "
    "it held its input back.\n",
    NULL },
  { "tracking", (getter)DsssReceiver_getprop_tracking, NULL,
    "Routing state: searching or tracking.\n", NULL },
  { "doppler_hz", (getter)DsssReceiver_getprop_doppler_hz, NULL,
    "Doppler estimate from the winning acquisition hit.\n", NULL },
  { "cn0_dbhz_est", (getter)DsssReceiver_getprop_cn0_dbhz_est, NULL,
    "C/N0 estimate from the winning acquisition hit.\n", NULL },
  { "segments", (getter)DsssReceiver_getprop_segments, NULL,
    "Dll partial correlations per code period currently in use.\n", NULL },
  { "sps", (getter)DsssReceiver_getprop_sps, NULL,
    "MpskReceiver samples per symbol currently in use.\n", NULL },
  { "n", (getter)DsssReceiver_getprop_n, NULL,
    "MpskReceiver terminal outputs per symbol (`m_out`) in use.\n", NULL },
  { "chip_phase", (getter)DsssReceiver_getprop_chip_phase, NULL,
    "Dll's live tracked code phase (chips); 0.0 while searching.\n", NULL },
  { "code_rate", (getter)DsssReceiver_getprop_code_rate, NULL,
    "Dll's tracked code rate; 1.0 while searching.\n", NULL },
  { "lock", (getter)DsssReceiver_getprop_lock, NULL,
    "MpskReceiver's carrier lock EMA; 0.0 while searching.\n", NULL },
  { "norm_freq", (getter)DsssReceiver_getprop_norm_freq, NULL,
    "MpskReceiver's tracked carrier frequency; 0.0 while searching.\n", NULL },
  { "settle_time", (getter)DsssReceiver_getprop_settle_time, NULL,
    "Symbols a track emits before its demodulator has settled: where a "
    "steady-state measurement of a track's symbols may start.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
DsssReceiverObj_destroy (DsssReceiverObject *self,
                         PyObject           *Py_UNUSED (ignored))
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
      dp_dsss_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
DsssReceiverObj_enter (DsssReceiverObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DsssReceiverObj_exit (DsssReceiverObject *self, PyObject *args)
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
      dp_dsss_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef DsssReceiverObj_methods[] = {

  { "steps", (PyCFunction)(void *)DsssReceiverObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Stream raw cf32 samples through the receiver. While searching, samples "
    "feed the embedded continuous search (a Correlator) and nothing is "
    "emitted (an empty array is normal, not an error). The moment a hit "
    "fires, Dll/RateConverter/MpskReceiver are built and seeded from it -- "
    "the same phase-inversion hand-off and rate-bridging this project's "
    "async-DSSS-receiver gallery story validated by hand -- and the "
    "unconsumed tail of this same call is handed straight to them, so no "
    "samples are dropped at the transition. While tracking, samples feed Dll "
    "-> RateConverter -> MpskReceiver in sequence and demodulated symbols are "
    "returned. Accepts any block size; state carries across calls.\n"
    "\n"
    "**No symbol is dropped** while the code loop stays within its rate\n"
    "headroom (dp_dll_steps_max_out(): twice nominal); a loop past it, as\n"
    "one acquiring can be, drops partials inside the Dll, before they reach\n"
    "this receiver. Symbols held by an earlier call are delivered first, in\n"
    "order. A call consumes its input only when nothing stays held after\n"
    "that and its symbols fit: `P(x_len)` (see\n"
    "dp_dsss_receiver_steps_max_out()) is at most the room left in out plus\n"
    "the store, which holds what one call of a code period can produce. What\n"
    "does not fit in out is held for the next call. A call that cannot\n"
    "consume returns what it delivered and takes nothing:\n"
    "dp_dsss_receiver_get_consumed() reads 0, and the caller calls again\n"
    "with the same x. A C caller that sizes out below\n"
    "dp_dsss_receiver_steps_max_out() for a call longer than a code period\n"
    "meets this every time, so it must check consumed() or size out from\n"
    "that function, as the Python binding does.\n"
    "\n"
    "While searching, samples feed the embedded search and nothing is\n"
    "emitted (0 return is normal, not an error). The moment a hit fires,\n"
    "`Dll`/`RateConverter`/`MpskReceiver` are built and seeded from it, and\n"
    "the rest of THIS call from where the hit's frame ended — the hit's own\n"
    "`samples_consumed`, so no samples are dropped or double-fed — is handed\n"
    "straight to them in the same call. While tracking, samples feed `Dll ->\n"
    "RateConverter -> MpskReceiver` in sequence. Accepts any block size;\n"
    "state carries across calls (the\n"
    "search/`Dll`/`RateConverter`/`MpskReceiver` are all already block-size\n"
    "invariant; the only buffering this object adds is the carrier loop's\n"
    "partial-code-period carry). While tracking, each call allocates two\n"
    "scratch buffers (abort on OOM).\n"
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
    "    while searching with nothing held, or while tracking with not yet a\n"
    "    full symbol's worth of input.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> sf, chip, sym, spc = 1023, 3.0e6, 2100.0, 2\n"
    ">>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym\n"
    ">>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)\n"
    ">>> csign = np.where(code & 1, -1.0, 1.0)\n"
    ">>> rng = np.random.default_rng(6)\n"
    ">>> n = int(400 * tsym) + 2 * te            # 400 BPSK data symbols\n"
    ">>> idx = np.arange(n)\n"
    ">>> data = (rng.integers(0, 2, 404) * 2 - 1).astype(float)\n"
    ">>> si = np.clip((idx / tsym).astype(int), 0, 403)\n"
    ">>> spread = data[si] * csign[(idx // spc) % sf]        # DSSS chips\n"
    ">>> sig = spread * np.exp(2j * np.pi * (50.0 / fs) * idx)  # +50 Hz\n"
    ">>> pre = 3 * te                     # noise-only lead-in, pre-signal\n"
    ">>> sigma = np.sqrt(fs / 10 ** (90.0 / 10))            # ~90 dB-Hz C/N0\n"
    ">>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)\n"
    "...          + 1j * rng.standard_normal(pre + n))\n"
    ">>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)\n"
    "...      + noise.astype(np.complex64))\n"
    ">>> rx = DsssReceiver(code, chip_rate=chip, symbol_rate=sym, "
    "sample_rate=fs,\n"
    "...                   cn0_dbhz=55.0, doppler_uncertainty=100.0)\n"
    ">>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]\n"
    ">>> syms = np.concatenate([s for s in syms if len(s)])\n"
    ">>> rx.tracking                  # acquired and now demodulating\n"
    "1\n"
    ">>> len(syms) > 300              # a few hundred symbols recovered\n"
    "True\n"
    "\n"
    "Nearly all the energy lands on I, so the BPSK phase is resolved:\n"
    "\n"
    ">>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))\n"
    "True\n" },
  { "steps_max_out", (PyCFunction)DsssReceiverObj_steps_max_out, METH_VARARGS,
    "steps_max_out(x_len) -> int\n"
    "\n"
    "The capacity that lets the next steps() call on x_len samples\n"
    "deliver everything it can: the symbols held, plus the most the call can\n"
    "produce.\n"
    "\n"
    "Sized to this, a call never holds and never refuses its input\n"
    "(dp_dsss_receiver_steps()), which is how the Python binding calls it.\n"
    "The most a call can produce, `P(x_len)`, is bounded by the chain's\n"
    "structure, not by the nominal rate: the call runs at most `x_len +\n"
    "tsamps - 1` samples through the tracking chain (the carry); the Dll\n"
    "emits at most dp_dll_steps_max_out() of them; the RateConverter at most\n"
    "`ceil(ratio x n) + 1` of `n` partials (`ratio` fixed by configuration);\n"
    "MpskReceiver at most one symbol per input; and the hand-over a hit\n"
    "makes rebuilds the Dll and the RateConverter, one more close and one\n"
    "more output. A call holds at most one hand-over: tracking never returns\n"
    "to searching except through reset(). So `P(x_len) = ceil(ratio x\n"
    "dp_dll_steps_max_out(dll, x_len + tsamps - 1)) + 1 + ceil(segments x\n"
    "ratio) + 1`. A symbol may be shorter than a code period here, so a call\n"
    "that completes a carried period can make many symbols (#2469's\n"
    "127-chip, 250 ksym/s case: 31.75 a period); the bound carries them. A\n"
    "Debug build aborts on a call that produces more than it.\n"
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
  { "configure_search_raw",
    (PyCFunction)(void *)DsssReceiverObj_configure_search_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_search_raw(doppler_bins, n_noncoh) -> None\n"
    "\n"
    "Pin the embedded continuous search (a Correlator)'s search grid "
    "directly, bypassing the symbol_rate-driven auto-sizing -- the escape "
    "hatch for a power user who wants a specific (doppler_bins, n_noncoh). "
    "Only meaningful while searching.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "doppler_bins : int\n"
    "    Coherent depth to pin, in `[1, reps]` as\n"
    "    dp_correlator_configure_search_raw() defines it.\n"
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
    ">>> from doppler.dsss import DsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,\n"
    "...                   sample_rate=6.0e6)\n"
    ">>> rx.configure_search_raw(doppler_bins=1, n_noncoh=16)  # pin it\n"
    ">>> rx.tracking                # still searching, on the pinned grid\n"
    "0\n" },
  { "configure_lock_raw",
    (PyCFunction)(void *)DsssReceiverObj_configure_lock_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock_raw(up_thresh, down_thresh, n_looks, alpha, n_up, n_down) "
    "-> None\n"
    "\n"
    "Re-tune the embedded Dll's code-lock detector directly. Only meaningful "
    "once tracking has begun; a no-op while searching.\n"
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
    ">>> from doppler.dsss import DsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,\n"
    "...                   sample_rate=6.0e6)\n"
    ">>> rx.configure_lock_raw(up_thresh=0.4, down_thresh=0.2, n_looks=20,\n"
    "...                       alpha=0.1, n_up=5, n_down=3)\n"
    ">>> rx.tracking                # a no-op until a hit builds the Dll\n"
    "0\n" },
  { "configure_chain_raw",
    (PyCFunction)(void *)DsssReceiverObj_configure_chain_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_chain_raw(segments, sps, n) -> None\n"
    "\n"
    "Pin the despread/resample/demod grid directly, bypassing the create-time "
    "segments/sps defaults -- segments (Dll's tracking parameter) and sps/n "
    "(MpskReceiver's rate/carrier-arm parameters) stay independently "
    "overridable here, still bridged by a freshly-sized RateConverter, never "
    "coupled to each other. Only meaningful once tracking; rebuilds the chain "
    "with every replacement allocated first, so a pin refused on its domain "
    "leaves the receiver on its prior grid. A grid too large for the chain to "
    "allocate still aborts; sizing it out is #2112 work.\n"
    "\n"
    "The escape hatch for the one composition-specific knob this object adds\n"
    "beyond its children's own: `segments` (Dll's tracking parameter) and\n"
    "`sps`/`n` (MpskReceiver's samples and terminal outputs per symbol) are\n"
    "independently overridable here, still bridged by a freshly-sized\n"
    "`RateConverter` -- never coupled to each other (see the module\n"
    "docstring). It rebuilds `dll`/`rc`/`rx` at once, allocating every\n"
    "replacement before freeing the old ones (the search's\n"
    "`dp_correlator_regrid()` discipline), and the pinned grid is the one\n"
    "every later chain is built on: the next hit's hand-off and reset() both\n"
    "rebuild at it.\n"
    "\n"
    "The new grid is checked before anything is rebuilt, and refused with\n"
    "the receiver left on its prior grid: segments >= 1, sps >= 2, a symbol\n"
    "no faster than a chip and a resampling ratio that is a normal double\n"
    "(doppler#2103), and an n MpskReceiver would accept (doppler#2426).\n"
    "Still an abort: an allocation failure in the rebuild, which runs under\n"
    "dp_xnn (doppler#2112).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "segments : int\n"
    "    Dll tracking segments per code period, >= 1.\n"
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
    ">>> from doppler.dsss import DsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,\n"
    "...                   sample_rate=6.0e6)\n"
    ">>> rx.configure_chain_raw(segments=6, sps=8, n=8)  # re-pin the chain\n"
    ">>> rx.segments                       # tracking grid updated in place\n"
    "6\n" },
  { "reset", (PyCFunction)DsssReceiverObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Return to the searching state: resets the embedded continuous search (a "
    "Correlator) and frees Dll/RateConverter/MpskReceiver (rebuilt from "
    "scratch on the next hit).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,\n"
    "...                   sample_rate=6.0e6)\n"
    ">>> rx.reset()                 # abort any lock, hunt from scratch\n"
    ">>> (rx.tracking, rx.chip_phase)   # back to searching, all cleared\n"
    "(0, 0.0)\n" },
  { "state_bytes", (PyCFunction)DsssReceiverObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the DsssReceiver has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)DsssReceiverObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the DsssReceiver has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)DsssReceiverObj_set_state, METH_O,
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
    "``RuntimeError`` if the DsssReceiver has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)DsssReceiverObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)DsssReceiverObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a DsssReceiver be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "DsssReceiver\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DsssReceiverObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the DsssReceiver.\n"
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

static PyTypeObject DsssReceiverObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.DsssReceiver",
  .tp_basicsize                           = sizeof (DsssReceiverObject),
  .tp_dealloc = (destructor)DsssReceiverObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a DSSS receiver in the searching state.\n"
    "\n"
    "Only `code`/`chip_rate`/`symbol_rate` describe the signal itself —\n"
    "everything else is a physically-motivated default a caller can "
    "override,\n"
    "not a requirement. Internally: the embedded continuous search is built "
    "via\n"
    "`dp_correlator_create_continuous()` (this receiver is inherently\n"
    "continuous/streaming) -- always window-tiles, never coherently combines\n"
    "across epochs, sensitivity purely from an internally auto-sized\n"
    "non-coherent look count (see `correlator_core.h`'s file doc comment); "
    "`Dll`\n"
    "always uses `bn=0.002` (this story's own validated stable loop "
    "bandwidth\n"
    "for a one-update-per-code-epoch geometry, not `dp_dll_create()`'s own\n"
    "default of 0.01, which this story found unstable here) and "
    "`zeta=0.707`,\n"
    "`spacing=0.5`; `MpskReceiver` always uses `pulse=iandd`,\n"
    "DP_DSSS_RX_DEMOD_BN_CARRIER, DP_DSSS_RX_DEMOD_BN_TIMING,\n"
    "DP_DSSS_RX_DEMOD_ZETA and `lock_thresh=0.3` — this story's own "
    "validated\n"
    "values throughout. It also passed `acq_to_track=1` and `warmup_syms=30`\n"
    "until those were deleted (doppler#877, `1f417e97`); the composed "
    "receiver\n"
    "now runs its one NDA discriminator here as everywhere else.\n"
    "`lock_thresh=0.3` predates the lock statistic becoming a calibrated\n"
    "detector and is retained because it is validated here, but it now has a\n"
    "derivable reading: the carrier lock EMA's noise-only sd is 0.1132 at "
    "every\n"
    "M, so 0.3 is **2.65 noise sigmas**, a per-look Pfa of ~4e-3 — looser "
    "than\n"
    "`MpskReceiver`'s own 0.5 default (4.42 sigma, 5e-6) and still ~6 sigma\n"
    "clear of the +0.99 a locked BPSK constellation reads, which is why it\n"
    "holds. See `carrier_nda_core.h`. `n` (MpskReceiver's terminal outputs "
    "per\n"
    "symbol, `m_out`) is derived from `sps` by dp_mpsk_rx_derive_m_out(): "
    "the\n"
    "even count `2*floor(sps/2)`, capped at 8.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : NDArray[np.uint8]\n"
    "    Spreading code, one 0/1 chip per element (0 -> +1, 1 -> -1 BPSK; "
    "only\n"
    "    the low bit is used, so pass 0/1, not +/-1).\n"
    "chip_rate : float, default 1000000.0\n"
    "    Chip rate, Hz. Required.\n"
    "symbol_rate : float, default 1000.0\n"
    "    Data-symbol rate, Hz. Required — passed straight to the embedded\n"
    "    search's own `symbol_rate` (diagnostic there; see\n"
    "    `dp_correlator_create_continuous()`).\n"
    "sample_rate : float, default 0.0\n"
    "    Input sample rate, Hz: a whole number of samples a chip (to a part "
    "in\n"
    "    1e9), at least one, or 0 for two a chip (the default). A fractional\n"
    "    rate is refused: this receiver's code loop and carrier stage run\n"
    "    whole-sample code periods (AsyncDsssReceiver takes any).\n"
    "m : int, default 2\n"
    "    PSK order: 2 (BPSK). Any other is refused, and why names it: QPSK "
    "and\n"
    "    8PSK are not supported yet (doppler#4159). For those, despread the\n"
    "    signal and give the result to MpskReceiver, which decodes both.\n"
    "cn0_dbhz : float, default 55.0\n"
    "    Design C/N0 for acquisition sizing, dB-Hz; default 55.0.\n"
    "pfa : float, default 1e-3\n"
    "    Acquisition false-alarm target; default 1e-3.\n"
    "pd : float, default 0.9\n"
    "    Acquisition detection-probability target; default 0.9.\n"
    "doppler_uncertainty : float, default 100.0\n"
    "    One-sided Doppler search half-range, Hz; default 100.0.\n"
    "segments : int, default 4\n"
    "    Dll's partial correlations per code epoch: its despread output rate "
    "and\n"
    "    the grain of its look-back window, independent of `sps` (see the "
    "module\n"
    "    docstring); default 4.\n"
    "sps : int, default 8\n"
    "    MpskReceiver's samples/symbol, reached by an internal RateConverter\n"
    "    bridging the despreader's own partial rate to this rate; default 8,\n"
    "    MpskReceiver's own constructor default.\n"
    "differential : int, default 0\n"
    "    MpskReceiver's differential (rotation- invariant) demap; default 0\n"
    "    (coherent).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is the reason the\n"
    "    constructor gives, or ``DsssReceiver: invalid parameter (need a code "
    "of\n"
    "    at least 2 chips, a finite chip_rate > 0, a finite symbol_rate > 0 "
    "and\n"
    "    <= chip_rate, a sample_rate that is a whole number >= 1 of samples "
    "a\n"
    "    chip, m = 2 (BPSK), segments >= 1, sps >= 2 -- sps = 1 cannot carry "
    "an\n"
    "    m_out, whose smallest legal value is 2 and which MpskReceiver "
    "requires\n"
    "    sps to reach; a chain resampling ratio, sps * symbol_rate * code_len "
    "/\n"
    "    (chip_rate * segments), that is a normal double; and for the "
    "searcher a\n"
    "    finite cn0_dbhz, 0 < pfa < 1, 0 < pd < 1, a finite "
    "doppler_uncertainty\n"
    "    >= 0)`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import DsssReceiver\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> sf, chip, sym, spc = 1023, 3.0e6, 2100.0, 2\n"
    ">>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym\n"
    ">>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)\n"
    ">>> csign = np.where(code & 1, -1.0, 1.0)\n"
    ">>> rng = np.random.default_rng(6)\n"
    ">>> n = int(400 * tsym) + 2 * te            # 400 BPSK data symbols\n"
    ">>> idx = np.arange(n)\n"
    ">>> data = (rng.integers(0, 2, 404) * 2 - 1).astype(float)\n"
    ">>> si = np.clip((idx / tsym).astype(int), 0, 403)\n"
    ">>> spread = data[si] * csign[(idx // spc) % sf]        # DSSS chips\n"
    ">>> sig = spread * np.exp(2j * np.pi * (50.0 / fs) * idx)  # +50 Hz\n"
    ">>> pre = 3 * te                     # noise-only lead-in, pre-signal\n"
    ">>> sigma = np.sqrt(fs / 10 ** (90.0 / 10))            # ~90 dB-Hz C/N0\n"
    ">>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)\n"
    "...          + 1j * rng.standard_normal(pre + n))\n"
    ">>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)\n"
    "...      + noise.astype(np.complex64))\n"
    ">>> rx = DsssReceiver(code, chip_rate=chip, symbol_rate=sym, "
    "sample_rate=fs,\n"
    "...                   cn0_dbhz=55.0, doppler_uncertainty=100.0)\n"
    ">>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]\n"
    ">>> syms = np.concatenate([s for s in syms if len(s)])\n"
    ">>> rx.tracking                  # acquired, now demodulating\n"
    "1\n"
    ">>> len(syms) > 300              # a few hundred symbols recovered\n"
    "True\n"
    "\n"
    "Nearly all the energy lands on I, so the BPSK phase is resolved:\n"
    "\n"
    ">>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))\n"
    "True\n",
  .tp_methods = DsssReceiverObj_methods,
  .tp_getset  = DsssReceiver_getset,
  .tp_new     = DsssReceiverObj_new,
  .tp_init    = (initproc)DsssReceiverObj_init,
};
