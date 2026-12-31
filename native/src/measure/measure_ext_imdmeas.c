/* jm:generated measure_ext_imdmeas.c */
/*
 * measure_ext_imdmeas.c — IMDMeasure type for the measure module.
 *
 * Included by measure_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in measure_ext_imdmeas_extra.c.
 * Do NOT compile this file directly — only measure_ext.c is compiled.
 */
/* ======================================================== */
/* IMDMeasureObject — wraps dp_imdmeas_state_t *       */
/* ======================================================== */

#include "doppler/imdmeas/imdmeas_core.h"

typedef struct
{
  PyObject_HEAD dp_imdmeas_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} IMDMeasureObject;

static void
IMDMeasureObj_dealloc (IMDMeasureObject *self)
{
  if (self->handle)
    dp_imdmeas_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
IMDMeasureObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  IMDMeasureObject *self = (IMDMeasureObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
IMDMeasureObj_init (IMDMeasureObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "n", "fs", "full_scale", "bits", "dynamic_range_db", NULL };
  PyObject          *n_obj            = NULL;
  unsigned long long n_raw            = 8192;
  double             fs               = 1.0;
  double             full_scale       = 1.0;
  PyObject          *bits_obj         = NULL;
  unsigned long long bits_raw         = 0;
  double             dynamic_range_db = 0.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OddOd", kwlist, &n_obj, &fs,
                                    &full_scale, &bits_obj, &dynamic_range_db))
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
  size_t bits  = (size_t)bits_raw;
  self->handle = dp_imdmeas_create (n, fs, full_scale, bits, dynamic_range_db);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "IMDMeasure: n must be at least 2 samples, fs above 0 "
                       "(leave it at 1.0 to read frequencies in cycles a "
                       "sample), bits at most 64, and full_scale above 0 "
                       "unless bits sets it; fs and full_scale finite, and "
                       "the sizes small enough to fit in memory");
      return -1;
    }
  return 0;
}

static PyObject *
IMDMeasureObj_reset (IMDMeasureObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  dp_imdmeas_reset (self->handle);
  Py_RETURN_NONE;
}

static PyStructSequence_Field IMDMeasureObj_analyze_fields[] = {
  { "f1", "Lower tone frequency (Hz)." },
  { "f2", "Upper tone frequency (Hz)." },
  { "p1_dbfs", "Lower tone level (dBFS)." },
  { "p2_dbfs", "Upper tone level (dBFS)." },
  { "imd2_dbc", "2nd-order product (f2-f1) vs mean tone (dBc)." },
  { "imd3_dbc", "Worst 3rd-order product vs mean tone (dBc)." },
  { "imd2_freq", "2nd-order product frequency (Hz)." },
  { "imd3_lo_freq", "3rd-order (2f1-f2) product frequency (Hz)." },
  { "imd3_hi_freq", "3rd-order (2f2-f1) product frequency (Hz)." },
  { "toi_dbfs", "Third-order intercept (dBFS)." },
  { "soi_dbfs", "Second-order intercept (dBFS)." },
  { "rbw_hz", "Resolution bandwidth (Hz)." },
  { NULL, NULL },
};
static PyStructSequence_Desc IMDMeasureObj_analyze_desc
    = { "doppler.measure.IMDMetrics",
        "Two-tone intermodulation metrics (IMD2, IMD3, second/third-order "
        "intercepts).",
        IMDMeasureObj_analyze_fields, 12 };
static PyTypeObject *IMDMeasureObj_analyze_type = NULL;

static PyObject *
IMDMeasureObj_analyze (IMDMeasureObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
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
  if (!IMDMeasureObj_analyze_type)
    {
      IMDMeasureObj_analyze_type
          = PyStructSequence_NewType (&IMDMeasureObj_analyze_desc);
      if (!IMDMeasureObj_analyze_type)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float  *_ng0 = (const float *)PyArray_DATA (in_arr);
  dp_imd_meas_t _r;
  void         *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _r = dp_imdmeas_analyze (_jm_h, _ng0, n_in);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  PyObject *_o = PyStructSequence_New (IMDMeasureObj_analyze_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.f1));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.f2));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.p1_dbfs));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.p2_dbfs));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.imd2_dbc));
  PyStructSequence_SET_ITEM (_o, 5, PyFloat_FromDouble (_r.imd3_dbc));
  PyStructSequence_SET_ITEM (_o, 6, PyFloat_FromDouble (_r.imd2_freq));
  PyStructSequence_SET_ITEM (_o, 7, PyFloat_FromDouble (_r.imd3_lo_freq));
  PyStructSequence_SET_ITEM (_o, 8, PyFloat_FromDouble (_r.imd3_hi_freq));
  PyStructSequence_SET_ITEM (_o, 9, PyFloat_FromDouble (_r.toi_dbfs));
  PyStructSequence_SET_ITEM (_o, 10, PyFloat_FromDouble (_r.soi_dbfs));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.rbw_hz));
  return _o;
}

