/* jm:generated measure_ext_tonemeas.c */
/*
 * measure_ext_tonemeas.c — ToneMeasure type for the measure module.
 *
 * Included by measure_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in measure_ext_tonemeas_extra.c.
 * Do NOT compile this file directly — only measure_ext.c is compiled.
 */
/* ======================================================== */
/* ToneMeasureObject — wraps dp_tonemeas_state_t *       */
/* ======================================================== */

#include "doppler/tonemeas/tonemeas_core.h"

typedef struct
{
  PyObject_HEAD dp_tonemeas_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} ToneMeasureObject;

static void
ToneMeasureObj_dealloc (ToneMeasureObject *self)
{
  if (self->handle)
    dp_tonemeas_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
ToneMeasureObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  ToneMeasureObject *self = (ToneMeasureObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
ToneMeasureObj_init (ToneMeasureObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[] = { "n",          "fs",   "n_harmonics",
                                  "full_scale", "bits", "dynamic_range_db",
                                  "dc_guard",   NULL };
  PyObject          *n_obj    = NULL;
  unsigned long long n_raw    = 8192;
  double             fs       = 1.0;
  PyObject          *n_harmonics_obj  = NULL;
  unsigned long long n_harmonics_raw  = 8;
  double             full_scale       = 1.0;
  PyObject          *bits_obj         = NULL;
  unsigned long long bits_raw         = 0;
  double             dynamic_range_db = 0.0;
  PyObject          *dc_guard_obj     = NULL;
  unsigned long long dc_guard_raw     = 0;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "|OdOdOdO", kwlist, &n_obj, &fs, &n_harmonics_obj,
          &full_scale, &bits_obj, &dynamic_range_db, &dc_guard_obj))
    return -1;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t n = (size_t)n_raw;
  if (n_harmonics_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_harmonics_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      n_harmonics_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_harmonics_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_harmonics_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_harmonics: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t n_harmonics = (size_t)n_harmonics_raw;
  if (bits_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (bits_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      bits_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((bits_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || bits_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "bits: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t bits = (size_t)bits_raw;
  if (dc_guard_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (dc_guard_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      dc_guard_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((dc_guard_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || dc_guard_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "dc_guard: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t dc_guard = (size_t)dc_guard_raw;
  self->handle    = dp_tonemeas_create (n, fs, n_harmonics, full_scale, bits,
                                        dynamic_range_db, dc_guard);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "ToneMeasure: n must be at least 2 samples, fs above "
                       "0 (leave it at 1.0 to read frequencies in cycles a "
                       "sample), bits at most 64, and full_scale above 0 "
                       "unless bits sets it; fs and full_scale finite, and "
                       "the sizes small enough to fit in memory");
      return -1;
    }
  return 0;
}

static PyObject *
ToneMeasureObj_reset (ToneMeasureObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  dp_tonemeas_reset (self->handle);
  Py_RETURN_NONE;
}

static PyStructSequence_Field ToneMeasureObj_analyze_fields[] = {
  { "snr", "SNR = 10log10(P_fund / P_noise) (dB)." },
  { "sinad", "SINAD = 10log10(fund/(noise+harm)) (dB)." },
  { "thd", "THD = 10log10(P_harm / P_fund) (dBc)." },
  { "thd_pct", "THD = 100 sqrt(P_harm / P_fund) (%)." },
  { "thd_n", "THD+N = 10log10((noise+harm)/fund) = -SINAD." },
  { "sfdr_dbc", "SFDR: fundamental - worst spur (dBc)." },
  { "sfdr_dbfs", "SFDR: full scale - worst spur (dBFS)." },
  { "enob", "ENOB = (SINAD - 1.76)/6.02." },
  { "enob_fs", "Full-scale-corrected ENOB." },
  { "noise_floor_dbfs", "Mean per-bin noise power (dBFS)." },
  { "fund_freq", "Fundamental frequency (Hz)." },
  { "fund_dbfs", "Fundamental level (dBFS)." },
  { "worst_spur_freq", "Worst spur frequency (Hz)." },
  { "worst_spur_dbc", "Worst spur level vs the fundamental (dBc)." },
  { "worst_spur_is_harm", "1 if the worst spur is a harmonic, else 0." },
  { "rbw_hz", "Resolution bandwidth = enbw*fs/n (Hz)." },
  { "enbw_hz", "Equivalent noise bandwidth (Hz) (= rbw_hz)." },
  { "bin_hz", "FFT bin spacing = fs/nfft (Hz)." },
  { "lobe_bins", "Window main-lobe half-width L (bins)." },
  { "n_noise_bins", "Number of bins counted as noise." },
  { "proc_gain_db", "FFT processing gain = 10log10(nfft/2) (dB)." },
  { "amp_uncert_db", "Amplitude-read uncertainty bound (dB)." },
  { "floor_uncert_db", "Noise-floor standard error (dB)." },
  { NULL, NULL },
};
static PyStructSequence_Desc ToneMeasureObj_analyze_desc
    = { "doppler.measure.ToneMetrics",
        "Single-tone ADC/converter dynamic metrics (SNR, SINAD, THD, SFDR, "
        "ENOB) plus the analysis-grid accuracy fields.",
        ToneMeasureObj_analyze_fields, 23 };
static PyTypeObject *ToneMeasureObj_analyze_type = NULL;

static PyObject *
ToneMeasureObj_analyze (ToneMeasureObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  PyObject *in_obj = NULL;
  if (!PyArg_ParseTuple (args, "O", &in_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  size_t n_in = (size_t)PyArray_SIZE (in_arr);
  if (!ToneMeasureObj_analyze_type)
    {
      ToneMeasureObj_analyze_type
          = PyStructSequence_NewType (&ToneMeasureObj_analyze_desc);
      if (!ToneMeasureObj_analyze_type)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float   *_ng0 = (const float *)PyArray_DATA (in_arr);
  dp_tone_meas_t _r;
  void          *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _r = dp_tonemeas_analyze (_jm_h, _ng0, n_in);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  PyObject *_o = PyStructSequence_New (ToneMeasureObj_analyze_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.snr));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.sinad));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.thd));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.thd_pct));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.thd_n));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.sfdr_dbc));
  PyStructSequence_SET_ITEM (_o, 6, PyFloat_FromDouble (_r.sfdr_dbfs));
  PyStructSequence_SET_ITEM (_o, 7, PyFloat_FromDouble (_r.enob));
  PyStructSequence_SET_ITEM (_o, 8, PyFloat_FromDouble (_r.enob_fs));
  PyStructSequence_SET_ITEM (_o, 9, PyFloat_FromDouble (_r.noise_floor_dbfs));
  PyStructSequence_SET_ITEM (_o, 10, PyFloat_FromDouble (_r.fund_freq));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.fund_dbfs));
  PyStructSequence_SET_ITEM (_o, 12, PyFloat_FromDouble (_r.worst_spur_freq));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.worst_spur_dbc));
  PyStructSequence_SET_ITEM (_o, 14,
                             PyLong_FromLong ((long)_r.worst_spur_is_harm));
  PyStructSequence_SET_ITEM (_o, 15, PyFloat_FromDouble (_r.rbw_hz));
  PyStructSequence_SET_ITEM (_o, 16, PyFloat_FromDouble (_r.enbw_hz));
  PyStructSequence_SET_ITEM (_o, 17, PyFloat_FromDouble (_r.bin_hz));
  PyStructSequence_SET_ITEM (
      _o, 18, PyLong_FromUnsignedLongLong ((unsigned long long)_r.lobe_bins));
  PyStructSequence_SET_ITEM (
      _o, 19,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.n_noise_bins));
  PyStructSequence_SET_ITEM (_o, 20, PyFloat_FromDouble (_r.proc_gain_db));
  PyStructSequence_SET_ITEM (_o, 21, PyFloat_FromDouble (_r.amp_uncert_db));
  PyStructSequence_SET_ITEM (_o, 22, PyFloat_FromDouble (_r.floor_uncert_db));
  return _o;
}

