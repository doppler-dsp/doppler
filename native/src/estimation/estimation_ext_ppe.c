/* jm:generated estimation_ext_ppe.c */
/*
 * estimation_ext_ppe.c — PolynomialPhaseEstimator type for the estimation
 * module.
 *
 * Included by estimation_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in estimation_ext_ppe_extra.c.
 * Do NOT compile this file directly — only estimation_ext.c is compiled.
 */
/* ======================================================== */
/* PolynomialPhaseEstimatorObject — wraps dp_ppe_state_t *       */
/* ======================================================== */

#include "doppler/ppe/ppe_core.h"

typedef struct
{
  PyObject_HEAD dp_ppe_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} PolynomialPhaseEstimatorObject;

static void
PolynomialPhaseEstimatorObj_dealloc (PolynomialPhaseEstimatorObject *self)
{
  if (self->handle)
    dp_ppe_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
PolynomialPhaseEstimatorObj_new (PyTypeObject *type, PyObject *args,
                                 PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  PolynomialPhaseEstimatorObject *self
      = (PolynomialPhaseEstimatorObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
PolynomialPhaseEstimatorObj_init (PolynomialPhaseEstimatorObject *self,
                                  PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]    = { "max_len", "max_rate", NULL };
  PyObject          *max_len_obj = NULL;
  unsigned long long max_len_raw = 4096;
  double             max_rate    = 0.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|Od", kwlist, &max_len_obj,
                                    &max_rate))
    return -1;
  if (max_len_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (max_len_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      max_len_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((max_len_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || max_len_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "max_len: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t max_len = (size_t)max_len_raw;
  self->handle   = dp_ppe_create (max_len, max_rate);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "PolynomialPhaseEstimator: max_len must be at least 4 "
                       "samples and small enough to fit in memory, and "
                       "max_rate at least 0 (0 searches the frequency alone)");
      return -1;
    }
  return 0;
}

static PyObject *
PolynomialPhaseEstimatorObj_reset (PolynomialPhaseEstimatorObject *self,
                                   PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  dp_ppe_reset (self->handle);
  Py_RETURN_NONE;
}

static PyStructSequence_Field PolynomialPhaseEstimatorObj_estimate_fields[] = {
  { "freq_norm", "frequency, cycles/sample, in [-0.5, 0.5)." },
  { "rate_norm", "chirp rate, cycles/sample^2." },
  { "snr_db", "winning-row peak-to-mean (rough confidence). Compare it with "
              "the estimator's noise threshold to tell a tone from noise." },
  { NULL, NULL },
};
static PyStructSequence_Desc PolynomialPhaseEstimatorObj_estimate_desc
    = { "doppler.estimation.PolynomialPhaseEstimate",
        "Polynomial-phase estimate: carrier frequency, chirp rate, and a "
        "rough SNR confidence.",
        PolynomialPhaseEstimatorObj_estimate_fields, 3 };
static PyTypeObject *PolynomialPhaseEstimatorObj_estimate_type = NULL;

static PyObject *
PolynomialPhaseEstimatorObj_estimate (PolynomialPhaseEstimatorObject *self,
                                      PyObject                       *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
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
  if (!PolynomialPhaseEstimatorObj_estimate_type)
    {
      PolynomialPhaseEstimatorObj_estimate_type = PyStructSequence_NewType (
          &PolynomialPhaseEstimatorObj_estimate_desc);
      if (!PolynomialPhaseEstimatorObj_estimate_type)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float _Complex *_ng0 = (const float _Complex *)PyArray_DATA (in_arr);
  dp_ppe_result_t       _r;
  void                 *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _r = dp_ppe_estimate (_jm_h, _ng0, n_in);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  PyObject *_o
      = PyStructSequence_New (PolynomialPhaseEstimatorObj_estimate_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.freq_norm));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.rate_norm));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.snr_db));
  return _o;
}

static PyObject *
PolynomialPhaseEstimatorObj_spectrum_max_out (
    PolynomialPhaseEstimatorObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_ppe_spectrum_max_out (self->handle));
}

