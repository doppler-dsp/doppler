/* jm:generated wfm_ext_wfm_synth.c */
/*
 * wfm_ext_wfm_synth.c — _SynthEngine type for the wfm module.
 *
 * Included by wfm_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_ext_wfm_synth_extra.c.
 * Do NOT compile this file directly — only wfm_ext.c is compiled.
 */
/* ======================================================== */
/* _SynthEngineObject — wraps dp_wfm_synth_state_t *       */
/* ======================================================== */

#include "doppler/wfm_synth/wfm_synth_core.h"

typedef struct
{
  PyObject_HEAD dp_wfm_synth_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} _SynthEngineObject;

static void
_SynthEngine_dealloc (_SynthEngineObject *self)
{
  if (self->handle)
    dp_wfm_synth_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
_SynthEngine_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  _SynthEngineObject *self = (_SynthEngineObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
_SynthEngine_init (_SynthEngineObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "type", "fs",        "freq",    "snr",  "snr_mode", "seed",
          "sps",  "pn_length", "pn_poly", "lfsr", "f_end",    NULL };
  const char        *type_str     = "tone";
  double             fs           = DP_WFM_SYNTH_FS_DEFAULT;
  double             freq         = 0.0;
  double             snr          = 100.0;
  const char        *snr_mode_str = "auto";
  long long          seed_raw     = 1;
  int                sps          = 8;
  int                pn_length    = 7;
  PyObject          *pn_poly_obj  = NULL;
  unsigned long long pn_poly_raw  = 0;
  const char        *lfsr_str     = "galois";
  double             f_end        = 0.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|sdddsLiiOsd", kwlist,
                                    &type_str, &fs, &freq, &snr, &snr_mode_str,
                                    &seed_raw, &sps, &pn_length, &pn_poly_obj,
                                    &lfsr_str, &f_end))
    return -1;
  int type = 0;
  if (strcmp (type_str, "tone") == 0)
    type = 0;
  else if (strcmp (type_str, "noise") == 0)
    type = 1;
  else if (strcmp (type_str, "pn") == 0)
    type = 2;
  else if (strcmp (type_str, "bpsk") == 0)
    type = 3;
  else if (strcmp (type_str, "qpsk") == 0)
    type = 4;
  else if (strcmp (type_str, "chirp") == 0)
    type = 5;
  else if (strcmp (type_str, "bits") == 0)
    type = 6;
  else if (strcmp (type_str, "symbols") == 0)
    type = 7;
  else if (strcmp (type_str, "dsss") == 0)
    type = 8;
  else
    {
      PyErr_Format (
          PyExc_ValueError,
          "type must be one of \"tone\", \"noise\", \"pn\", \"bpsk\", "
          "\"qpsk\", \"chirp\", \"bits\", \"symbols\", \"dsss\", got '%s'",
          type_str);
      return -1;
    }
  int snr_mode = 0;
  if (strcmp (snr_mode_str, "auto") == 0)
    snr_mode = 0;
  else if (strcmp (snr_mode_str, "fs") == 0)
    snr_mode = 1;
  else if (strcmp (snr_mode_str, "ebno") == 0)
    snr_mode = 2;
  else if (strcmp (snr_mode_str, "esno") == 0)
    snr_mode = 3;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "snr_mode must be one of \"auto\", \"fs\", \"ebno\", "
                    "\"esno\", got '%s'",
                    snr_mode_str);
      return -1;
    }
  if (seed_raw < 0 || seed_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "seed: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)seed_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t seed = (uint32_t)seed_raw;
  if (pn_poly_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (pn_poly_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      pn_poly_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((pn_poly_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || pn_poly_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "pn_poly: %S is out of range for uint64_t [0, %llu]",
                        _ix, (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t pn_poly = (uint64_t)pn_poly_raw;
  int      lfsr    = 0;
  if (strcmp (lfsr_str, "galois") == 0)
    lfsr = 0;
  else if (strcmp (lfsr_str, "fibonacci") == 0)
    lfsr = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "lfsr must be one of \"galois\", \"fibonacci\", got '%s'",
                    lfsr_str);
      return -1;
    }
  self->handle = dp_wfm_synth_create (type, fs, freq, snr, snr_mode, seed, sps,
                                      pn_length, pn_poly, lfsr, f_end);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_wfm_synth_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
_SynthEngine_reset (_SynthEngineObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  dp_wfm_synth_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_step (_SynthEngineObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  float _Complex y = dp_wfm_synth_step (self->handle);
  return PyComplex_FromDoubles ((double)crealf (y), (double)cimagf (y));
}

static PyObject *
_SynthEngine_steps (_SynthEngineObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "n", NULL };
  Py_ssize_t   n        = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|n", kwlist, &n))
    return NULL;

  npy_intp  dims[]  = { n };
  PyObject *out_arr = PyArray_SimpleNew (1, dims, NPY_COMPLEX64);
  if (!out_arr)
    return NULL;

  if (!self->handle)
    {
      Py_DECREF (out_arr);
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  dp_wfm_synth_steps (
      self->handle, (float _Complex *)PyArray_DATA ((PyArrayObject *)out_arr),
      (size_t)n);

  return out_arr;
}

static PyObject *
_SynthEngine_get_cur_re (_SynthEngineObject *self,
                         PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((double)dp_wfm_synth_get_cur_re (self->handle));
}

static PyObject *
_SynthEngine_set_cur_re (_SynthEngineObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  float v = 0.0f;
  if (!PyArg_ParseTuple (args, "f", &v))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  dp_wfm_synth_set_cur_re (self->handle, v);
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_get_cur_im (_SynthEngineObject *self,
                         PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((double)dp_wfm_synth_get_cur_im (self->handle));
}

static PyObject *
_SynthEngine_set_cur_im (_SynthEngineObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  float v = 0.0f;
  if (!PyArg_ParseTuple (args, "f", &v))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  dp_wfm_synth_set_cur_im (self->handle, v);
  Py_RETURN_NONE;
}
static PyObject *
_SynthEngine_get_wtype (_SynthEngineObject *self,
                        PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  int y = dp_wfm_synth_get_wtype (self->handle);
  return PyLong_FromLong ((long)y);
}

static PyObject *
_SynthEngine_set_wtype (_SynthEngineObject *self, PyObject *args,
                        PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "val", NULL };
  int          val       = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &val))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  int _rc = dp_wfm_synth_set_wtype (self->handle, val);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_wtype failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_get_nsps (_SynthEngineObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  int y = dp_wfm_synth_get_nsps (self->handle);
  return PyLong_FromLong ((long)y);
}

static PyObject *
_SynthEngine_set_nsps (_SynthEngineObject *self, PyObject *args,
                       PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "val", NULL };
  int          val       = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &val))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  int _rc = dp_wfm_synth_set_nsps (self->handle, val);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_nsps failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_get_sym_pos (_SynthEngineObject *self,
                          PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  int y = dp_wfm_synth_get_sym_pos (self->handle);
  return PyLong_FromLong ((long)y);
}

static PyObject *
_SynthEngine_set_sym_pos (_SynthEngineObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "val", NULL };
  int          val       = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &val))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  int _rc = dp_wfm_synth_set_sym_pos (self->handle, val);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_sym_pos failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_set_chirp_span (_SynthEngineObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "span", NULL };
  PyObject          *span_obj  = NULL;
  unsigned long long span_raw  = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &span_obj))
    return NULL;
  if (span_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (span_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      span_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((span_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || span_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "span: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t span = (size_t)span_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  dp_wfm_synth_set_chirp_span (self->handle, span);
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_prod (_SynthEngineObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  if (!PyArray_Check (in_obj)
      || PyArray_TYPE ((PyArrayObject *)in_obj) != NPY_COMPLEX64)
    {
      PyErr_Format (PyExc_TypeError,
                    "x must be an ndarray of dtype np.complex64"
                    " (got %R)",
                    PyArray_Check (in_obj)
                        ? (PyObject *)PyArray_DESCR ((PyArrayObject *)in_obj)
                        : (PyObject *)Py_TYPE (in_obj));
      return NULL;
    }
  if (PyArray_NDIM ((PyArrayObject *)in_obj) != 1
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)in_obj))
    {
      PyErr_Format (PyExc_ValueError,
                    "x must be a 1-D C-contiguous array"
                    " (got %d-D%s)",
                    PyArray_NDIM ((PyArrayObject *)in_obj),
                    PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)in_obj)
                        ? ""
                        : ", not contiguous");
      return NULL;
    }
  Py_INCREF (in_obj);
  PyArrayObject *in_arr = (PyArrayObject *)in_obj;
  Py_ssize_t     n      = PyArray_SIZE (in_arr);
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
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      if (PyArray_SIZE (out_arr) != n)
        {
          PyErr_Format (PyExc_ValueError, "out length %zd != input length %zd",
                        (Py_ssize_t)PyArray_SIZE (out_arr), (Py_ssize_t)n);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      const float _Complex *_ng0
          = (const float _Complex *)PyArray_DATA (in_arr);
      float _Complex *_ng1  = (float _Complex *)PyArray_DATA (out_arr);
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        dp_wfm_synth_prod (_jm_h, _ng0, (size_t)n, _ng1);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      Py_DECREF (in_arr);
      return (PyObject *)out_arr;
    }
  npy_intp  dims[] = { n };
  PyObject *out    = PyArray_SimpleNew (1, dims, NPY_COMPLEX64);
  if (!out)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  if (!self->handle)
    {
      Py_DECREF (out);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  const float _Complex *_ng0 = (const float _Complex *)PyArray_DATA (in_arr);
  float _Complex *_ng1 = (float _Complex *)PyArray_DATA ((PyArrayObject *)out);
  void           *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    dp_wfm_synth_prod (_jm_h, _ng0, (size_t)n, _ng1);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (out);
      Py_DECREF (in_arr);
      return NULL;
    }
  Py_DECREF (in_arr);
  return out;
}

