/* jm:generated ber_ext_ber_meter.c */
/*
 * ber_ext_ber_meter.c — BerMeter type for the ber module.
 *
 * Included by ber_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in ber_ext_ber_meter_extra.c.
 * Do NOT compile this file directly — only ber_ext.c is compiled.
 */
/* ======================================================== */
/* BerMeterObject — wraps dp_ber_meter_state_t *       */
/* ======================================================== */

#include "doppler/ber_meter/ber_meter_core.h"

typedef struct
{
  PyObject_HEAD dp_ber_meter_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} BerMeterObject;

static void
BerMeterObj_dealloc (BerMeterObject *self)
{
  if (self->handle)
    dp_ber_meter_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
BerMeterObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  BerMeterObject *self = (BerMeterObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
BerMeterObj_init (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[] = { "m", "target_errors", "conf", NULL };
  int                m        = 4;
  PyObject          *target_errors_obj = NULL;
  unsigned long long target_errors_raw = 200;
  double             conf              = 0.99;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|iOd", kwlist, &m,
                                    &target_errors_obj, &conf))
    return -1;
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
  size_t target_errors = (size_t)target_errors_raw;
  self->handle         = dp_ber_meter_create (m, target_errors, conf);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "m must be 2, 4 or 8 and conf must lie in (0, 1)");
      return -1;
    }
  return 0;
}

static PyObject *
BerMeterObj_reset (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  dp_ber_meter_reset (self->handle);
  Py_RETURN_NONE;
}

/* String-enum tables — order is the C int (the [[enum]] SSOT). */
static const char *const _enum_8_BerMeter_ber_verdict[] = {
  "unmeasured",   "ok",      "refused",   "no_symbols", "evm_too_good",
  "beats_theory", "snr_off", "scattered", "few_errors", NULL,
};
static const int _enumval_8_BerMeter_ber_verdict[] = {
  DP_BER_VERDICT_UNMEASURED,   DP_BER_VERDICT_OK,
  DP_BER_VERDICT_REFUSED,      DP_BER_VERDICT_NO_SYMBOLS,
  DP_BER_VERDICT_EVM_TOO_GOOD, DP_BER_VERDICT_BEATS_THEORY,
  DP_BER_VERDICT_SNR_OFF,      DP_BER_VERDICT_SCATTERED,
  DP_BER_VERDICT_FEW_ERRORS,
};
static inline const char *
_enumstr_8_BerMeter_ber_verdict (long v)
{
  for (int j = 0; j < 9; j++)
    if (_enumval_8_BerMeter_ber_verdict[j] == v)
      return _enum_8_BerMeter_ber_verdict[j];
  return NULL;
}

static const char *const _enum_8_BerMeter_ber_align_refusal[] = {
  "untried",   "none",      "too_short",   "not_detected", "at_edge",
  "ambiguous", "no_marker", "wrong_truth", NULL,
};
static const int _enumval_8_BerMeter_ber_align_refusal[] = {
  DP_BER_REFUSAL_UNTRIED,   DP_BER_REFUSAL_NONE,
  DP_BER_REFUSAL_TOO_SHORT, DP_BER_REFUSAL_NOT_DETECTED,
  DP_BER_REFUSAL_AT_EDGE,   DP_BER_REFUSAL_AMBIGUOUS,
  DP_BER_REFUSAL_NO_MARKER, DP_BER_REFUSAL_WRONG_TRUTH,
};
static inline const char *
_enumstr_8_BerMeter_ber_align_refusal (long v)
{
  for (int j = 0; j < 8; j++)
    if (_enumval_8_BerMeter_ber_align_refusal[j] == v)
      return _enum_8_BerMeter_ber_align_refusal[j];
  return NULL;
}