static PyObject *
PolynomialPhaseEstimatorObj_spectrum (PolynomialPhaseEstimatorObject *self,
                                      PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "rate_norm", "out", NULL };
  PyObject    *x_obj     = NULL;
  double       rate_norm = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|dO", _kwlist, &x_obj,
                                    &rate_norm, &out_obj))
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PolynomialPhaseEstimator is destroyed");
          return NULL;
        }
      size_t _omax    = dp_ppe_spectrum_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PolynomialPhaseEstimator is destroyed");
          return NULL;
        }
      size_t n_out = dp_ppe_spectrum (self->handle, x, x_len, rate_norm,
                                      (float *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "PolynomialPhaseEstimator.spectrum: wrote %zu "
                        "elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_ppe_spectrum_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "PolynomialPhaseEstimator.spectrum: output of %zu "
                    "elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_ppe_spectrum (self->handle, x, x_len, rate_norm, _d0, _cap);
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "PolynomialPhaseEstimator.spectrum: wrote %zu elements "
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
PolynomialPhaseEstimatorObj_noise_threshold_db (
    PolynomialPhaseEstimatorObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "n", "pfa", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0ULL;
  double             pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od", _kwlist, &n_obj, &pfa))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n = (size_t)n_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  double y = dp_ppe_noise_threshold_db (self->handle, n, pfa);
  return PyFloat_FromDouble (y);
}

static PyStructSequence_Field PolynomialPhaseEstimatorObj_performance_fields[]
    = {
        { "p_wrong",
          "the most often noise reads higher somewhere else, so that the "
          "frequency returned is wrong: a probability, at most 1." },
        { "p_miss", "the most often the right peak's `snr_db` is under the "
                    "threshold, a probability; for 16 samples or more." },
        { "freq_sd",
          "standard deviation of `freq_norm` when the peak is right, "
          "cycles/sample, for a steady tone and no rate search. Too small "
          "with either: see dp_ppe_performance()." },
        { "threshold_db",
          "the `snr_db` noise alone passes with the probability asked for." },
        { "chirp_loss_db", "what a chirp the search does not cover takes off "
                           "the peak, dB; 0 with a rate search." },
        { "rho", "the whole segment's SNR, linear: its length times one "
                 "sample's, less the chirp loss." },
        { NULL, NULL },
      };
static PyStructSequence_Desc PolynomialPhaseEstimatorObj_performance_desc
    = { "doppler.estimation.PolynomialPhasePerformance",
        "What one estimate can be expected to do: how often it is wrong or "
        "refused, and how close it is when right.",
        PolynomialPhaseEstimatorObj_performance_fields, 6 };
static PyTypeObject *PolynomialPhaseEstimatorObj_performance_type = NULL;

static PyObject *
PolynomialPhaseEstimatorObj_performance (PolynomialPhaseEstimatorObject *self,
                                         PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "n", "snr_db", "rate_norm", "pfa", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0ULL;
  double             snr_db    = 0.0;
  double             rate_norm = 0.0;
  double             pfa       = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Oddd", _kwlist, &n_obj,
                                    &snr_db, &rate_norm, &pfa))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n = (size_t)n_raw;
  if (!PolynomialPhaseEstimatorObj_performance_type)
    {
      PolynomialPhaseEstimatorObj_performance_type = PyStructSequence_NewType (
          &PolynomialPhaseEstimatorObj_performance_desc);
      if (!PolynomialPhaseEstimatorObj_performance_type)
        {
          return NULL;
        }
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  dp_ppe_performance_t _r
      = dp_ppe_performance (self->handle, n, snr_db, rate_norm, pfa);
  PyObject *_o
      = PyStructSequence_New (PolynomialPhaseEstimatorObj_performance_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_wrong));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.p_miss));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.freq_sd));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.threshold_db));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.chirp_loss_db));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.rho));
  return _o;
}