static PyObject *
IMDMeasureObj_spectrum_dbfs_max_out (IMDMeasureObject *self,
                                     PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_imdmeas_spectrum_dbfs_max_out (self->handle));
}

static PyObject *
IMDMeasureObj_spectrum_dbfs (IMDMeasureObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
          return NULL;
        }
      size_t _omax    = dp_imdmeas_spectrum_dbfs_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
          return NULL;
        }
      size_t n_out = dp_imdmeas_spectrum_dbfs (
          self->handle, x, x_len, (float *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "IMDMeasure.spectrum_dbfs: wrote %zu elements into a "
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
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_imdmeas_spectrum_dbfs_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "IMDMeasure.spectrum_dbfs: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  size_t n_out = dp_imdmeas_spectrum_dbfs (self->handle, x, x_len, _d0, _cap);
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "IMDMeasure.spectrum_dbfs: wrote %zu elements into a buffer of %zu",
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
IMDMeasure_getprop_n (IMDMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->n);
}
static PyObject *
IMDMeasure_getprop_nfft (IMDMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->nfft);
}
static PyObject *
IMDMeasure_getprop_fs (IMDMeasureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "IMDMeasure is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->fs);
}

static PyGetSetDef IMDMeasure_getset[]
    = { { "n", (getter)IMDMeasure_getprop_n, NULL,
          "Capture / frame length, samples.\n", NULL },
        { "nfft", (getter)IMDMeasure_getprop_nfft, NULL,
          "Zero-padded transform length, bins.\n", NULL },
        { "fs", (getter)IMDMeasure_getprop_fs, NULL, "Sample rate, Hz.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
IMDMeasureObj_destroy (IMDMeasureObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_imdmeas_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
IMDMeasureObj_enter (IMDMeasureObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
IMDMeasureObj_exit (IMDMeasureObject *self, PyObject *args)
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
      dp_imdmeas_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef IMDMeasureObj_methods[] = {
  { "reset", (PyCFunction)IMDMeasureObj_reset, METH_NOARGS,
    "Reset the analyser (a no-op: each analyze() call is independent).\n"
    "\n"
    "Every analyze() / spectrum_dbfs() call re-windows and re-transforms its\n"
    "own capture from scratch, so nothing is carried between calls to clear.\n"
    "The method exists only so IMDMeasure honours the same reset() contract\n"
    "as every other doppler object, letting a generic pipeline reset each\n"
    "stage uniformly.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import IMDMeasure\n"
    ">>> m = IMDMeasure(n=4096, fs=1.0)\n"
    ">>> m.reset()            # stateless: provided only for API uniformity\n"
    ">>> m.reset() is None    # returns nothing; safe to call anytime\n"
    "True\n" },

  { "analyze", (PyCFunction)IMDMeasureObj_analyze, METH_VARARGS,
    "analyze(x) -> IMDMetrics record (f1, f2, p1_dbfs, p2_dbfs, imd2_dbc, "
    "imd3_dbc, imd2_freq, imd3_lo_freq, imd3_hi_freq, toi_dbfs, soi_dbfs, "
    "rbw_hz)\n"
    "\n"
    "Two-tone IMD/TOI of a real capture (finds the two strongest tones).\n"
    "\n"
    "Averages the Kaiser-windowed power spectrum over floor(n_in / n) whole\n"
    "frames (a trailing partial frame is dropped), takes the two strongest\n"
    "bins more than spur_guard_bins from DC and from each other as f1 < f2,\n"
    "and integrates each tone and the IM products 2f1-f2, 2f2-f1 and f2-f1\n"
    "(folded into `[0, fs/2]`) over +/- lobe_bins. `imd3_dbc` is the worse\n"
    "of the two third-order products; both IMD ratios are relative to the\n"
    "mean tone power. TOI = P_tone + |IMD3|/2 and SOI = P_tone + |IMD2|\n"
    "(dBFS).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    Real capture (float32), length n_in.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "IMDMetrics\n"
    "    the IMD metric record (by value; zeroed if no two tones are found\n"
    "    or n_in < n).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import IMDMeasure\n"
    ">>> import numpy as np\n"
    ">>> t = np.arange(4096)\n"
    ">>> # two equal tones at 200 & 250 cycles, plus 3rd-order\n"
    ">>> # products 40 dB down\n"
    ">>> x = (np.cos(2*np.pi*200*t/4096) + np.cos(2*np.pi*250*t/4096)\n"
    "...      + 0.01*np.cos(2*np.pi*150*t/4096)\n"
    "...      + 0.01*np.cos(2*np.pi*300*t/4096)).astype(np.float32)\n"
    ">>> r = IMDMeasure(n=4096, fs=1.0).analyze(x)\n"
    ">>> round(r.f1, 4), round(r.f2, 4), round(r.imd3_dbc, 0)\n"
    "(0.0488, 0.061, -40.0)\n" },
  { "spectrum_dbfs", (PyCFunction)(void *)IMDMeasureObj_spectrum_dbfs,
    METH_VARARGS | METH_KEYWORDS,
    "spectrum_dbfs(x, out) -> ndarray\n"
    "\n"
    "DC-centred dBFS magnitude spectrum of a capture (length nfft, for "
    "plots).\n"
    "\n"
    "The same windowed, zero-padded PSD the IMD metrics are read off, laid\n"
    "out DC-centred (fftshifted) and normalised to dBFS for an\n"
    "analyzer-display backdrop. Use it to see the two fundamentals and the\n"
    "intermodulation products that analyze() integrates.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float32]\n"
    "    Real time-domain capture (length x_len); averaged over its whole\n"
    "    n-sample frames like analyze().\n"
    "out : npt.NDArray[np.float32] | None\n"
    "    Destination buffer (length >= max_out).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Number of bins written to out: min(nfft, max_out), or 0 when x_len\n"
    "    < n (no whole frame to transform).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.measure import IMDMeasure\n"
    ">>> import numpy as np\n"
    ">>> t = np.arange(4096)\n"
    ">>> x = (0.5*np.cos(2*np.pi*200*t/4096)\n"
    "...      + 0.5*np.cos(2*np.pi*250*t/4096)).astype(np.float32)\n"
    ">>> s = IMDMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS\n"
    ">>> s.shape\n"
    "(8192,)\n"
    ">>> round(float(s.max()), 1)   # each tone splits into two images\n"
    "-12.0\n" },
  { "spectrum_dbfs_max_out", (PyCFunction)IMDMeasureObj_spectrum_dbfs_max_out,
    METH_NOARGS,
    "spectrum_dbfs_max_out() -> int\n"
    "\n"
    "Capacity (== nfft) of the spectrum_dbfs output buffer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    nfft, the zero-padded transform length (bins).\n" },
  { "destroy", (PyCFunction)IMDMeasureObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)IMDMeasureObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a IMDMeasure be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "IMDMeasure\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)IMDMeasureObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the IMDMeasure.\n"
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

static PyTypeObject IMDMeasureObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.measure.IMDMeasure",
  .tp_basicsize                           = sizeof (IMDMeasureObject),
  .tp_dealloc                             = (destructor)IMDMeasureObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an IMDMeasure analyser (auto Kaiser window).\n"
    "\n"
    "The window is always Kaiser; its shape is auto-selected so the "
    "sidelobes\n"
    "sit below the requested dynamic range (see dp_measure_resolve_dr()),\n"
    "keeping the resolution bandwidth as fine as n allows.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, default 8192\n"
    "    Capture/frame length (>= 2).\n"
    "fs : float, default 1.0\n"
    "    Sample rate (Hz, > 0).\n"
    "full_scale : float, default 1.0\n"
    "    Amplitude that equals 0 dBFS (> 0). Ignored if bits > 0.\n"
    "bits : int, default 0\n"
    "    ADC depth: bits>0 sets the 0-dBFS reference to 2^(bits-1) and, "
    "unless\n"
    "    overridden, the dynamic-range target.\n"
    "dynamic_range_db : float, default 0.0\n"
    "    Explicit sidelobe/dynamic-range target (dB); used when > 0, else\n"
    "    derived from bits.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``IMDMeasure: n must "
    "be\n"
    "    at least 2 samples, fs above 0 (leave it at 1.0 to read frequencies "
    "in\n"
    "    cycles a sample), bits at most 64, and full_scale above 0 unless "
    "bits\n"
    "    sets it; fs and full_scale finite, and the sizes small enough to fit "
    "in\n"
    "    memory``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.measure import IMDMeasure\n"
    ">>> obj = IMDMeasure()\n",
  .tp_methods = IMDMeasureObj_methods,
  .tp_getset  = IMDMeasure_getset,
  .tp_new     = IMDMeasureObj_new,
  .tp_init    = (initproc)IMDMeasureObj_init,
};