static PyObject *
BerMeterObj_set_truth (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "truth", NULL };
  PyObject    *truth_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &truth_obj))
    return NULL;
  PyArrayObject *truth_arr
      = jm_array_arg (truth_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "truth");
  if (!truth_arr)
    {
      return NULL;
    }
  const uint8_t *truth     = (const uint8_t *)PyArray_DATA (truth_arr);
  size_t         truth_len = (size_t)PyArray_SIZE (truth_arr);
  if (!self->handle)
    {
      Py_DECREF (truth_arr);
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  int _rc = dp_ber_meter_set_truth (self->handle, truth, truth_len);
  Py_DECREF (truth_arr);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_truth failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
BerMeterObj_align (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "rx", "t0", "n_marker", "period", "lag_span", "pfa", NULL };
  PyObject          *rx_obj       = NULL;
  PyObject          *t0_obj       = NULL;
  unsigned long long t0_raw       = 0;
  PyObject          *n_marker_obj = NULL;
  unsigned long long n_marker_raw = 0;
  PyObject          *period_obj   = NULL;
  unsigned long long period_raw   = 0;
  int                lag_span     = 0;
  double             pfa          = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OOOid", _kwlist, &rx_obj,
                                    &t0_obj, &n_marker_obj, &period_obj,
                                    &lag_span, &pfa))
    return NULL;
  if (t0_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (t0_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      t0_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((t0_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || t0_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "t0: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t t0 = (size_t)t0_raw;
  if (n_marker_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_marker_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_marker_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_marker_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_marker_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_marker: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n_marker = (size_t)n_marker_raw;
  if (period_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (period_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      period_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((period_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || period_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "period: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         period = (size_t)period_raw;
  PyArrayObject *rx_arr
      = jm_array_arg (rx_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "rx");
  if (!rx_arr)
    {
      return NULL;
    }
  const float _Complex *rx     = (const float _Complex *)PyArray_DATA (rx_arr);
  size_t                rx_len = (size_t)PyArray_SIZE (rx_arr);
  if (!self->handle)
    {
      Py_DECREF (rx_arr);
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  int   y;
  void *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    y = dp_ber_meter_align (_jm_h, rx, rx_len, t0, n_marker, period, lag_span,
                            pfa);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (rx_arr);
      return NULL;
    }
  Py_DECREF (rx_arr);
  return PyLong_FromLong ((long)y);
}

static PyObject *
BerMeterObj_score (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "rx", "lo", "hi", NULL };
  PyObject          *rx_obj    = NULL;
  PyObject          *lo_obj    = NULL;
  unsigned long long lo_raw    = 0;
  PyObject          *hi_obj    = NULL;
  unsigned long long hi_raw    = SIZE_MAX;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OO", _kwlist, &rx_obj,
                                    &lo_obj, &hi_obj))
    return NULL;
  if (lo_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (lo_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      lo_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((lo_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || lo_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "lo: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t lo = (size_t)lo_raw;
  if (hi_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (hi_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      hi_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((hi_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || hi_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "hi: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         hi = (size_t)hi_raw;
  PyArrayObject *rx_arr
      = jm_array_arg (rx_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "rx");
  if (!rx_arr)
    {
      return NULL;
    }
  const float _Complex *rx     = (const float _Complex *)PyArray_DATA (rx_arr);
  size_t                rx_len = (size_t)PyArray_SIZE (rx_arr);
  if (!self->handle)
    {
      Py_DECREF (rx_arr);
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t y;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    y = dp_ber_meter_score (_jm_h, rx, rx_len, lo, hi);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (rx_arr);
      return NULL;
    }
  Py_DECREF (rx_arr);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyStructSequence_Field BerMeterObj_ser_fields[] = {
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
static PyStructSequence_Desc BerMeterObj_ser_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        BerMeterObj_ser_fields, 7 };
static PyTypeObject *BerMeterObj_ser_type = NULL;

static PyObject *
BerMeterObj_ser (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  if (!BerMeterObj_ser_type)
    {
      BerMeterObj_ser_type = PyStructSequence_NewType (&BerMeterObj_ser_desc);
      if (!BerMeterObj_ser_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  dp_rate_interval_t _r = dp_ber_meter_ser (self->handle);
  PyObject          *_o = PyStructSequence_New (BerMeterObj_ser_type);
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

static PyStructSequence_Field BerMeterObj_ber_fields[] = {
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
static PyStructSequence_Desc BerMeterObj_ber_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        BerMeterObj_ber_fields, 7 };
static PyTypeObject *BerMeterObj_ber_type = NULL;

static PyObject *
BerMeterObj_ber (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  if (!BerMeterObj_ber_type)
    {
      BerMeterObj_ber_type = PyStructSequence_NewType (&BerMeterObj_ber_desc);
      if (!BerMeterObj_ber_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  dp_rate_interval_t _r = dp_ber_meter_ber (self->handle);
  PyObject          *_o = PyStructSequence_New (BerMeterObj_ber_type);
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

static PyStructSequence_Field BerMeterObj_measure_fields[] = {
  { "ser", "Symbol error rate." },
  { "ser_lo", "Its lower confidence limit." },
  { "ser_hi", "Its upper confidence limit." },
  { "ber", "Bit error rate, on Gray labels." },
  { "ber_lo", "Its lower confidence limit." },
  { "ber_hi", "Its upper confidence limit." },
  { "errors", "Symbol errors." },
  { "symbols", "Symbols scored." },
  { "bit_errors", "Bit errors." },
  { "bits", "Bits scored." },
  { "evm_db", "EVM, the mean over bursts; NaN if none." },
  { "snr_db", "Blind Es/N0, likewise." },
  { "esn0_db", "The Es/N0 stated, NaN if none." },
  { "theory_ser", "The coherent bound there, NaN if none." },
  { "theory_ber", "Its Gray-coded bit rate." },
  { "loss_db", "dB lost against theory: dp_ber_meter_loss()." },
  { "loss_lo", "Its lower limit." },
  { "loss_hi", "Its upper limit." },
  { "start", "The start asked for in the last burst." },
  { "lo", "First symbol scored in the last burst." },
  { "hi", "One past the last, at most the truth's end." },
  { "least", "The fewest symbols that burst needed." },
  { "measured", "Bursts scored." },
  { "refused", "Bursts refused, which the rates leave out." },
  { "ok", "1 when the verdict is DP_BER_VERDICT_OK." },
  { NULL, NULL },
};
static PyStructSequence_Desc BerMeterObj_measure_desc
    = { "doppler.ber.BerReport",
        "An error rate with what is needed to believe it. `ok` is 1 when "
        "`BerMeter.verdict` is \"ok\"; NaN where the Es/N0 was not given or "
        "nothing was scored.",
        BerMeterObj_measure_fields, 25 };
static PyTypeObject *BerMeterObj_measure_type = NULL;

static PyObject *
BerMeterObj_measure (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "rx", "esn0_db", "start", "n_marker", "lag_span", "pfa", NULL };
  PyObject          *rx_obj       = NULL;
  double             esn0_db      = DP_BER_ESN0_NONE;
  PyObject          *start_obj    = NULL;
  unsigned long long start_raw    = 0;
  PyObject          *n_marker_obj = NULL;
  unsigned long long n_marker_raw = 0;
  int                lag_span     = 0;
  double             pfa          = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|dOOid", _kwlist, &rx_obj,
                                    &esn0_db, &start_obj, &n_marker_obj,
                                    &lag_span, &pfa))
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
  if (n_marker_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_marker_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_marker_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_marker_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_marker_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_marker: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         n_marker = (size_t)n_marker_raw;
  PyArrayObject *rx_arr
      = jm_array_arg (rx_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "rx");
  if (!rx_arr)
    {
      return NULL;
    }
  const float _Complex *rx     = (const float _Complex *)PyArray_DATA (rx_arr);
  size_t                rx_len = (size_t)PyArray_SIZE (rx_arr);
  if (!BerMeterObj_measure_type)
    {
      BerMeterObj_measure_type
          = PyStructSequence_NewType (&BerMeterObj_measure_desc);
      if (!BerMeterObj_measure_type)
        {
          Py_DECREF (rx_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (rx_arr);
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  dp_ber_meter_report_t _r;
  void                 *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _r = dp_ber_meter_measure (_jm_h, rx, rx_len, esn0_db, start, n_marker,
                               lag_span, pfa);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (rx_arr);
      return NULL;
    }
  Py_DECREF (rx_arr);
  PyObject *_o = PyStructSequence_New (BerMeterObj_measure_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.ser));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.ser_lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.ser_hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.ber));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.ber_lo));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.ber_hi));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 7, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  PyStructSequence_SET_ITEM (
      _o, 8, PyLong_FromUnsignedLongLong ((unsigned long long)_r.bit_errors));
  PyStructSequence_SET_ITEM (
      _o, 9, PyLong_FromUnsignedLongLong ((unsigned long long)_r.bits));
  PyStructSequence_SET_ITEM (_o, 10, PyFloat_FromDouble (_r.evm_db));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.snr_db));
  PyStructSequence_SET_ITEM (_o, 12, PyFloat_FromDouble (_r.esn0_db));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.theory_ser));
  PyStructSequence_SET_ITEM (_o, 14, PyFloat_FromDouble (_r.theory_ber));
  PyStructSequence_SET_ITEM (_o, 15, PyFloat_FromDouble (_r.loss_db));
  PyStructSequence_SET_ITEM (_o, 16, PyFloat_FromDouble (_r.loss_lo));
  PyStructSequence_SET_ITEM (_o, 17, PyFloat_FromDouble (_r.loss_hi));
  PyStructSequence_SET_ITEM (
      _o, 18, PyLong_FromUnsignedLongLong ((unsigned long long)_r.start));
  PyStructSequence_SET_ITEM (
      _o, 19, PyLong_FromUnsignedLongLong ((unsigned long long)_r.lo));
  PyStructSequence_SET_ITEM (
      _o, 20, PyLong_FromUnsignedLongLong ((unsigned long long)_r.hi));
  PyStructSequence_SET_ITEM (
      _o, 21, PyLong_FromUnsignedLongLong ((unsigned long long)_r.least));
  PyStructSequence_SET_ITEM (
      _o, 22, PyLong_FromUnsignedLongLong ((unsigned long long)_r.measured));
  PyStructSequence_SET_ITEM (
      _o, 23, PyLong_FromUnsignedLongLong ((unsigned long long)_r.refused));
  PyStructSequence_SET_ITEM (_o, 24, PyLong_FromLong ((long)_r.ok));
  return _o;
}

static PyStructSequence_Field BerMeterObj_report_fields[] = {
  { "ser", "Symbol error rate." },
  { "ser_lo", "Its lower confidence limit." },
  { "ser_hi", "Its upper confidence limit." },
  { "ber", "Bit error rate, on Gray labels." },
  { "ber_lo", "Its lower confidence limit." },
  { "ber_hi", "Its upper confidence limit." },
  { "errors", "Symbol errors." },
  { "symbols", "Symbols scored." },
  { "bit_errors", "Bit errors." },
  { "bits", "Bits scored." },
  { "evm_db", "EVM, the mean over bursts; NaN if none." },
  { "snr_db", "Blind Es/N0, likewise." },
  { "esn0_db", "The Es/N0 stated, NaN if none." },
  { "theory_ser", "The coherent bound there, NaN if none." },
  { "theory_ber", "Its Gray-coded bit rate." },
  { "loss_db", "dB lost against theory: dp_ber_meter_loss()." },
  { "loss_lo", "Its lower limit." },
  { "loss_hi", "Its upper limit." },
  { "start", "The start asked for in the last burst." },
  { "lo", "First symbol scored in the last burst." },
  { "hi", "One past the last, at most the truth's end." },
  { "least", "The fewest symbols that burst needed." },
  { "measured", "Bursts scored." },
  { "refused", "Bursts refused, which the rates leave out." },
  { "ok", "1 when the verdict is DP_BER_VERDICT_OK." },
  { NULL, NULL },
};
static PyStructSequence_Desc BerMeterObj_report_desc
    = { "doppler.ber.BerReport",
        "An error rate with what is needed to believe it. `ok` is 1 when "
        "`BerMeter.verdict` is \"ok\"; NaN where the Es/N0 was not given or "
        "nothing was scored.",
        BerMeterObj_report_fields, 25 };
static PyTypeObject *BerMeterObj_report_type = NULL;

static PyObject *
BerMeterObj_report (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "esn0_db", NULL };
  double       esn0_db   = DP_BER_ESN0_NONE;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|d", _kwlist, &esn0_db))
    return NULL;
  if (!BerMeterObj_report_type)
    {
      BerMeterObj_report_type
          = PyStructSequence_NewType (&BerMeterObj_report_desc);
      if (!BerMeterObj_report_type)
        {
          return NULL;
        }
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  dp_ber_meter_report_t _r = dp_ber_meter_report (self->handle, esn0_db);
  PyObject             *_o = PyStructSequence_New (BerMeterObj_report_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.ser));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.ser_lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.ser_hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.ber));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.ber_lo));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.ber_hi));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 7, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  PyStructSequence_SET_ITEM (
      _o, 8, PyLong_FromUnsignedLongLong ((unsigned long long)_r.bit_errors));
  PyStructSequence_SET_ITEM (
      _o, 9, PyLong_FromUnsignedLongLong ((unsigned long long)_r.bits));
  PyStructSequence_SET_ITEM (_o, 10, PyFloat_FromDouble (_r.evm_db));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.snr_db));
  PyStructSequence_SET_ITEM (_o, 12, PyFloat_FromDouble (_r.esn0_db));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.theory_ser));
  PyStructSequence_SET_ITEM (_o, 14, PyFloat_FromDouble (_r.theory_ber));
  PyStructSequence_SET_ITEM (_o, 15, PyFloat_FromDouble (_r.loss_db));
  PyStructSequence_SET_ITEM (_o, 16, PyFloat_FromDouble (_r.loss_lo));
  PyStructSequence_SET_ITEM (_o, 17, PyFloat_FromDouble (_r.loss_hi));
  PyStructSequence_SET_ITEM (
      _o, 18, PyLong_FromUnsignedLongLong ((unsigned long long)_r.start));
  PyStructSequence_SET_ITEM (
      _o, 19, PyLong_FromUnsignedLongLong ((unsigned long long)_r.lo));
  PyStructSequence_SET_ITEM (
      _o, 20, PyLong_FromUnsignedLongLong ((unsigned long long)_r.hi));
  PyStructSequence_SET_ITEM (
      _o, 21, PyLong_FromUnsignedLongLong ((unsigned long long)_r.least));
  PyStructSequence_SET_ITEM (
      _o, 22, PyLong_FromUnsignedLongLong ((unsigned long long)_r.measured));
  PyStructSequence_SET_ITEM (
      _o, 23, PyLong_FromUnsignedLongLong ((unsigned long long)_r.refused));
  PyStructSequence_SET_ITEM (_o, 24, PyLong_FromLong ((long)_r.ok));
  return _o;
}