static PyObject *
PolynomialPhaseEstimatorObj_set_threads (PolynomialPhaseEstimatorObject *self,
                                         PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "n", NULL };
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  int _rc = dp_ppe_set_threads (self->handle, n);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_threads failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
PolynomialPhaseEstimator_getprop_threads (PolynomialPhaseEstimatorObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_ppe_get_threads (self->handle));
}
static PyObject *
PolynomialPhaseEstimator_getprop_max_len (PolynomialPhaseEstimatorObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->max_len);
}
static PyObject *
PolynomialPhaseEstimator_getprop_nfft (PolynomialPhaseEstimatorObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->nfft);
}
static PyObject *
PolynomialPhaseEstimator_getprop_max_rate (
    PolynomialPhaseEstimatorObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->max_rate);
}
static PyObject *
PolynomialPhaseEstimator_getprop_n_rate (PolynomialPhaseEstimatorObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PolynomialPhaseEstimator is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->n_rate);
}

static PyGetSetDef PolynomialPhaseEstimator_getset[] = {
  { "threads", (getter)PolynomialPhaseEstimator_getprop_threads, NULL,
    "Threads the search over the chirp rates is split across, the caller "
    "included: what dp_ppe_set_threads() asked for, at most one for every "
    "eight rates.\n",
    NULL },
  { "max_len", (getter)PolynomialPhaseEstimator_getprop_max_len, NULL,
    "max input length (sizes the plan/scratch).\n", NULL },
  { "nfft", (getter)PolynomialPhaseEstimator_getprop_nfft, NULL,
    "zero-padded transform length: 4 * next_pow_two (max_len). The 4x is "
    "deliberate -- a finer frequency grid before the parabolic peak "
    "refinement, which matters because the input is often short (preamble "
    "partials, symbol streams). It also sizes `buf`, `spec` and `mag`, so the "
    "footprint is 4x what a bare next-pow2 would suggest.\n",
    NULL },
  { "max_rate", (getter)PolynomialPhaseEstimator_getprop_max_rate, NULL,
    "chirp-rate search half-span (cycles/sample^2).\n", NULL },
  { "n_rate", (getter)PolynomialPhaseEstimator_getprop_n_rate, NULL,
    "number of chirp-rate hypotheses (1 if max_rate=0).\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
PolynomialPhaseEstimatorObj_destroy (PolynomialPhaseEstimatorObject *self,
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
      dp_ppe_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
PolynomialPhaseEstimatorObj_enter (PolynomialPhaseEstimatorObject *self,
                                   PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
PolynomialPhaseEstimatorObj_exit (PolynomialPhaseEstimatorObject *self,
                                  PyObject                       *args)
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
      dp_ppe_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef PolynomialPhaseEstimatorObj_methods[] = {
  { "reset", (PyCFunction)PolynomialPhaseEstimatorObj_reset, METH_NOARGS,
    "Do nothing — the estimator keeps no running state between calls.\n"
    "\n"
    "A feedforward analyzer computes each estimate purely from the segment\n"
    "it is handed, so there is nothing to clear. The method exists only to\n"
    "satisfy the common object protocol; calling it is always safe and has\n"
    "no effect.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> p = PolynomialPhaseEstimator(max_len=512, max_rate=0.0)\n"
    ">>> p.reset()   # no-op: an estimate depends only on the next\n"
    ">>> #           segment\n" },

  { "estimate", (PyCFunction)PolynomialPhaseEstimatorObj_estimate,
    METH_VARARGS,
    "estimate(x) -> PolynomialPhaseEstimate record (freq_norm, rate_norm, "
    "snr_db)\n"
    "\n"
    "Estimate (freq, chirp-rate) of a complex sequence by dechirp and FFT "
    "peak search over the chirp-rate hypotheses.\n"
    "\n"
    "Runs the full 2-D matched-filter search in one shot: for each\n"
    "chirp-rate hypothesis the segment is dechirped and FFT-ed, and the peak\n"
    "of the resulting surface — refined sub-bin by parabolic interpolation\n"
    "on both axes — gives the estimate. With max_rate = 0 the rate axis\n"
    "collapses to a single FFT (pure Doppler) and the returned rate is\n"
    "forced to exactly 0.\n"
    "\n"
    "A search of more than eight rates is made in two passes. Every rate is\n"
    "first transformed at a little over twice the segment's length. They are\n"
    "transformed again at `nfft` from the highest first peak down, until one\n"
    "is more than 0.25 dB under the highest second peak so far, and so are\n"
    "the neighbours of the best. The estimate is read from the second pass\n"
    "alone. It can differ from that of a search of every rate at `nfft` only\n"
    "where the best rate read more than 0.25 dB low in the first pass. The\n"
    "0.25 dB is measured: a bound would be 3 dB, and on noise would\n"
    "transform nearly every rate again. `validate_ppe_screen` makes both\n"
    "searches. On noise, with and without a tone over the whole segment,\n"
    "none of 6,000 estimates differed at the sizes AsyncDsssReceiver's\n"
    "hand-over searches, and one of 1,500,000 at 512 samples. With a tone\n"
    "there for only a half to a twelfth of the segment it was none of 2,000\n"
    "and three of 500,000. One that does differ has a peak lower than the\n"
    "best by less than what the best read low by, less 0.25 dB. The first\n"
    "pass can be split across threads: dp_ppe_set_threads(). On a segment\n"
    "much shorter than max_len the rates are nearly level and most are\n"
    "transformed twice, so it gains nothing: build the estimator for the\n"
    "length it is given.\n"
    "\n"
    "Feed a segment whose modulation has already been stripped (data-aided\n"
    "by the known symbols, or non-data-aided by the M-th-power trick —\n"
    "remembering that raising to the M-th power scales both returned values\n"
    "by M). The result carries freq_norm (cycles/sample), rate_norm\n"
    "(cycles/sample^2), and snr_db (a rough peak-to-mean confidence).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    Complex segment (modulation already stripped by the caller).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "PolynomialPhaseEstimate\n"
    "    The estimate; all fields are zeroed if n_in is out of range.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> m = np.arange(512)\n"
    ">>> f, r = 0.05, 1e-5               # true Doppler + chirp rate\n"
    ">>> x = np.exp(2j*np.pi*(f*m + 0.5*r*m*m)).astype(np.complex64)\n"
    ">>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)\n"
    ">>> e = p.estimate(x)                        # one-shot coherent search\n"
    ">>> round(e.freq_norm, 4), round(e.rate_norm, 7)\n"
    "(0.0501, 1e-05)\n" },
  { "spectrum", (PyCFunction)(void *)PolynomialPhaseEstimatorObj_spectrum,
    METH_VARARGS | METH_KEYWORDS,
    "spectrum(x, rate_norm, out) -> ndarray\n"
    "\n"
    "The spectrum an estimate reads its peak from, to look at or draw.\n"
    "\n"
    "One row of dp_ppe_estimate()'s search: the segment with the chirp\n"
    "rate_norm taken out, in the same window and the same transform. In dB\n"
    "over the row's own mean, so at the estimate's `rate_norm` the peak\n"
    "stands `snr_db` high, to within the interpolation between two points,\n"
    "and the noise threshold draws straight onto it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    The segment, as given to dp_ppe_estimate().\n"
    "rate_norm : float, default 0.0\n"
    "    Chirp rate to take out, cycles/sample^2.\n"
    "out : npt.NDArray[np.float32] | None\n"
    "    `nfft` points: point `k` is at `k / nfft - 0.5` cycles/sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    `nfft`, or 0 with nothing written for a length out of range, a rate\n"
    "    that is not finite, or too little room.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> x = np.exp(2j * np.pi * 0.125 * "
    "np.arange(512)).astype(np.complex64)\n"
    ">>> p = PolynomialPhaseEstimator(max_len=512)\n"
    ">>> db = p.spectrum(x)\n"
    ">>> k = int(np.argmax(db))\n"
    ">>> k / p.nfft - 0.5                                   # cycles a "
    "sample\n"
    "0.125\n"
    ">>> bool(abs(db[k] - p.estimate(x).snr_db) < 0.1)\n"
    "True\n" },
  { "spectrum_max_out",
    (PyCFunction)PolynomialPhaseEstimatorObj_spectrum_max_out, METH_NOARGS,
    "spectrum_max_out() -> int\n"
    "\n"
    "Points dp_ppe_spectrum() writes: `nfft`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `nfft`.\n" },
  { "noise_threshold_db",
    (PyCFunction)(void *)PolynomialPhaseEstimatorObj_noise_threshold_db,
    METH_VARARGS | METH_KEYWORDS,
    "noise_threshold_db(n, pfa) -> float\n"
    "\n"
    "The snr_db that noise alone passes with probability pfa.\n"
    "\n"
    "Compare an estimate's snr_db with this to ask whether there was a tone\n"
    "at all: on noise it is passed with probability about pfa. It grows with\n"
    "the length and with the chirp-rate span, because both give noise more\n"
    "places to peak, so ask for it at the length you estimate over.\n"
    "\n"
    "How close it is was measured at a pfa of 1e-3 with no rate search\n"
    "(docs/design/ppe.md, section 6). On Gaussian noise, at 3,352 and 4,692\n"
    "samples, the rate is within 10% of pfa. On squared Gaussian noise, what\n"
    "a BPSK caller's squaring leaves, it is under pfa there. A short segment\n"
    "passes more often than pfa on Gaussian noise, at 512 samples already:\n"
    "snr_db is taken against the mean of the segment's own spectrum, and a\n"
    "short one's mean varies. With a rate search the threshold counts the\n"
    "rates too, and its accuracy is not certified.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Samples in the segment, in `[4, max_len]`.\n"
    "pfa : float\n"
    "    The probability, in (0, 1), and as low as dp_ppe_noise_design()\n"
    "    asks.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The threshold in dB, or NaN for an argument out of range.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)\n"
    ">>> thr = p.noise_threshold_db(4096, 1e-3)\n"
    ">>> round(thr, 2)\n"
    "14.51\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> w = rng.standard_normal((4096, 2)) @ np.array([1, 1j])\n"
    ">>> bool(p.estimate(w.astype(np.complex64)).snr_db > thr)   # noise\n"
    "False\n"
    ">>> tone = np.exp(2j * np.pi * 0.1 * np.arange(4096))\n"
    ">>> x = (w + 0.2 * tone).astype(np.complex64)               # -17 dB\n"
    ">>> bool(p.estimate(x).snr_db > thr)\n"
    "True\n" },
  { "performance",
    (PyCFunction)(void *)PolynomialPhaseEstimatorObj_performance,
    METH_VARARGS | METH_KEYWORDS,
    "performance(n, snr_db, rate_norm, pfa) -> PolynomialPhasePerformance "
    "record (p_wrong, p_miss, freq_sd, threshold_db, chirp_loss_db, rho)\n"
    "\n"
    "How often an estimate over n samples is right, and how close: the\n"
    "question to ask when choosing a length.\n"
    "\n"
    "For a tone in Gaussian noise. An estimate fails in two ways. Noise can\n"
    "read higher at some other frequency, and then the frequency returned is\n"
    "wrong (`p_wrong`). Or the right peak can sit under the threshold that\n"
    "keeps noise out, and a caller who checks it refuses a good estimate\n"
    "(`p_miss`). Both are bounds: a checked estimate is lost with a\n"
    "probability of at most their sum, and `p_wrong` is well above the real\n"
    "rate where it is large. `p_miss` is one from 16 samples up: under that\n"
    "a peak can be missed a little more often than it says. When the peak is\n"
    "right, `freq_sd` is how far off it is, for a steady tone and no rate\n"
    "search.\n"
    "\n"
    "With a chirp or a rate search `freq_sd` is too small. By how much, as\n"
    "test_ppe_core.c measures it at -11 dB a sample:\n"
    "\n"
    "- A chirp nobody searches: 1.5 times at 1 dB of `chirp_loss_db` and 4.6\n"
    "  times at 3 dB. The frequency found is the one mid-segment, so the\n"
    "  drift from there to either end comes on top.\n"
    "- A rate search, 512 samples: `freq_norm` is the first sample's\n"
    "  frequency, and the error of the rate is in it: 4.6 times.\n"
    "  Mid-segment, `freq_norm + rate_norm * (n - 1) / 2`, it is 1.3 times.\n"
    "\n"
    "A tone whose frequency changes loses part of its peak when the\n"
    "estimator does not search chirp rates. `chirp_loss_db` is that loss,\n"
    "and the other numbers include it. With a search it is 0, and the rates\n"
    "searched are counted as more places for noise to peak.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Samples in the segment, in `[4, max_len]`.\n"
    "snr_db : float\n"
    "    One sample's signal power over its noise power, dB: the input's,\n"
    "    not the `snr_db` an estimate returns.\n"
    "rate_norm : float\n"
    "    The tone's own chirp rate, cycles/sample^2; 0 for a steady tone.\n"
    "    With a rate search it must lie inside `max_rate`.\n"
    "pfa : float\n"
    "    The false-alarm probability the threshold is set for, as\n"
    "    dp_ppe_noise_threshold_db() takes it.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "PolynomialPhasePerformance\n"
    "    The expectation; every field NaN for an argument out of range.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)\n"
    ">>> for n in (1024, 1280, 1536):       # how long, at -15 dB?\n"
    "...     e = p.performance(n, -15.0, 0.0, 1e-3)\n"
    "...     print(n, round(e.p_wrong + e.p_miss, 3))\n"
    "1024 0.146\n"
    "1280 0.034\n"
    "1536 0.006\n" },
  { "set_threads",
    (PyCFunction)(void *)PolynomialPhaseEstimatorObj_set_threads,
    METH_VARARGS | METH_KEYWORDS,
    "set_threads(n) -> None\n"
    "\n"
    "Set how many threads share the search over the chirp rates.\n"
    "\n"
    "One until this is called. The estimate is the same to the bit at any\n"
    "count. The threads start at the first estimate after this and wait\n"
    "between calls; dp_ppe_destroy() ends them. A search of eight rates or\n"
    "fewer has nothing to share and always runs on the caller.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Threads, the caller included; 1 for none of its own, 0 or less for\n"
    "    one a usable processor.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_threads failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)\n"
    ">>> p.threads\n"
    "1\n"
    ">>> p.set_threads(2)\n"
    ">>> p.threads\n"
    "2\n" },
  { "destroy", (PyCFunction)PolynomialPhaseEstimatorObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)PolynomialPhaseEstimatorObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a PolynomialPhaseEstimator be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "PolynomialPhaseEstimator\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)PolynomialPhaseEstimatorObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the PolynomialPhaseEstimator.\n"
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

static PyTypeObject PolynomialPhaseEstimatorObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name
  = "doppler.estimation.PolynomialPhaseEstimator",
  .tp_basicsize = sizeof (PolynomialPhaseEstimatorObject),
  .tp_dealloc   = (destructor)PolynomialPhaseEstimatorObj_dealloc,
  .tp_flags     = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a polynomial-phase estimator.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "max_len : int, default 4096\n"
    "    Maximum input sequence length (>= 4).\n"
    "max_rate : float, default 0.0\n"
    "    Chirp-rate search half-span (cycles/sample^2); 0 searches frequency\n"
    "    only (a single FFT — near-static Doppler).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is\n"
    "    ``PolynomialPhaseEstimator: max_len must be at least 4 samples and\n"
    "    small enough to fit in memory, and max_rate at least 0 (0 searches "
    "the\n"
    "    frequency alone)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.estimation import PolynomialPhaseEstimator\n"
    ">>> obj = PolynomialPhaseEstimator()\n",
  .tp_methods = PolynomialPhaseEstimatorObj_methods,
  .tp_getset  = PolynomialPhaseEstimator_getset,
  .tp_new     = PolynomialPhaseEstimatorObj_new,
  .tp_init    = (initproc)PolynomialPhaseEstimatorObj_init,
};