static PyStructSequence_Field ToneMeasureObj_analyze_complex_fields[] = {
  { "snr", "SNR = 10log10(P_fund / P_noise) (dB)." },
  { "sinad", "SINAD = 10log10(fund/(noise+harm)) (dB)." },
  { "thd", "THD = 10log10(P_harm / P_fund) (dBc)." },
  { "thd_pct", "THD = 100 sqrt(P_harm / P_fund) (%)." },
  { "thd_n", "THD+N = 10log10((noise+harm)/fund) = -SINAD." },
  { "sfdr_dbc", "SFDR: fundamental - worst spur (dBc)." },
  { "sfdr_dbfs", "SFDR: full scale - worst spur (dBFS)." },
  { "enob", "ENOB = (SINAD - 1.76)/6.02." },
  { "enob_fs", "Full-scale-corrected ENOB." },
  { "noise_floor_dbfs", "Mean per-bin noise power (dBFS)." },
  { "fund_freq", "Fundamental frequency (Hz)." },
  { "fund_dbfs", "Fundamental level (dBFS)." },
  { "worst_spur_freq", "Worst spur frequency (Hz)." },
  { "worst_spur_dbc", "Worst spur level vs the fundamental (dBc)." },
  { "worst_spur_is_harm", "1 if the worst spur is a harmonic, else 0." },
  { "rbw_hz", "Resolution bandwidth = enbw*fs/n (Hz)." },
  { "enbw_hz", "Equivalent noise bandwidth (Hz) (= rbw_hz)." },
  { "bin_hz", "FFT bin spacing = fs/nfft (Hz)." },
  { "lobe_bins", "Window main-lobe half-width L (bins)." },
  { "n_noise_bins", "Number of bins counted as noise." },
  { "proc_gain_db", "FFT processing gain = 10log10(nfft/2) (dB)." },
  { "amp_uncert_db", "Amplitude-read uncertainty bound (dB)." },
  { "floor_uncert_db", "Noise-floor standard error (dB)." },
  { NULL, NULL },
};
static PyStructSequence_Desc ToneMeasureObj_analyze_complex_desc
    = { "doppler.measure.ToneMetrics",
        "Single-tone ADC/converter dynamic metrics (SNR, SINAD, THD, SFDR, "
        "ENOB) plus the analysis-grid accuracy fields.",
        ToneMeasureObj_analyze_complex_fields, 23 };