static PyObject *
BerMeterObj_marker_place (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "rx", "t0", "n_marker", "lag_span", "pfa", NULL };
  PyObject    *rx_obj    = NULL;
  PyObject    *t0_obj    = NULL;
  unsigned long long t0_raw       = 0;
  PyObject          *n_marker_obj = NULL;
  unsigned long long n_marker_raw = 0;
  int                lag_span     = 0;
  double             pfa          = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OOid", _kwlist, &rx_obj,
                                    &t0_obj, &n_marker_obj, &lag_span, &pfa))
    return NULL;
  if (t0_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (t0_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      t0_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((t0_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || t0_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "t0: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t t0 = (size_t)t0_raw;
  if (n_marker_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_marker_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_marker_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_marker_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_marker_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_marker: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         n_marker = (size_t)n_marker_raw;
  PyArrayObject *rx_arr
      = jm_array_arg (rx_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "rx");
  if (!rx_arr)
    {
      return NULL;
    }
  const float _Complex *rx     = (const float _Complex *)PyArray_DATA (rx_arr);
  size_t                rx_len = (size_t)PyArray_SIZE (rx_arr);
  if (!self->handle)
    {
      Py_DECREF (rx_arr);
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  int64_t y;
  void   *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    y = dp_ber_meter_marker_place (_jm_h, rx, rx_len, t0, n_marker, lag_span,
                                   pfa);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (rx_arr);
      return NULL;
    }
  Py_DECREF (rx_arr);
  return PyLong_FromLongLong ((long long)y);
}

static PyStructSequence_Field BerMeterObj_interval_fields[] = {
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
static PyStructSequence_Desc BerMeterObj_interval_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        BerMeterObj_interval_fields, 7 };
static PyTypeObject *BerMeterObj_interval_type = NULL;

static PyObject *
BerMeterObj_interval (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char       *_kwlist[]   = { "errors", "symbols", NULL };
  PyObject          *errors_obj  = NULL;
  unsigned long long errors_raw  = 0ULL;
  PyObject          *symbols_obj = NULL;
  unsigned long long symbols_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &errors_obj,
                                    &symbols_obj))
    return NULL;
  if (errors_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (errors_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      errors_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((errors_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || errors_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "errors: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t errors = (size_t)errors_raw;
  if (symbols_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (symbols_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      symbols_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((symbols_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || symbols_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "symbols: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t symbols = (size_t)symbols_raw;
  if (!BerMeterObj_interval_type)
    {
      BerMeterObj_interval_type
          = PyStructSequence_NewType (&BerMeterObj_interval_desc);
      if (!BerMeterObj_interval_type)
        {
          return NULL;
        }
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  dp_rate_interval_t _r
      = dp_ber_meter_interval (self->handle, errors, symbols);
  PyObject *_o = PyStructSequence_New (BerMeterObj_interval_type);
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

static PyStructSequence_Field BerMeterObj_loss_fields[] = {
  { "loss_db", "At the point estimate; NAN with no errors." },
  { "lo", "At the rate's lower limit; NAN with no errors." },
  { "hi", "At the rate's upper limit: the most lost." },
  { NULL, NULL },
};
static PyStructSequence_Desc BerMeterObj_loss_desc
    = { "doppler.ber.BerLoss",
        "Es/N0 lost against the coherent bound, in dB, with its interval. "
        "`loss_db` and `lo` are NaN with no errors counted; `hi` still holds.",
        BerMeterObj_loss_fields, 3 };
static PyTypeObject *BerMeterObj_loss_type = NULL;

static PyObject *
BerMeterObj_loss (BerMeterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "esn0_db", NULL };
  double       esn0_db   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &esn0_db))
    return NULL;
  if (!BerMeterObj_loss_type)
    {
      BerMeterObj_loss_type
          = PyStructSequence_NewType (&BerMeterObj_loss_desc);
      if (!BerMeterObj_loss_type)
        {
          return NULL;
        }
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  dp_ber_loss_t _r = dp_ber_meter_loss (self->handle, esn0_db);
  PyObject     *_o = PyStructSequence_New (BerMeterObj_loss_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.loss_db));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  return _o;
}

static PyObject *
BerMeterObj_state_bytes (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_ber_meter_state_bytes (self->handle));
}

static PyObject *
BerMeterObj_get_state (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  size_t    _n = dp_ber_meter_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_ber_meter_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
BerMeterObj_set_state (BerMeterObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_ber_meter_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_ber_meter_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
BerMeter_getprop_errors (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_errors (self->handle));
}
static PyObject *
BerMeter_getprop_symbols (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_symbols (self->handle));
}
static PyObject *
BerMeter_getprop_bit_errors (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_bit_errors (self->handle));
}
static PyObject *
BerMeter_getprop_bits (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_bits (self->handle));
}
static PyObject *
BerMeter_getprop_skipped (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_skipped (self->handle));
}
static PyObject *
BerMeter_getprop_m (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_ber_meter_get_m (self->handle));
}
static PyObject *
BerMeter_getprop_target_errors (BerMeterObject *self,
                                void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_target_errors (self->handle));
}
static PyObject *
BerMeter_getprop_conf (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ber_meter_get_conf (self->handle));
}
static PyObject *
BerMeter_getprop_enough (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_ber_meter_get_enough (self->handle));
}
static PyObject *
BerMeter_getprop_lag (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_ber_meter_get_lag (self->handle));
}
static PyObject *
BerMeter_getprop_phase (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ber_meter_get_phase (self->handle));
}
static PyObject *
BerMeter_getprop_align_stat (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ber_meter_get_align_stat (self->handle));
}
static PyObject *
BerMeter_getprop_align_margin_db (BerMeterObject *self,
                                  void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ber_meter_get_align_margin_db (self->handle));
}
static PyObject *
BerMeter_getprop_align_runner_db (BerMeterObject *self,
                                  void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ber_meter_get_align_runner_db (self->handle));
}
static PyObject *
BerMeter_getprop_align_occurrences (BerMeterObject *self,
                                    void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_align_occurrences (self->handle));
}
static PyObject *
BerMeter_getprop_align_slips (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_ber_meter_get_align_slips (self->handle));
}
static PyObject *
BerMeter_getprop_align_saturated (BerMeterObject *self,
                                  void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_ber_meter_get_align_saturated (self->handle));
}
static PyObject *
BerMeter_getprop_align_ok (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_ber_meter_get_align_ok (self->handle));
}
static PyObject *
BerMeter_getprop_verdict (BerMeterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  long        _v = (long)(self->handle->verdict);
  const char *_s = _enumstr_8_BerMeter_ber_verdict (_v);
  if (!_s)
    {
      PyErr_Format (PyExc_ValueError,
                    "verdict holds ber_verdict value %ld, which is none of"
                    " its choices",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_s);
}
static PyObject *
BerMeter_getprop_align_refusal (BerMeterObject *self,
                                void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BerMeter is destroyed");
      return NULL;
    }
  long        _v = (long)(dp_ber_meter_get_align_refusal (self->handle));
  const char *_s = _enumstr_8_BerMeter_ber_align_refusal (_v);
  if (!_s)
    {
      PyErr_Format (
          PyExc_ValueError,
          "align_refusal holds ber_align_refusal value %ld, which is none of"
          " its choices",
          _v);
      return NULL;
    }
  return PyUnicode_FromString (_s);
}