static PyObject *
_SynthEngine_state_bytes (_SynthEngineObject *self,
                          PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_wfm_synth_state_bytes (self->handle));
}

static PyObject *
_SynthEngine_get_state (_SynthEngineObject *self,
                        PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  size_t    _n = dp_wfm_synth_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_wfm_synth_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
_SynthEngine_set_state (_SynthEngineObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "_SynthEngine is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_wfm_synth_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_wfm_synth_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_destroy (_SynthEngineObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_wfm_synth_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
_SynthEngine_enter (_SynthEngineObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
_SynthEngine_exit (_SynthEngineObject *self, PyObject *args)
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
      dp_wfm_synth_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef _SynthEngine_methods[] = {
  { "reset", (PyCFunction)_SynthEngine_reset, METH_NOARGS,
    "Reset Synth to its post-create state. Resets the LO phase\n"
    "accumulator, AWGN internal state, and PN LFSR register to their initial\n"
    "values so the output sequence is perfectly reproducible from sample 0.\n"
    "Also rewinds the bit/symbol cursors, the chirp phase and the\n"
    "continuous-DSSS clocks, and clears the shaper's delay line.\n"
    "Configuration (patterns, codes, window, RRC taps, chirp span) is kept.\n"
    "With a refill attached the data-ended latch is NOT cleared and the\n"
    "rewound cursor replays the frame in the buffer (the last one pulled),\n"
    "since a pulled source cannot rewind what it consumed. A frames synth\n"
    "replays only a frame in play and never clears the latch\n"
    "(dp_wfm_synth_attach_frames()).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> import numpy as np\n"
    ">>> s = _SynthEngine(type=\"qpsk\", sps=4, seed=1, snr=100.0)\n"
    ">>> a = s.steps(16).copy()\n"
    ">>> s.reset()\n"
    ">>> np.array_equal(a, s.steps(16))\n"
    "True\n" },
  { "step", (PyCFunction)_SynthEngine_step, METH_NOARGS,
    "step() -> float _Complex\n"
    "\n"
    "Generate one output sample from internal state. Advances the PN LFSR\n"
    "(modulated types only, on symbol boundaries), the LO phase accumulator,\n"
    "and the AWGN engine, then returns the mixed result: ``sym * carrier +\n"
    "noise``. Inlined and hot-path annotated so tight per-sample loops pay\n"
    "no call overhead.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "complex\n"
    "    Next output sample (float _Complex).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"tone\", fs=1.0, freq=0.0, snr=100.0)\n"
    ">>> s.step()\n"
    "(1+0j)\n"
    "\n" },
  { "steps", (PyCFunction)(void *)_SynthEngine_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(n=1) -> ndarray\n"
    "\n"
    "Generate a block of output samples. Produces the same stream as n\n"
    "calls of dp_wfm_synth_step(), writing each cf32 sample into ``output``,\n"
    "but batched: the LO, AWGN and PN are generated a chunk at a time and\n"
    "the symbol map, carrier mix and noise add are separate passes. Because\n"
    "the mix and the add round separately, the result can differ from step()\n"
    "by an ULP under -ffast-math on FMA targets (arm64, QPSK); drive one\n"
    "path where byte-for-byte agreement matters. The Python binding returns\n"
    "a freshly allocated NumPy complex64 array; ownership is transferred to\n"
    "the caller.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Number of samples to generate.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> import numpy as np\n"
    ">>> s = _SynthEngine(type=\"tone\", fs=1.0, freq=0.0, snr=100.0)\n"
    ">>> x = s.steps(4)\n"
    ">>> x.shape, x.dtype\n"
    "((4,), dtype('complex64'))\n"
    ">>> x.tolist()\n"
    "[(1+0j), (1+0j), (1+0j), (1+0j)]\n"
    "\n" },

  { "get_cur_re", (PyCFunction)_SynthEngine_get_cur_re, METH_NOARGS,
    "Return the real part of the current held symbol. For modulated types "
    "this is the I component latched at the last symbol boundary (±1 for "
    "BPSK/PN, ±1/√2 for QPSK).  For tone the synthesiser initialises cur_re "
    "to 1.0 so that the held symbol is a clean unit-power carrier (chirp "
    "too); for noise it is 0.0 (noise has no held symbol), as it is for every "
    "symbol type before its first latch.\n" },
  { "set_cur_re", (PyCFunction)_SynthEngine_set_cur_re, METH_VARARGS,
    "Override the held-symbol real (I) component in-place. Takes effect on "
    "the next dp_wfm_synth_step() within the current symbol hold.\n" },
  { "get_cur_im", (PyCFunction)_SynthEngine_get_cur_im, METH_NOARGS,
    "Return the imaginary part of the current held symbol. For QPSK this is "
    "the Q component (±1/√2); for BPSK/PN it is always 0; for tone/noise it "
    "is 0.\n" },
  { "set_cur_im", (PyCFunction)_SynthEngine_set_cur_im, METH_VARARGS,
    "Override the held-symbol imaginary (Q) component in-place. Takes effect "
    "on the next dp_wfm_synth_step() within the current symbol hold.\n" },
  { "get_wtype", (PyCFunction)_SynthEngine_get_wtype, METH_NOARGS,
    "get_wtype() -> int\n"
    "\n"
    "Return the active waveform type discriminant. Maps to the\n"
    "DP_WFM_SYNTH_* enum: 0=tone, 1=noise, 2=pn, 3=bpsk, 4=qpsk, 5=chirp,\n"
    "6=bits, 7=symbols, 8=dsss, 9=frames. Use this to inspect which\n"
    "synthesis path is active at runtime.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Integer waveform type index (DP_WFM_SYNTH_TONE ..\n"
    "    DP_WFM_SYNTH_FRAMES), the create-time `type` unless overridden.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"tone\", fs=1e6, freq=1e3, snr=100.0)\n"
    ">>> s.get_wtype()\n"
    "0\n" },
  { "set_wtype", (PyCFunction)(void *)_SynthEngine_set_wtype,
    METH_VARARGS | METH_KEYWORDS,
    "set_wtype(val) -> None\n"
    "\n"
    "Override the waveform type discriminant in-place. Changing wtype\n"
    "does not reinitialise sub-objects (no PN, LO, AWGN or pattern is\n"
    "created or freed), so a type that would read a PN source this engine\n"
    "lacks is refused: PN, BPSK and QPSK read it, and so does every type but\n"
    "symbols, bits and dsss once set_rrc has attached a shaper. create()\n"
    "builds the source only for PN, BPSK and QPSK, and for dsss when its\n"
    "length has an MLS polynomial. A value that is not a waveform type is\n"
    "refused too. set_state asks the same rule of the type a blob carries.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "val : int\n"
    "    New wtype value (DP_WFM_SYNTH_TONE .. DP_WFM_SYNTH_FRAMES); a synth\n"
    "    neither enters nor leaves DP_WFM_SYNTH_FRAMES by this call, which\n"
    "    has its buffers and renderer installed or not.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_wtype failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"tone\", fs=1e6, freq=1e3, snr=100.0)\n"
    ">>> s.set_wtype(1)\n"
    ">>> s.get_wtype()\n"
    "1\n"
    ">>> s.set_wtype(2)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: set_wtype failed (rc=-4)\n"
    ">>> s.get_wtype()\n"
    "1\n" },
  { "get_nsps", (PyCFunction)_SynthEngine_get_nsps, METH_NOARGS,
    "get_nsps() -> int\n"
    "\n"
    "Return the samples-per-symbol count. For symbol types (PN, BPSK,\n"
    "QPSK, bits, symbols, dsss chips) each symbol is held for nsps\n"
    "consecutive output samples. For tone/noise/chirp this field is present\n"
    "but unused by the synthesis path.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Samples per symbol: the create-time `sps` clamped to >= 1, or\n"
    "    whatever dp_wfm_synth_set_nsps() last stored.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"qpsk\", sps=8, snr=100.0)\n"
    ">>> s.get_nsps()\n"
    "8\n" },
  { "set_nsps", (PyCFunction)(void *)_SynthEngine_set_nsps,
    METH_VARARGS | METH_KEYWORDS,
    "set_nsps(val) -> None\n"
    "\n"
    "Override the samples-per-symbol count in-place. Does not flush the\n"
    "symbol-position counter (sym_pos). A hold at or below the current\n"
    "sym_pos is refused, so when changing sps mid-stream set sym_pos first\n"
    "(0 is always legal), then this: refusing the other order keeps sym_pos\n"
    "inside the hold. Does not rebuild an attached RRC shaper (whose taps\n"
    "and polyphase split were fixed for the nsps at dp_wfm_synth_set_rrc()\n"
    "time) or rescale the noise.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "val : int\n"
    "    New nsps value: at least 1, and above the current sym_pos.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_nsps failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"qpsk\", sps=8, snr=100.0)\n"
    ">>> s.set_nsps(4)\n"
    ">>> s.get_nsps()\n"
    "4\n"
    ">>> s.set_nsps(0)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: set_nsps failed (rc=-4)\n" },
  { "get_sym_pos", (PyCFunction)_SynthEngine_get_sym_pos, METH_NOARGS,
    "get_sym_pos() -> int\n"
    "\n"
    "Return the current position within the current symbol (0..nsps-1).\n"
    "Reaches nsps and wraps to 0 each time a new symbol is latched from the\n"
    "active source (PN LFSR, bit pattern, symbol stream or DSSS chip).\n"
    "Useful for frame alignment: sym_pos==0 on a step boundary means the\n"
    "very next sample begins a fresh symbol. Not advanced on the\n"
    "polyphase-shaper path (power-of-two sps with RRC), nor for\n"
    "tone/noise/chirp.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Symbol position counter (0 <= sym_pos < nsps); 0 after create.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"qpsk\", sps=8, snr=100.0)\n"
    ">>> s.get_sym_pos()\n"
    "0\n"
    ">>> _ = s.steps(3)\n"
    ">>> s.get_sym_pos()\n"
    "3\n" },
  { "set_sym_pos", (PyCFunction)(void *)_SynthEngine_set_sym_pos,
    METH_VARARGS | METH_KEYWORDS,
    "set_sym_pos(val) -> None\n"
    "\n"
    "Override the symbol-position counter in-place. Injecting 0 forces\n"
    "the next dp_wfm_synth_step() to latch a new symbol; any other value\n"
    "fast-forwards into the middle of the current symbol hold.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "val : int\n"
    "    New sym_pos value: 0 <= val < nsps.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_sym_pos failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(type=\"qpsk\", sps=8, snr=100.0)\n"
    ">>> s.set_sym_pos(3)\n"
    ">>> s.get_sym_pos()\n"
    "3\n"
    ">>> s.set_sym_pos(8)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: set_sym_pos failed (rc=-4)\n" },
  { "set_chirp_span", (PyCFunction)(void *)_SynthEngine_set_chirp_span,
    METH_VARARGS | METH_KEYWORDS,
    "set_chirp_span(span) -> None\n"
    "\n"
    "Pin a chirp's sweep to `span` samples (no-op for non-chirp). Only the "
    "first non-zero pin takes effect; until then a chirp holds its start "
    "frequency on step() and steps() alike.\n"
    "\n"
    "A linear chirp's slope is `(f_end − f_start) / span`, so the span — the\n"
    "number of samples the sweep occupies — must be known before generation.\n"
    "The composer calls this with the source's declared span or the segment\n"
    "length. A synth that is never pinned does not sweep: it holds the start\n"
    "frequency on dp_wfm_synth_step() and dp_wfm_synth_steps() alike, so the\n"
    "waveform never depends on how reads are chunked. Only the first pin\n"
    "(while the span is still 0) takes effect, so it is safe to call\n"
    "unconditionally after dp_wfm_synth_create(); span 0 is a no-op.\n"
    "\n"
    "The span is configuration, not running state: dp_wfm_synth_get_state()\n"
    "does not carry it, so pin a resumed instance exactly as the original\n"
    "was pinned.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "span : int\n"
    "    Sweep length in samples (> 0).\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> import numpy as np\n"
    "    >>> from doppler.wfm import _SynthEngine\n"
    "    >>> obj = _SynthEngine()\n"
    "    >>> obj.set_chirp_span(0)\n" },
  { "prod", (PyCFunction)(void (*) (void))_SynthEngine_prod,
    METH_VARARGS | METH_KEYWORDS,
    "prod(x, out=None) -> ndarray\n"
    "\n"
    "Multiply a block by the synth's next output samples.\n"
    "\n"
    "``out[i] = x[i] * y[i]``, where ``y`` is what ``steps(len(x))`` would\n"
    "emit next. The synth advances exactly as ``steps(len(x))`` does, so\n"
    "split calls leave the same synth state as one call and an empty ``x``\n"
    "does not advance it; the product itself agrees across such call\n"
    "sequences to rounding (a few ulp of ``|x| * |y|``), not to the bit,\n"
    "because the compiler may contract the multiply differently on different\n"
    "paths (arm64 under ``-ffast-math``). ``x`` is not modified.\n"
    "\n"
    "``x`` must be a 1-D C-contiguous complex64 array: a strided,\n"
    "non-complex64 or non-1-D block is refused (``ValueError`` /\n"
    "``TypeError``), never copied or cast.\n"
    "\n"
    "This is the general waveform-multiplication operator: with a tone synth\n"
    "it is a rotation, with a chirp synth a swept rotation, with noise a\n"
    "noise multiplier, with PN/BPSK a modulation.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input block of ``n`` cf32 samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output block of ``n`` cf32 samples (may be the input block itself).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import Synth\n"
    ">>> import numpy as np\n"
    ">>> s = Synth(type=\"tone\", fs=1.0, freq=0.25)\n"
    ">>> y = s.prod(np.ones(4, np.complex64))\n"
    ">>> bool(np.allclose(y, [1, 1j, -1, -1j], atol=1e-5))\n"
    "True\n" },
  { "state_bytes", (PyCFunction)_SynthEngine_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the _SynthEngine has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)_SynthEngine_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the _SynthEngine has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)_SynthEngine_set_state, METH_O,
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
    "``RuntimeError`` if the _SynthEngine has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "set_rrc", (PyCFunction)(void (*) (void))_SynthEngine_set_rrc,
    METH_VARARGS,
    "Enable root-raised-cosine pulse shaping with real FIR taps.\n"
    "\n"
    "Replaces the rectangular sample-and-hold of a symbol synth (pn, bpsk,\n"
    "qpsk, bits, symbols, dsss) with the pulse ``taps``, typically\n"
    "``doppler.wfm.rrc_taps(beta, sps, span)``. The taps are scaled by\n"
    "``sqrt(sps)`` internally for unit transmit power, so pass them raw. A\n"
    "no-op for tone, noise and chirp. Replaces any existing shaper and\n"
    "clears its delay line.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "taps : array_like\n"
    "    Real FIR taps, coerced to float32 and copied.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    ``taps`` is empty on a symbol synth, or the shaper could not be\n"
    "    allocated.\n" },
  { "set_bits", (PyCFunction)(void (*) (void))_SynthEngine_set_bits,
    METH_VARARGS,
    "Attach a user bit pattern to a type='bits' synth.\n"
    "\n"
    "The pattern is oversampled by the create-time ``sps`` and sent ONCE:\n"
    "one pass is ``len(pattern) * sps`` samples (divided by ``modulation``\n"
    "for a PSK), and the output is silent after it. Replaces any previous\n"
    "pattern and resets the read position. A no-op on any other waveform\n"
    "type.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pattern : array_like\n"
    "    Bits, each 0 or 1, coerced to uint8 and copied.\n"
    "modulation : int, default 1\n"
    "    Bits per symbol: 0 = none (0/1 amplitude), 1 = bpsk, 2 = qpsk,\n"
    "    3 = 8psk. A PSK symbol's bits are read MSB-first as a Gray label\n"
    "    into the library's ``dp_mpsk_constellation`` mapping.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    ``pattern`` is empty, or ``modulation`` is not 0 to 3, on a\n"
    "    type='bits' synth.\n" },
  { "set_dsss_chips",
    (PyCFunction)(void (*) (void))_SynthEngine_set_dsss_chips, METH_O,
    "Attach an already-assembled DSSS burst to a type='dsss' synth.\n"
    "\n"
    "One chip per element, BPSK-mapped by the synth and held for the\n"
    "create-time ``sps`` samples (samples per chip here). One pass is one\n"
    "burst, sent once, then silence. Assemble the burst from a frame\n"
    "description: the unspread preamble, then every bit of a ``Frame``'s\n"
    "``bits()`` spread by the data code. Replaces any previous pattern and\n"
    "resets the read position. A no-op on any other waveform type.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "chips : array_like\n"
    "    Burst chips, each 0 or 1, coerced to uint8 and copied.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    ``chips`` is empty, on a type='dsss' synth.\n" },
  { "set_dsss_cont", (PyCFunction)(void (*) (void))_SynthEngine_set_dsss_cont,
    METH_VARARGS | METH_KEYWORDS,
    "Configure a type='dsss' synth for continuous asynchronous generation.\n"
    "\n"
    "The spreading ``code`` repeats endlessly, and data rides on it at\n"
    "``chips_per_symbol`` chips a symbol. A non-integer value is the normal,\n"
    "asynchronous case: symbol edges land mid-epoch. Chips are generated per\n"
    "sample, so the stream has no length. A no-op on any other waveform\n"
    "type.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : array_like\n"
    "    Spreading code chips, each 0 or 1, coerced to uint8 and copied.\n"
    "chips_per_symbol : float\n"
    "    ``chip_rate / symbol_rate``, at least 1.\n"
    "data : {'prbs', 'none', 'bits'}, default 'prbs'\n"
    "    The data-symbol source: 'none' is the pure code, 'prbs' the synth's\n"
    "    own seeded PN (a receiver regenerates it with ``doppler.wfm.PN``),\n"
    "    and 'bits' the ``payload``, one bit a data symbol, sent once.\n"
    "payload : array_like, optional\n"
    "    Payload bits, each 0 or 1. Supplying it forces ``data='bits'``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    ``data`` is not one of the three, or the geometry is invalid: no\n"
    "    code, ``chips_per_symbol < 1``, no payload for 'bits', or no valid\n"
    "    ``pn_length`` for 'prbs'.\n" },
  { "set_dsss_window",
    (PyCFunction)(void (*) (void))_SynthEngine_set_dsss_window,
    METH_VARARGS | METH_KEYWORDS,
    "Give the continuous DSSS stream a frame with a pure-code window.\n"
    "\n"
    "The frame is on the data clock: of every ``frame_symbols`` symbols, the\n"
    "first ``code_only_symbols`` carry the pure code and no data, and the\n"
    "rest carry the payload, running on across frames. The symbol clock\n"
    "free-runs through the window, so a frame edge lands at no particular\n"
    "chip phase. Configuration, not running state: ``reset()`` keeps it. The\n"
    "order against ``set_dsss_cont`` does not matter. A no-op on any other\n"
    "waveform type.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code_only_symbols : int\n"
    "    Pure-code symbols opening each frame, at most ``frame_symbols``.\n"
    "frame_symbols : int\n"
    "    Frame length in symbols. 0 means no window: the stream exactly as\n"
    "    without this call.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    A count is negative, or ``code_only_symbols`` exceeds a non-zero\n"
    "    ``frame_symbols``.\n" },
  { "set_symbols", (PyCFunction)(void (*) (void))_SynthEngine_set_symbols,
    METH_VARARGS,
    "Attach a complex-symbol stream to a type='symbols' synth.\n"
    "\n"
    "Each element is the constellation point itself, with no bit-to-symbol\n"
    "map, so any modulation is \"compute the symbols, pass them in\". The\n"
    "stream is oversampled by the create-time ``sps``, cycled to fill every\n"
    "request, and RRC-shaped when ``set_rrc`` is active. Replaces any\n"
    "previous stream and resets the read position. A no-op on any other\n"
    "waveform type.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "symbols : array_like\n"
    "    Complex symbols, cast to complex64 and copied.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    ``symbols`` is empty, on a type='symbols' synth.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> s = _SynthEngine(\n"
    "...     type=\"symbols\", fs=1.0, freq=0.0, snr=100.0, sps=4)\n"
    ">>> s.set_symbols(np.array([1+0j, 1j, -1+0j, -1j], np.complex64))\n"
    ">>> bool(np.array_equal(s.steps(16)[::4], [1, 1j, -1, -1j]))\n"
    "True\n" },
  { "destroy", (PyCFunction)_SynthEngine_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)_SynthEngine_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a _SynthEngine be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "_SynthEngine\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)_SynthEngine_exit, METH_VARARGS,
    "Exit a context manager, releasing the _SynthEngine.\n"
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

static PyTypeObject _SynthEngineType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm._SynthEngine",
  .tp_basicsize                           = sizeof (_SynthEngineObject),
  .tp_dealloc                             = (destructor)_SynthEngine_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Allocate and configure a waveform synthesiser. The synthesiser combines\n"
    "a local oscillator (LO), optional AWGN, and an optional PN LFSR into a\n"
    "single streaming source. One call to dp_wfm_synth_step() or\n"
    "dp_wfm_synth_steps() advances all sub-components in lock-step. SNR >=\n"
    "DP_WFM_SYNTH_SNR_CLEAN (100 dB) skips AWGN entirely — clean waveforms "
    "pay\n"
    "no noise overhead. When ``snr_mode`` is \"auto\" the library picks the\n"
    "natural reference: Es/No for modulated types (BPSK, QPSK), fs-band SNR "
    "for\n"
    "tone/noise/PN.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "type : Literal[\"tone\", \"noise\", \"pn\", \"bpsk\", \"qpsk\", "
    "\"chirp\", \"bits\", \"symbols\", \"dsss\"], default \"tone\"\n"
    "    The waveform. For `bits` attach the pattern with set_bits(), for\n"
    "    `symbols` the complex stream with set_symbols(), and for `dsss` the\n"
    "    burst with set_dsss_chips(), after construction.\n"
    "    One of ``\"tone\"``, ``\"noise\"``, ``\"pn\"``, ``\"bpsk\"``, "
    "``\"qpsk\"``,\n"
    "    ``\"chirp\"``, ``\"bits\"``, ``\"symbols\"``, ``\"dsss\"``.\n"
    "fs : float, default DP_WFM_SYNTH_FS_DEFAULT\n"
    "    Sample rate in Hz. The default is 1.0, so `freq` is in cycles per\n"
    "    sample; pass `fs` to give `freq` in Hz. A `Synth` refuses a "
    "frequency\n"
    "    past half of `fs` when it renders. For type ofdm the default is read "
    "as\n"
    "    unset and becomes the bandwidth, which `fs` then reads back.\n"
    "freq : float, default 0.0\n"
    "    Carrier frequency offset in Hz (−fs/2 … fs/2). A complex LO is "
    "created\n"
    "    only when freq != 0. For a chirp this is the start frequency "
    "f_start\n"
    "    (the instantaneous frequency at t=0). Default 0.0.\n"
    "snr : float, default 100.0\n"
    "    Target SNR in dB, interpreted per ``snr_mode``. Values >=\n"
    "    DP_WFM_SYNTH_SNR_CLEAN (100) disable AWGN. Default 100.0.\n"
    "snr_mode : Literal[\"auto\", \"fs\", \"ebno\", \"esno\"], default "
    "\"auto\"\n"
    "    What `snr` is referenced to: `fs` the full band, `ebno` Eb/N0, "
    "`esno`\n"
    "    Es/N0. `auto` is Es/N0 for bpsk/qpsk and full scale for the others,\n"
    "    dsss included: its spreading factor is not known at create time, so "
    "the\n"
    "    composer refers a dsss SNR itself.\n"
    "    One of ``\"auto\"``, ``\"fs\"``, ``\"ebno\"``, ``\"esno\"``.\n"
    "seed : int, default 1\n"
    "    PRNG seed shared by AWGN and the PN LFSR. Default 1.\n"
    "sps : int, default 8\n"
    "    Samples per symbol for modulated types (BPSK, QPSK, PN; per chip "
    "for\n"
    "    dsss). Ignored for tone/noise. Values < 1 are clamped to 1. Default "
    "8.\n"
    "pn_length : int, default 7\n"
    "    LFSR register length; period = 2^pn_length - 1. With pn_poly 0 it "
    "must\n"
    "    be 2..64 (the MLS table's range). Default 7 (period 127).\n"
    "pn_poly : int, default 0\n"
    "    Galois tap polynomial for the LFSR. 0 means \"look up the canonical "
    "MLS\n"
    "    polynomial for pn_length\" from the dp_wfm_synth_mls_poly table. "
    "Default\n"
    "    0.\n"
    "lfsr : Literal[\"galois\", \"fibonacci\"], default \"galois\"\n"
    "    One of ``\"galois\"``, ``\"fibonacci\"``.\n"
    "f_end : float, default 0.0\n"
    "    Chirp end frequency in Hz (type=chirp only; ignored otherwise). "
    "With\n"
    "    ``freq`` as the start, the instantaneous frequency sweeps linearly "
    "from\n"
    "    ``freq`` to ``f_end`` over the span set by\n"
    "    dp_wfm_synth_set_chirp_span(), then holds at ``f_end``. Until a span "
    "is\n"
    "    pinned the slope is 0 (a CW tone at ``freq``). ``f_end < freq`` is "
    "a\n"
    "    down-chirp. Default 0.0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _SynthEngine\n"
    ">>> import numpy as np\n"
    ">>> s = _SynthEngine(type=\"tone\", fs=1.0, freq=0.0, snr=100.0)\n"
    ">>> x = s.steps(4)\n"
    ">>> x.dtype\n"
    "dtype('complex64')\n"
    ">>> x.tolist()\n"
    "[(1+0j), (1+0j), (1+0j), (1+0j)]\n",
  .tp_methods = _SynthEngine_methods,
  .tp_new     = _SynthEngine_new,
  .tp_init    = (initproc)_SynthEngine_init,
};