static PyTypeObject *ToneMeasureObj_analyze_complex_type = NULL;

static PyObject *
ToneMeasureObj_analyze_complex (ToneMeasureObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  PyObject *in_obj = NULL;
  if (!PyArg_ParseTuple (args, "O", &in_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  size_t n_in = (size_t)PyArray_SIZE (in_arr);
  if (!ToneMeasureObj_analyze_complex_type)
    {
      ToneMeasureObj_analyze_complex_type
          = PyStructSequence_NewType (&ToneMeasureObj_analyze_complex_desc);
      if (!ToneMeasureObj_analyze_complex_type)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float _Complex *_ng0 = (const float _Complex *)PyArray_DATA (in_arr);
  dp_tone_meas_t        _r;
  void                 *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _r = dp_tonemeas_analyze_complex (_jm_h, _ng0, n_in);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  PyObject *_o = PyStructSequence_New (ToneMeasureObj_analyze_complex_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.snr));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.sinad));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.thd));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.thd_pct));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.thd_n));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.sfdr_dbc));
  PyStructSequence_SET_ITEM (_o, 6, PyFloat_FromDouble (_r.sfdr_dbfs));
  PyStructSequence_SET_ITEM (_o, 7, PyFloat_FromDouble (_r.enob));
  PyStructSequence_SET_ITEM (_o, 8, PyFloat_FromDouble (_r.enob_fs));
  PyStructSequence_SET_ITEM (_o, 9, PyFloat_FromDouble (_r.noise_floor_dbfs));
  PyStructSequence_SET_ITEM (_o, 10, PyFloat_FromDouble (_r.fund_freq));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.fund_dbfs));
  PyStructSequence_SET_ITEM (_o, 12, PyFloat_FromDouble (_r.worst_spur_freq));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.worst_spur_dbc));
  PyStructSequence_SET_ITEM (_o, 14,
                             PyLong_FromLong ((long)_r.worst_spur_is_harm));
  PyStructSequence_SET_ITEM (_o, 15, PyFloat_FromDouble (_r.rbw_hz));
  PyStructSequence_SET_ITEM (_o, 16, PyFloat_FromDouble (_r.enbw_hz));
  PyStructSequence_SET_ITEM (_o, 17, PyFloat_FromDouble (_r.bin_hz));
  PyStructSequence_SET_ITEM (
      _o, 18, PyLong_FromUnsignedLongLong ((unsigned long long)_r.lobe_bins));
  PyStructSequence_SET_ITEM (
      _o, 19,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.n_noise_bins));
  PyStructSequence_SET_ITEM (_o, 20, PyFloat_FromDouble (_r.proc_gain_db));
  PyStructSequence_SET_ITEM (_o, 21, PyFloat_FromDouble (_r.amp_uncert_db));
  PyStructSequence_SET_ITEM (_o, 22, PyFloat_FromDouble (_r.floor_uncert_db));
  return _o;
}