static PyGetSetDef BerMeter_getset[] = {
  { "errors", (getter)BerMeter_getprop_errors, NULL,
    "Symbol errors counted so far.\n", NULL },
  { "symbols", (getter)BerMeter_getprop_symbols, NULL,
    "Symbols scored so far.\n", NULL },
  { "bit_errors", (getter)BerMeter_getprop_bit_errors, NULL,
    "Gray-coded bit errors counted so far.\n", NULL },
  { "bits", (getter)BerMeter_getprop_bits, NULL, "Bits scored so far.\n",
    NULL },
  { "skipped", (getter)BerMeter_getprop_skipped, NULL,
    "Symbols skipped: covered by a marker occurrence, or with a truth index "
    "outside the installed sequence. Marker symbols are excluded on purpose "
    "-- they are known, so scoring them would flatter the rate with symbols "
    "that had no chance of being wrong.\n",
    NULL },
  { "m", (getter)BerMeter_getprop_m, NULL, "Constellation order.\n", NULL },
  { "target_errors", (getter)BerMeter_getprop_target_errors, NULL,
    "The inverse-binomial stop condition.\n", NULL },
  { "conf", (getter)BerMeter_getprop_conf, NULL,
    "Two-sided confidence level used by ser() and ber().\n", NULL },
  { "enough", (getter)BerMeter_getprop_enough, NULL,
    "True once target_errors have been counted. THE stop condition for a "
    "measurement loop: fix the ERROR count and let the symbol count fall out "
    "(inverse binomial sampling), so the relative standard error is 1/sqrt(r) "
    "-- a function of the error count alone. Stopping on a fixed symbol count "
    "instead makes the precision depend on the very rate being measured: "
    "20000 symbols at SER 1e-3 gives ~20 errors and ~22% relative error, "
    "which reads as real seed-to-seed variation in the receiver and is not.\n",
    NULL },
  { "lag", (getter)BerMeter_getprop_lag, NULL,
    "Alignment from the last align(): rx[i] carries truth[i + lag].\n", NULL },
  { "phase", (getter)BerMeter_getprop_phase, NULL,
    "Absolute residual constellation rotation from the last align(), radians. "
    "The marker resolves this outright, so there is no M-fold ambiguity left "
    "to search over.\n",
    NULL },
  { "align_stat", (getter)BerMeter_getprop_align_stat, NULL,
    "Detection statistic at the correlation peak, in threshold units.\n",
    NULL },
  { "align_margin_db", (getter)BerMeter_getprop_align_margin_db, NULL,
    "20*log10(stat/threshold) -- headroom over the false-alarm gate. Negative "
    "means the alignment was NOT detected.\n",
    NULL },
  { "align_runner_db", (getter)BerMeter_getprop_align_runner_db, NULL,
    "Peak over the best runner-up lag, dB. Under ~3 dB the peak is ambiguous "
    "and the alignment is rejected.\n",
    NULL },
  { "align_occurrences", (getter)BerMeter_getprop_align_occurrences, NULL,
    "Marker occurrences combined non-coherently.\n", NULL },
  { "align_slips", (getter)BerMeter_getprop_align_slips, NULL,
    "Occurrences whose phase disagreed with the peak by more than half a "
    "decision sector -- cycle slips.\n",
    NULL },
  { "align_saturated", (getter)BerMeter_getprop_align_saturated, NULL,
    "True when the peak sat on an edge of the lag search: lag_span is too "
    "small and the result is not trustworthy.\n",
    NULL },
  { "align_ok", (getter)BerMeter_getprop_align_ok, NULL,
    "True when the last align() was detected, unambiguous and unsaturated. "
    "score() is meaningless unless this is True.\n",
    NULL },
  { "verdict", (getter)BerMeter_getprop_verdict, NULL,
    "The first reason not to believe the last report, or \"ok\": \"refused\", "
    "\"no_symbols\", \"evm_too_good\", \"beats_theory\", \"snr_off\", "
    "\"scattered\" or \"few_errors\", each explained by report(). "
    "\"unmeasured\" before any.\n",
    NULL },
  { "align_refusal", (getter)BerMeter_getprop_align_refusal, NULL,
    "Why the last align() was refused, by name: \"none\" when it was not, "
    "\"too_short\" (a longer record or marker, or a wider lag_span), "
    "\"not_detected\" (a longer marker, or more Es/N0), \"at_edge\" (a wider "
    "lag_span), \"ambiguous\" (the marker repeats itself: marker_place() "
    "finds a better one), \"no_marker\" (from measure(): no stretch of the "
    "truth can fix a place), \"wrong_truth\" (none is installed, or not the "
    "one the alignment came from: score() counts nothing until set_truth() "
    "installs it, or align() runs again), or \"untried\" before any.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
BerMeterObj_destroy (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_ber_meter_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
BerMeterObj_enter (BerMeterObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
BerMeterObj_exit (BerMeterObject *self, PyObject *args)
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
      dp_ber_meter_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef BerMeterObj_methods[] = {
  { "reset", (PyCFunction)BerMeterObj_reset, METH_NOARGS,
    "Zero the running counters; keep the configuration and the truth.\n"
    "\n"
    "Returns the meter to a fresh count while preserving m, the error\n"
    "target, the confidence level and the installed truth sequence, so one\n"
    "meter can measure independent captures back to back without\n"
    "reinstalling truth. The last detected alignment is left untouched; call\n"
    "align() again for the next capture before scoring it.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> truth = rng.integers(0, 4, size=400).astype(np.uint8)\n"
    ">>> ang = 2 * np.pi * truth / 4 + np.pi / 4\n"
    ">>> rx = np.exp(1j * ang).astype(np.complex64)\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx, n_marker=64)\n"
    "1\n"
    ">>> met.score(rx)\n"
    "336\n"
    ">>> met.symbols\n"
    "336\n"
    ">>> met.reset()               # reuse the meter for the next capture\n"
    ">>> (met.errors, met.symbols)\n"
    "(0, 0)\n" },

  { "set_truth", (PyCFunction)(void *)BerMeterObj_set_truth,
    METH_VARARGS | METH_KEYWORDS,
    "set_truth(truth) -> None\n"
    "\n"
    "Install the transmitted symbol INDICES (0..m-1, not Gray labels) this "
    "meter scores against. Copied, so the caller's buffer need not outlive "
    "the call, and reused across every burst. Raises ValueError if any index "
    "is outside 0..m-1.\n"
    "\n"
    "Copied, so the caller's buffer need not outlive the call, and reused\n"
    "across every burst. Values are symbol INDICES in `0..m-1` (not Gray\n"
    "labels): the meter Gray-encodes each side itself when it counts bit\n"
    "errors, so handing it Gray labels would double-encode and inflate the\n"
    "rate.\n"
    "\n"
    "After installing a different truth, call align() or measure() before\n"
    "score(): an alignment belongs to the truth it came from, and score()\n"
    "counts nothing against another. Installing the same one again keeps the\n"
    "alignment. They are told apart by length and CRC-32.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "truth : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Transmitted symbol indices, each in `0..m-1`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_truth failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> truth = np.array(\n"
    "...     [0, 3, 1, 2, 2, 0], dtype=np.uint8)  # indices, 0..3\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.set_truth(np.array([9], dtype=np.uint8))  # 9 is not in 0..3\n"
    "Traceback (most recent call last):\n"
    "ValueError: set_truth failed (rc=-4)\n" },
  { "align", (PyCFunction)(void *)BerMeterObj_align,
    METH_VARARGS | METH_KEYWORDS,
    "align(rx, t0, n_marker, period, lag_span, pfa) -> int\n"
    "\n"
    "Detect where the recovered symbols sit against truth, returning a "
    "BerAlign. The alignment is DETECTED by correlating a known marker -- "
    "truth[t0 : t0+n_marker], optionally repeating every `period` symbols -- "
    "and gated by a false-alarm probability, NOT searched by minimising the "
    "error count. That distinction is the whole point: a min-over-(lag, "
    "rotation) search is an optimisation over the answer, and it both "
    "false-passes on a lucky alignment and false-floors when the true lag "
    "falls outside the span. A marker too short to identify an alignment "
    "returns ok=False rather than a plausible wrong lag. Repeats are combined "
    "non-coherently, which raises the processing gain and exposes cycle "
    "slips.\n"
    "\n"
    "Correlates the known marker `truth[t0 .. t0 + n_marker)` against rx\n"
    "over a span of lags, gates the peak with a false-alarm probability, and\n"
    "stores the winning lag, absolute carrier phase and marker geometry on\n"
    "the meter so score() later uses exactly this detection — never a lag\n"
    "searched to minimise the error count. The peak's phase is the ABSOLUTE\n"
    "constellation rotation, so no M-fold ambiguity is left to resolve; a\n"
    "marker too short to clear the gate reports failure rather than a\n"
    "plausible wrong lag. Read the outcome through align_ok, lag, phase and\n"
    "align_margin_db.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx : npt.NDArray[np.complex64]\n"
    "    Recovered symbols to align against the truth.\n"
    "t0 : int, default 0\n"
    "    Truth index of the marker's first occurrence.\n"
    "n_marker : int, default 0\n"
    "    Marker length in symbols; 0 selects DP_BER_SYNC_SYMS.\n"
    "period : int, default 0\n"
    "    Repeat period in symbols; 0 for a single occurrence.\n"
    "lag_span : int, default 0\n"
    "    Search half-width in symbols; 0 selects DP_BER_LAG_SPAN.\n"
    "pfa : float, default 0.0\n"
    "    Whole-search false-alarm probability; 0 selects 1e-6.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    1 when the detection passed its false-alarm gate, else 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> truth = rng.integers(0, 4, size=600).astype(np.uint8)\n"
    ">>> ang = 2 * np.pi * truth / 4 + np.pi / 4\n"
    ">>> rx = np.exp(1j * ang).astype(np.complex64)\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx, n_marker=64)     # correlate a 64-symbol marker\n"
    "1\n"
    ">>> met.lag, met.align_ok          # detected, so score() is valid\n"
    "(0, 1)\n" },
  { "score", (PyCFunction)(void *)BerMeterObj_score,
    METH_VARARGS | METH_KEYWORDS,
    "score(rx, lo, hi) -> int\n"
    "\n"
    "Score rx[lo:hi] against the truth and accumulate; returns the symbols "
    "scored. With no hi, to the end of rx. Uses the supplied alignment "
    "VERBATIM -- no lag search, no rotation search, no minimisation of any "
    "kind over the answer. Uses the alignment align() last detected, together "
    "with the marker geometry that found it, so a measurement cannot be "
    "handed an alignment belonging to a different burst. Symbols covered by a "
    "marker occurrence are excluded, as are any whose truth index falls "
    "outside the installed sequence; both land in `skipped`. Before any "
    "align(), after one that failed, or with another truth than the one it "
    "was aligned to, it scores nothing, leaves the counters alone and returns "
    "0, rather than scoring at lag 0 and phase 0.\n"
    "\n"
    "Demodulates each symbol in the window under the alignment the last\n"
    "align() detected — its lag and absolute phase — and tallies symbol and\n"
    "Gray-coded bit errors against the installed truth. The alignment is\n"
    "used VERBATIM: no lag search, no rotation search, no minimisation of\n"
    "any kind over the answer. Symbols covered by a marker occurrence are\n"
    "excluded, as are any whose truth index falls outside the installed\n"
    "sequence; both land in skipped. The EVM and the blind Es/N0 are read\n"
    "over the part of the window that the sequence covers, so what a\n"
    "receiver puts out before the first known symbol or after the last one\n"
    "does not count against it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx : npt.NDArray[np.complex64]\n"
    "    Recovered symbols to score.\n"
    "lo : int, default 0\n"
    "    First symbol index to score (inclusive).\n"
    "hi : int, default SIZE_MAX\n"
    "    One past the last symbol index to score. Any value past the end\n"
    "    means the end, which is what Python passes when it is left out; `hi\n"
    "    = 0` is an empty window.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Symbols actually scored (window length minus skipped symbols).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> truth = rng.integers(0, 4, size=800).astype(np.uint8)\n"
    ">>> ang = 2 * np.pi * truth / 4 + np.pi / 4\n"
    ">>> rx = np.exp(1j * ang).astype(np.complex64)\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx, n_marker=64)\n"
    "1\n"
    ">>> met.score(rx)   # the 64 marker symbols are excluded\n"
    "736\n"
    ">>> met.errors, met.skipped\n"
    "(0, 64)\n" },
  { "ser", (PyCFunction)BerMeterObj_ser, METH_NOARGS,
    "ser() -> RateInterval record (p_hat, lo, hi, rel, conf, errors, "
    "symbols)\n"
    "\n"
    "Symbol error rate with its EXACT confidence interval, as a RateInterval. "
    "Assert on `lo`, never on `p_hat`: comparing the lower limit against a "
    "spec is the form that cannot flake on counting noise. The interval is "
    "the Gamma/chi-square one for inverse binomial sampling -- no normal "
    "approximation anywhere, so it stays honest at the small error counts "
    "where a Wald interval is worst -- and its quantiles come from doppler's "
    "own detection primitives rather than a second copy of an "
    "incomplete-gamma kernel.\n"
    "\n"
    "Divides the accumulated symbol-error count by the symbols scored and\n"
    "wraps it in the exact Gamma/chi-square interval for inverse binomial\n"
    "sampling — no normal approximation anywhere. Assert on lo, never on\n"
    "p_hat: comparing the lower limit against a spec is the form that cannot\n"
    "flake on counting noise.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,\n"
    "    symbols)` — the symbol error rate with its exact two-sided limits.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> truth = rng.integers(0, 4, size=800).astype(np.uint8)\n"
    ">>> ang = 2 * np.pi * truth / 4 + np.pi / 4\n"
    ">>> rx = np.exp(1j * ang).astype(np.complex64)\n"
    ">>> rx[200:260:5] *= -1            # corrupt 12 symbols (pi rotation)\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx, n_marker=64)\n"
    "1\n"
    ">>> _ = met.score(rx)\n"
    ">>> r = met.ser()\n"
    ">>> r.errors, r.symbols\n"
    "(12, 736)\n"
    ">>> round(r.lo, 4)                 # assert on lo, never on p_hat\n"
    "0.0067\n" },
  { "ber", (PyCFunction)BerMeterObj_ber, METH_NOARGS,
    "ber() -> RateInterval record (p_hat, lo, hi, rel, conf, errors, "
    "symbols)\n"
    "\n"
    "Gray-coded bit error rate with its EXACT confidence interval, as a "
    "RateInterval. Same statistics as ser(), counted over bits.\n"
    "\n"
    "The same exact statistics as ser(), counted over Gray-coded bits rather\n"
    "than symbols, so a QPSK/8PSK symbol error contributes as many bit\n"
    "errors as its Gray labels differ by. Assert on lo, never on p_hat.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,\n"
    "    symbols)` — the bit error rate with its exact two-sided limits\n"
    "    (`errors` and `symbols` are bit counts here).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> truth = rng.integers(0, 4, size=800).astype(np.uint8)\n"
    ">>> ang = 2 * np.pi * truth / 4 + np.pi / 4\n"
    ">>> rx = np.exp(1j * ang).astype(np.complex64)\n"
    ">>> rx[200:260:5] *= -1            # corrupt 12 symbols\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx, n_marker=64)\n"
    "1\n"
    ">>> _ = met.score(rx)\n"
    ">>> r = met.ber()                  # as ser(), but over bits\n"
    ">>> r.errors, r.symbols\n"
    "(24, 1472)\n"
    ">>> round(r.lo, 4)\n"
    "0.009\n" },
  { "measure", (PyCFunction)(void *)BerMeterObj_measure,
    METH_VARARGS | METH_KEYWORDS,
    "measure(rx, esn0_db, start, n_marker, lag_span, pfa) -> BerReport record "
    "(ser, ser_lo, ser_hi, ber, ber_lo, ber_hi, errors, symbols, bit_errors, "
    "bits, evm_db, snr_db, esn0_db, theory_ser, theory_ber, loss_db, loss_lo, "
    "loss_hi, start, lo, hi, least, measured, refused, ok)\n"
    "\n"
    "Measure one burst: place a marker, align, score, and report.\n"
    "\n"
    "The shortest call is `measure(rx)`: the received symbols, and the known\n"
    "ones installed by set_truth(). It accumulates, so call it once a burst\n"
    "and read the last report.\n"
    "\n"
    "The alignment is detected on a marker, a stretch of the truth that is\n"
    "then left out of the score, or the burst is refused. It is never scored\n"
    "at a guessed lag. A refused burst is counted in `refused`, its symbols\n"
    "are in no rate, and the verdict stays \"refused\" until reset().\n"
    "\n"
    "**A receiver's pull-in is scored unless you leave it out.** The symbols\n"
    "before its loops settle are worse than the rest, and the call cannot\n"
    "tell them from a bad receiver's. Pass as start the later of\n"
    "dp_ber_lock_window()'s `at`, where the receiver publishes lock flags,\n"
    "and dp_ber_settle_syms() of its loop bandwidths.\n"
    "\n"
    "The marker lies a lag span past start and the score begins after it, at\n"
    "symbol 456 with the defaults and no lag. A burst that ends sooner is\n"
    "refused as \"too_short\", and `least` is the length it needed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx : npt.NDArray[np.complex64]\n"
    "    Recovered symbols.\n"
    "esn0_db : float, default DP_BER_ESN0_NONE\n"
    "    Matched-filter Es/N0, dB, where it is known: the report then has\n"
    "    the theory and the loss, and the verdict uses them. Left out (NaN),\n"
    "    they are NaN.\n"
    "start : int, default 0\n"
    "    First symbol that may be scored.\n"
    "n_marker : int, default 0\n"
    "    Marker length; 0 selects 256.\n"
    "lag_span : int, default 0\n"
    "    Lags searched either side; 0 selects 200.\n"
    "pfa : float, default 0.0\n"
    "    Chance that unrelated symbols align, over the whole search; 0\n"
    "    selects 1e-6.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BerReport\n"
    "    The report on everything accumulated so far.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> truth = rng.integers(0, 2, size=20000).astype(np.uint8)\n"
    ">>> noise = rng.normal(size=(2, truth.size)) * 10 ** (-4 / 20) / 2**0.5\n"
    ">>> rx = (1.0 - 2.0 * truth + noise[0] + 1j * noise[1]).astype(\n"
    "...     np.complex64)\n"
    ">>> met = BerMeter(m=2)\n"
    ">>> met.set_truth(truth)\n"
    ">>> rep = met.measure(rx)                 # an ideal receiver at 4 dB\n"
    ">>> rep.ok, met.verdict, met.lag\n"
    "(1, 'ok', 0)\n"
    ">>> rep.ser_lo < 0.0125 < rep.ser_hi      # theory at 4 dB\n"
    "True\n"
    ">>> met.reset()\n"
    ">>> rep = met.measure(rx, esn0_db=4.0)\n"
    ">>> rep.loss_lo < 0.0 < rep.loss_hi\n"
    "True\n" },
  { "report", (PyCFunction)(void *)BerMeterObj_report,
    METH_VARARGS | METH_KEYWORDS,
    "report(esn0_db) -> BerReport record (ser, ser_lo, ser_hi, ber, ber_lo, "
    "ber_hi, errors, symbols, bit_errors, bits, evm_db, snr_db, esn0_db, "
    "theory_ser, theory_ber, loss_db, loss_lo, loss_hi, start, lo, hi, least, "
    "measured, refused, ok)\n"
    "\n"
    "The report on what has been accumulated, by measure() or score().\n"
    "\n"
    "The verdict is the first of these that holds:\n"
    "\n"
    "- `refused`: measure() refused a burst;\n"
    "- `no_symbols`: nothing was scored;\n"
    "- `evm_too_good`: the EVM is 2 dB or more under what an ideal stream\n"
    "  reads at esn0_db (dp_ber_evm_ideal_db()), so esn0_db is wrong;\n"
    "- `beats_theory`: so few errors that a receiver on the coherent bound\n"
    "  at esn0_db makes them less than once in a million reports\n"
    "  (DP_BER_SYNC_PFA). The rate has to be 71 % under the theory with 10\n"
    "  errors counted, 36 % with 100 and 14 % with 1,000. Errors that come\n"
    "  in pairs, as from differential decoding, vary more: up to once in\n"
    "  about 1,000 reports;\n"
    "- `snr_off`: the symbols' own Es/N0 (dp_snr_m2m4_db()) is over 3 dB\n"
    "  from esn0_db: it is wrong, or the receiver loses that much;\n"
    "- `scattered`: the EVM is over 2 dB worse than an ideal stream's at the\n"
    "  symbols' own Es/N0, so the symbols are not where the noise alone\n"
    "  would put them: a carrier not recovered, for one. Over 30 dB it is\n"
    "  judged as at 30;\n"
    "- `few_errors`: fewer than `target_errors`;\n"
    "- `ok`.\n"
    "\n"
    "Without esn0_db the three that use it are skipped.\n"
    "\n"
    "**`ok` is not proof of a steady constellation at low Es/N0.** Where the\n"
    "noise is as wide as a decision sector, a spinning one looks the same as\n"
    "a still one: up to about 0 dB at BPSK, 7 at QPSK and 12 at 8PSK. Look\n"
    "at the error rate there: a spinning stream's is near chance, `(m - 1) /\n"
    "m`, however good the verdict.\n"
    "\n"
    "The limits are for 544 scored symbols or more, a 1,000-symbol burst. On\n"
    "fewer, the readings scatter more and an ideal stream may be called\n"
    "wrong; the ber_meter report says how often. None of the checks sees a\n"
    "window that is still settling: that is `start`'s to exclude.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "esn0_db : float, default DP_BER_ESN0_NONE\n"
    "    As in dp_ber_meter_measure().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BerReport\n"
    "    The report.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> sent = np.random.default_rng(0).integers(0, 2, 2000, "
    "dtype=np.uint8)\n"
    ">>> met = BerMeter(m=2)\n"
    ">>> met.set_truth(sent)\n"
    ">>> _ = met.measure((1.0 - 2.0 * sent).astype(np.complex64))\n"
    ">>> rep = met.report()                # the same again, no new burst\n"
    ">>> rep.errors, rep.symbols, met.verdict\n"
    "(0, 1544, 'few_errors')\n" },
  { "marker_place", (PyCFunction)(void *)BerMeterObj_marker_place,
    METH_VARARGS | METH_KEYWORDS,
    "marker_place(rx, t0, n_marker, lag_span, pfa) -> int\n"
    "\n"
    "The first stretch of the truth, from t0 on, that can fix an\n"
    "alignment: where to put align()'s marker.\n"
    "\n"
    "Data that repeats, such as an idle pattern or a preamble of ones, looks\n"
    "the same at many lags, so a marker on it is refused at any Es/N0. This\n"
    "steps over such stretches. dp_ber_marker_place() on the installed\n"
    "truth.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx : npt.NDArray[np.complex64]\n"
    "    The burst to be aligned; its own noise is what the marker has to\n"
    "    stand out of.\n"
    "t0 : int, default 0\n"
    "    The preferred start.\n"
    "n_marker : int, default 0\n"
    "    Marker length; 0 selects 256.\n"
    "lag_span : int, default 0\n"
    "    Lags searched either side; 0 selects 200.\n"
    "pfa : float, default 0.0\n"
    "    False-alarm probability of the search; 0 selects 1e-6.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The marker start to hand to align() as `t0`, or -1 when no stretch\n"
    "    from there on can fix an alignment.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> truth = rng.integers(0, 2, size=4000).astype(np.uint8)\n"
    ">>> truth[:1000] = 1                    # an idle pattern first\n"
    ">>> rx = (1.0 - 2.0 * truth).astype(np.complex64)\n"
    ">>> met = BerMeter(m=2)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx), met.align_refusal    # on the idle pattern\n"
    "(0, 'not_detected')\n"
    ">>> met.align(rx, t0=met.marker_place(rx)), met.align_refusal\n"
    "(1, 'none')\n" },
  { "interval", (PyCFunction)(void *)BerMeterObj_interval,
    METH_VARARGS | METH_KEYWORDS,
    "interval(errors, symbols) -> RateInterval record (p_hat, lo, hi, rel, "
    "conf, errors, symbols)\n"
    "\n"
    "The exact confidence interval for error/trial counts gathered elsewhere, "
    "at this meter's confidence level. Same statistics as ser(): the "
    "Gamma/chi-square interval for inverse binomial sampling, with quantiles "
    "from doppler's own inverse regularized incomplete gamma rather than a "
    "normal approximation, so it stays honest at the small error counts where "
    "a Wald interval is worst. Assert on `lo`, never on `p_hat`.\n"
    "\n"
    "The pure-function face of the meter's statistics, at this meter's own\n"
    "confidence level: hand it any error and trial counts and it returns the\n"
    "same exact Gamma/chi-square interval ser() would, with quantiles from\n"
    "doppler's own inverse regularized incomplete gamma rather than a normal\n"
    "approximation, so it stays honest at the small error counts where a\n"
    "Wald interval is worst. Assert on lo, never on p_hat.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "errors : int\n"
    "    Errors counted, `r`.\n"
    "symbols : int\n"
    "    Trials counted, `N` (symbols, or bits for a BER).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,\n"
    "    symbols)` — the unbiased rate with its exact two-sided limits.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> met = BerMeter(m=4, conf=0.99)\n"
    ">>> ci = met.interval(errors=8, symbols=20000)   # external counts\n"
    ">>> round(ci.p_hat, 6), round(ci.lo, 6), round(ci.hi, 6)\n"
    "(0.00035, 0.000129, 0.000857)\n" },
  { "loss", (PyCFunction)(void *)BerMeterObj_loss,
    METH_VARARGS | METH_KEYWORDS,
    "loss(esn0_db) -> BerLoss record (loss_db, lo, hi)\n"
    "\n"
    "Implementation loss against the coherent bound, with its interval.\n"
    "\n"
    "dp_ber_loss_db() of ser(): the rate and both of its limits, each read\n"
    "through the theory curve. The interval is at the meter's own\n"
    "confidence. With no errors counted there is no loss to state, but `hi`\n"
    "still holds: the most the receiver can be losing.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "esn0_db : float\n"
    "    Matched-filter Es/N0 of the measurement, dB.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BerLoss\n"
    "    The loss in dB. A field is NAN where its rate is off the curve, as\n"
    "    dp_ber_esn0_db_for_ser() is.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import math\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ber import BerMeter\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> truth = rng.integers(0, 4, size=600).astype(np.uint8)\n"
    ">>> rx = np.exp(1j * (np.pi / 2 * truth + np.pi / 4))\n"
    ">>> met = BerMeter(m=4)\n"
    ">>> met.set_truth(truth)\n"
    ">>> met.align(rx.astype(np.complex64), n_marker=64)\n"
    "1\n"
    ">>> met.score(rx.astype(np.complex64))\n"
    "536\n"
    ">>> loss = met.loss(esn0_db=12.0)       # no errors in 536 symbols\n"
    ">>> math.isnan(loss.loss_db), round(loss.hi, 2)\n"
    "(True, 3.61)\n" },
  { "state_bytes", (PyCFunction)BerMeterObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the BerMeter has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)BerMeterObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the BerMeter has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)BerMeterObj_set_state, METH_O,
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
    "``RuntimeError`` if the BerMeter has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)BerMeterObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)BerMeterObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a BerMeter be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BerMeter\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)BerMeterObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the BerMeter.\n"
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

static PyTypeObject BerMeterObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.ber.BerMeter",
  .tp_basicsize                           = sizeof (BerMeterObject),
  .tp_dealloc                             = (destructor)BerMeterObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc = "Create a meter for constellation m stopping at target_errors.\n"
            "\n"
            "Parameters\n"
            "----------\n"
            "m : int, default 4\n"
            "    Constellation order (2, 4, 8).\n"
            "target_errors : int, default 200\n"
            "    Inverse-binomial stop condition; 0 selects 200.\n"
            "conf : float, default 0.99\n"
            "    Two-sided confidence level; 0 selects 0.99.\n"
            "\n"
            "Raises\n"
            "------\n"
            "ValueError\n"
            "    If construction fails. The exception message is ``m must be "
            "2, 4 or 8\n"
            "    and conf must lie in (0, 1)``.\n"
            "\n"
            "Examples\n"
            "--------\n"
            "Create with defaults:\n"
            "\n"
            ">>> from doppler.ber import BerMeter\n"
            ">>> obj = BerMeter()\n",
  .tp_methods = BerMeterObj_methods,
  .tp_getset  = BerMeter_getset,
  .tp_new     = BerMeterObj_new,
  .tp_init    = (initproc)BerMeterObj_init,
};