static PyStructSequence_Field ToneMeasureObj_time_stats_fields[] = {
  { "rms", "Root-mean-square amplitude (DC included)." },
  { "peak", "Peak deviation, max|x - DC|." },
  { "crest_db", "Crest factor, 20log10(peak_ac / rms_ac) (dB)." },
  { "papr_db", "Peak-to-average power ratio (= crest) (dB)." },
  { "dc_offset", "DC offset, mean(x)." },
  { "fs_util_pct", "Full-scale use, 100*max|x|/full_scale (%)." },
  { NULL, NULL },
};
static PyStructSequence_Desc ToneMeasureObj_time_stats_desc
    = { "doppler.measure.TimeStats",
        "AC-coupled time-domain capture statistics (crest factor / PAPR).",
        ToneMeasureObj_time_stats_fields, 6 };
static PyTypeObject *ToneMeasureObj_time_stats_type = NULL;

static PyObject *
ToneMeasureObj_time_stats (ToneMeasureObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  PyObject *in_obj = NULL;
  if (!PyArg_ParseTuple (args, "O", &in_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  size_t n_in = (size_t)PyArray_SIZE (in_arr);
  if (!ToneMeasureObj_time_stats_type)
    {
      ToneMeasureObj_time_stats_type
          = PyStructSequence_NewType (&ToneMeasureObj_time_stats_desc);
      if (!ToneMeasureObj_time_stats_type)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  dp_time_stats_t _r = dp_tonemeas_time_stats (
      self->handle, (const float *)PyArray_DATA (in_arr), n_in);
  Py_DECREF (in_arr);
  PyObject *_o = PyStructSequence_New (ToneMeasureObj_time_stats_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.rms));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.peak));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.crest_db));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.papr_db));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.dc_offset));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.fs_util_pct));
  return _o;
}

static PyObject *
ToneMeasureObj_spectrum_dbfs_max_out (ToneMeasureObject *self,
                                      PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_tonemeas_spectrum_dbfs_max_out (self->handle));
}

static PyObject *
ToneMeasureObj_spectrum_dbfs (ToneMeasureObject *self, PyObject *args,
                              PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_FLOAT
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
          = jm_array_arg (out_obj, NPY_FLOAT,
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
          PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
          return NULL;
        }
      size_t _omax    = dp_tonemeas_spectrum_dbfs_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
          return NULL;
        }
      size_t n_out = dp_tonemeas_spectrum_dbfs (
          self->handle, x, x_len, (float *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "ToneMeasure.spectrum_dbfs: wrote %zu elements into a "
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
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_tonemeas_spectrum_dbfs_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "ToneMeasure.spectrum_dbfs: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_FLOAT);
  if (!arr0)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  float *_d0 = (float *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  size_t n_out = dp_tonemeas_spectrum_dbfs (self->handle, x, x_len, _d0, _cap);
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "ToneMeasure.spectrum_dbfs: wrote %zu elements into a buffer of %zu",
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
ToneMeasure_getprop_n (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->n);
}
static PyObject *
ToneMeasure_getprop_nfft (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->nfft);
}
static PyObject *
ToneMeasure_getprop_fs (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->fs);
}
static PyObject *
ToneMeasure_getprop_enbw (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->enbw);
}
static PyObject *
ToneMeasure_getprop_lobe_bins (ToneMeasureObject *self,
                               void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->lobe_bins);
}
static PyObject *
ToneMeasure_getprop_spur_guard_bins (ToneMeasureObject *self,
                                     void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->spur_guard_bins);
}
static PyObject *
ToneMeasure_getprop_beta (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->beta);
}
static PyObject *
ToneMeasure_getprop_rbw (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      (self->handle->enbw * self->handle->fs / (double)self->handle->n));
}
static PyObject *
ToneMeasure_getprop_bin_hz (ToneMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->fs / (double)self->handle->nfft));
}
static PyObject *
ToneMeasure_getprop_proc_gain_db (ToneMeasureObject *self,
                                  void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "ToneMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      (10.0 * log10 ((double)self->handle->nfft / 2.0)));
}

static PyGetSetDef ToneMeasure_getset[] = {
  { "n", (getter)ToneMeasure_getprop_n, NULL,
    "Capture / frame length, samples.\n", NULL },
  { "nfft", (getter)ToneMeasure_getprop_nfft, NULL,
    "Zero-padded transform length, bins.\n", NULL },
  { "fs", (getter)ToneMeasure_getprop_fs, NULL, "Sample rate, Hz.\n", NULL },
  { "enbw", (getter)ToneMeasure_getprop_enbw, NULL,
    "Window equivalent noise bandwidth, bins.\n", NULL },
  { "lobe_bins", (getter)ToneMeasure_getprop_lobe_bins, NULL,
    "Window main-lobe half-width L, bins.\n", NULL },
  { "spur_guard_bins", (getter)ToneMeasure_getprop_spur_guard_bins, NULL,
    "Fundamental keep-out half-width for the worst-spur search, bins (>= "
    "L).\n",
    NULL },
  { "beta", (getter)ToneMeasure_getprop_beta, NULL,
    "Kaiser shape auto-selected at create() from the dynamic-range target.\n",
    NULL },
  { "rbw", (getter)ToneMeasure_getprop_rbw, NULL, "Rbw.\n", NULL },
  { "bin_hz", (getter)ToneMeasure_getprop_bin_hz, NULL,
    "FFT bin spacing, fs/nfft (Hz).\n", NULL },
  { "proc_gain_db", (getter)ToneMeasure_getprop_proc_gain_db, NULL,
    "FFT processing gain, 10*log10(nfft/2) (dB).\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
ToneMeasureObj_destroy (ToneMeasureObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_tonemeas_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
ToneMeasureObj_enter (ToneMeasureObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
ToneMeasureObj_exit (ToneMeasureObject *self, PyObject *args)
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
      dp_tonemeas_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef ToneMeasureObj_methods[] = {
  { "reset", (PyCFunction)ToneMeasureObj_reset, METH_NOARGS,
    "Reset the analyser (a no-op: it holds no state between calls).\n"
    "\n"
    "Every analyze() / analyze_complex() / time_stats() / spectrum_dbfs()\n"
    "call re-windows and re-transforms its own capture from scratch, so\n"
    "there is nothing carried between calls to clear. The method exists only\n"
    "so ToneMeasure honours the same reset() contract as every other doppler\n"
    "object, letting a generic pipeline reset each stage uniformly.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import ToneMeasure\n"
    ">>> m = ToneMeasure(n=4096, fs=1.0)\n"
    ">>> m.reset()            # stateless: provided only for API uniformity\n"
    ">>> m.reset() is None    # returns nothing; safe to call anytime\n"
    "True\n" },

  { "analyze", (PyCFunction)ToneMeasureObj_analyze, METH_VARARGS,
    "analyze(x) -> ToneMetrics record (snr, sinad, thd, thd_pct, thd_n, "
    "sfdr_dbc, sfdr_dbfs, enob, enob_fs, noise_floor_dbfs, fund_freq, "
    "fund_dbfs, worst_spur_freq, worst_spur_dbc, worst_spur_is_harm, rbw_hz, "
    "enbw_hz, bin_hz, lobe_bins, n_noise_bins, proc_gain_db, amp_uncert_db, "
    "floor_uncert_db)\n"
    "\n"
    "Analyze a real time-domain capture; returns a ToneMetrics result.\n"
    "\n"
    "The capture is cut into floor(n_in / n) non-overlapping frames of n\n"
    "samples (a trailing partial frame is ignored); their windowed power\n"
    "spectra are averaged and folded one-sided over `[0, fs/2]`. 0 dBFS is a\n"
    "sine of peak amplitude full_scale. The fundamental is the strongest bin\n"
    "outside the DC guard; frequencies are in Hz.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    Real time-domain capture, n_in samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "ToneMetrics\n"
    "    The metric record (by value). All fields are zero when n_in holds\n"
    "    no full frame of n samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import ToneMeasure\n"
    ">>> import numpy as np\n"
    ">>> n, t = 4096, np.arange(4096)\n"
    ">>> # full-scale tone at 300 cycles + a 2nd harmonic 40 dB down\n"
    ">>> x = (np.cos(2*np.pi*300*t/n)\n"
    "...      + 0.01*np.cos(2*np.pi*600*t/n)).astype(np.float32)\n"
    ">>> r = ToneMeasure(n=n, fs=1.0).analyze(x)\n"
    ">>> type(r).__name__\n"
    "'ToneMetrics'\n"
    ">>> abs(r.fund_dbfs) < 0.1, round(r.thd, 1)  # 0 dBFS tone, THD -40\n"
    "(True, -40.0)\n" },
  { "analyze_complex", (PyCFunction)ToneMeasureObj_analyze_complex,
    METH_VARARGS,
    "analyze_complex(x) -> ToneMetrics record (snr, sinad, thd, thd_pct, "
    "thd_n, sfdr_dbc, sfdr_dbfs, enob, enob_fs, noise_floor_dbfs, fund_freq, "
    "fund_dbfs, worst_spur_freq, worst_spur_dbc, worst_spur_is_harm, rbw_hz, "
    "enbw_hz, bin_hz, lobe_bins, n_noise_bins, proc_gain_db, amp_uncert_db, "
    "floor_uncert_db)\n"
    "\n"
    "Analyze a complex baseband capture (two-sided spectrum).\n"
    "\n"
    "As dp_tonemeas_analyze(), but over the DC-centred two-sided band\n"
    "`[-fs/2, fs/2)`: harmonics wrap rather than reflect, frequencies may be\n"
    "negative, and 0 dBFS is a complex exponential of amplitude full_scale.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    Complex baseband capture, n_in samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "ToneMetrics\n"
    "    The metric record (by value). All fields are zero when n_in holds\n"
    "    no full frame of n samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import ToneMeasure\n"
    ">>> import numpy as np\n"
    ">>> i = np.arange(4096)\n"
    ">>> x = np.exp(2j*np.pi*137*i/4096).astype(np.complex64)\n"
    ">>> r = ToneMeasure(n=4096, fs=1.0).analyze_complex(x)\n"
    ">>> round(r.fund_freq, 4), abs(r.fund_dbfs) < 0.2\n"
    "(0.0334, True)\n" },
  { "time_stats", (PyCFunction)ToneMeasureObj_time_stats, METH_VARARGS,
    "time_stats(x) -> TimeStats record (rms, peak, crest_db, papr_db, "
    "dc_offset, fs_util_pct)\n"
    "\n"
    "Time-domain stats: RMS, peak, crest/PAPR, DC offset, FS utilisation.\n"
    "\n"
    "Uses every sample of x (no framing). `rms` includes DC; `peak` and the\n"
    "crest factor are AC-coupled (the mean is removed first), and `papr_db`\n"
    "equals `crest_db`. `fs_util_pct` is the largest |x| as a percentage of\n"
    "the 0-dBFS amplitude. Crest is 0 dB for a constant or empty capture.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    Real capture, n_in samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "TimeStats\n"
    "    The statistics record (by value).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import ToneMeasure\n"
    ">>> import numpy as np\n"
    ">>> t = np.arange(4096)\n"
    ">>> x = (0.8*np.cos(2*np.pi*50*t/4096)).astype(np.float32)\n"
    ">>> ts = ToneMeasure(n=4096, fs=1.0).time_stats(x)\n"
    ">>> round(ts.crest_db, 2), round(ts.fs_util_pct, 0)  # crest ~3.01 dB\n"
    "(3.01, 80.0)\n" },
  { "spectrum_dbfs", (PyCFunction)(void *)ToneMeasureObj_spectrum_dbfs,
    METH_VARARGS | METH_KEYWORDS,
    "spectrum_dbfs(x, out) -> ndarray\n"
    "\n"
    "DC-centred dBFS magnitude spectrum of a capture (length nfft, for "
    "plots).\n"
    "\n"
    "The windowed, zero-padded magnitude spectrum behind the metrics, laid\n"
    "out DC-centred (fftshifted) and normalised to dBFS so it drops straight\n"
    "under an analyzer trace. Use it to eyeball where the fundamental,\n"
    "harmonics and spurs that analyze() quantifies actually sit.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float32]\n"
    "    Real time-domain capture (length x_len).\n"
    "out : npt.NDArray[np.float32] | None\n"
    "    Destination buffer (length >= max_out).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Number of values written, `min(nfft, max_out)`, or 0 when x_len\n"
    "    holds no full frame of n samples; from Python, the DC-centred dBFS\n"
    "    magnitude spectrum, one value per FFT bin.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import ToneMeasure\n"
    ">>> import numpy as np\n"
    ">>> t = np.arange(4096)\n"
    ">>> x = np.cos(2*np.pi*300*t/4096).astype(np.float32)  # full-scale\n"
    ">>> s = ToneMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS\n"
    ">>> s.shape                     # zero-padded to next power of two\n"
    "(8192,)\n"
    ">>> round(float(s.max()), 1)   # two real images, ~6 dB each\n"
    "-6.0\n" },
  { "spectrum_dbfs_max_out", (PyCFunction)ToneMeasureObj_spectrum_dbfs_max_out,
    METH_NOARGS,
    "spectrum_dbfs_max_out() -> int\n"
    "\n"
    "Capacity of the dp_tonemeas_spectrum_dbfs() output buffer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    nfft, the zero-padded transform length (bins).\n" },
  { "destroy", (PyCFunction)ToneMeasureObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)ToneMeasureObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a ToneMeasure be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "ToneMeasure\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)ToneMeasureObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the ToneMeasure.\n"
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

static PyTypeObject ToneMeasureObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.measure.ToneMeasure",
  .tp_basicsize                           = sizeof (ToneMeasureObject),
  .tp_dealloc                             = (destructor)ToneMeasureObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a ToneMeasure analyser (auto Kaiser window).\n"
    "\n"
    "The window is always Kaiser; its shape is chosen automatically so the\n"
    "sidelobes sit below the requested dynamic range (see\n"
    "dp_measure_resolve_dr()), keeping the resolution bandwidth as fine as n\n"
    "allows. The realised RBW is reported back in every result\n"
    "(::dp_tone_meas_t::rbw_hz).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, default 8192\n"
    "    Capture/frame length (>= 2).\n"
    "fs : float, default 1.0\n"
    "    Sample rate (Hz, > 0).\n"
    "n_harmonics : int, default 8\n"
    "    Harmonics to track (k = 2..n_harmonics). Its n_harmonics + 1 bin "
    "slots\n"
    "    are allocated here, so a count whose slots do not fit in memory is\n"
    "    refused here, not at analysis.\n"
    "full_scale : float, default 1.0\n"
    "    Amplitude that equals 0 dBFS (> 0). Ignored if bits > 0.\n"
    "bits : int, default 0\n"
    "    ADC depth: bits>0 sets the 0-dBFS reference to 2^(bits-1) and, "
    "unless\n"
    "    overridden, the dynamic-range target (6.02*bits + 1.76 + headroom).\n"
    "dynamic_range_db : float, default 0.0\n"
    "    Explicit sidelobe/dynamic-range target (dB); used when > 0, else\n"
    "    derived from bits (or a deep default when both are 0).\n"
    "dc_guard : int, default 0\n"
    "    Extra bins excluded beyond L around DC.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``ToneMeasure: n "
    "must\n"
    "    be at least 2 samples, fs above 0 (leave it at 1.0 to read "
    "frequencies\n"
    "    in cycles a sample), bits at most 64, and full_scale above 0 unless\n"
    "    bits sets it; fs and full_scale finite, and the sizes small enough "
    "to\n"
    "    fit in memory``.\n"
    "\n"
    "Notes\n"
    "-----\n"
    "Caller must dp_tonemeas_destroy() when done.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.measure import ToneMeasure\n"
    ">>> obj = ToneMeasure()\n",
  .tp_methods = ToneMeasureObj_methods,
  .tp_getset  = ToneMeasure_getset,
  .tp_new     = ToneMeasureObj_new,
  .tp_init    = (initproc)ToneMeasureObj_init,
};
