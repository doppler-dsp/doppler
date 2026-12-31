/* jm:generated acquire_ext_carrier_acq.c */
/*
 * acquire_ext_carrier_acq.c — CarrierAcquisition type for the acquire module.
 *
 * Included by acquire_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in acquire_ext_carrier_acq_extra.c.
 * Do NOT compile this file directly — only acquire_ext.c is compiled.
 */
/* ======================================================== */
/* CarrierAcquisitionObject — wraps dp_carrier_acq_state_t *       */
/* ======================================================== */

#include "doppler/carrier_acq/carrier_acq_core.h"

typedef struct
{
  PyObject_HEAD dp_carrier_acq_state_t *handle;
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} CarrierAcquisitionObject;

static void
CarrierAcquisitionObj_dealloc (CarrierAcquisitionObject *self)
{
  if (self->handle)
    dp_carrier_acq_destroy (self->handle);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
CarrierAcquisitionObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  CarrierAcquisitionObject *self
      = (CarrierAcquisitionObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
CarrierAcquisitionObj_init (CarrierAcquisitionObject *self, PyObject *args,
                            PyObject *kwds)
{
  static char       *kwlist[]         = { "sample_rate_hz",
                                          "symbol_rate_hz",
                                          "resolution_hz",
                                          "zero_pad",
                                          "window",
                                          "beta",
                                          "psd_template",
                                          "pfa",
                                          "pd",
                                          "design_snr",
                                          "sequential",
                                          "max_n_blocks",
                                          NULL };
  double             sample_rate_hz   = 0.0;
  double             symbol_rate_hz   = 0.0;
  double             resolution_hz    = 0.0;
  PyObject          *zero_pad_obj     = NULL;
  unsigned long long zero_pad_raw     = 4;
  const char        *window_str       = "hann";
  float              beta             = 0.0f;
  PyObject          *psd_template_obj = NULL;
  double             pfa              = 1e-3;
  double             pd               = 0.9;
  double             design_snr       = 2.0;
  int                sequential_raw   = true;
  PyObject          *max_n_blocks_obj = NULL;
  unsigned long long max_n_blocks_raw = 100000;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "dd|dOsfOdddpO", kwlist, &sample_rate_hz,
          &symbol_rate_hz, &resolution_hz, &zero_pad_obj, &window_str, &beta,
          &psd_template_obj, &pfa, &pd, &design_snr, &sequential_raw,
          &max_n_blocks_obj))
    return -1;
  if (zero_pad_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (zero_pad_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      zero_pad_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((zero_pad_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || zero_pad_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "zero_pad: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t zero_pad = (size_t)zero_pad_raw;
  int    window   = 0;
  if (strcmp (window_str, "hann") == 0)
    window = DP_PSD_WINDOW_HANN;
  else if (strcmp (window_str, "kaiser") == 0)
    window = DP_PSD_WINDOW_KAISER;
  else if (strcmp (window_str, "blackman-harris") == 0)
    window = DP_PSD_WINDOW_BLACKMAN_HARRIS;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "window must be one of \"hann\", \"kaiser\", "
                    "\"blackman-harris\", got '%s'",
                    window_str);
      return -1;
    }
  bool sequential = (int)sequential_raw;
  if (max_n_blocks_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (max_n_blocks_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      max_n_blocks_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((max_n_blocks_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || max_n_blocks_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "max_n_blocks: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t         max_n_blocks     = (size_t)max_n_blocks_raw;
  PyArrayObject *psd_template_arr = NULL;
  size_t         psd_template_len = 0;
  if (psd_template_obj && psd_template_obj != Py_None
      && !(PyArray_Check (psd_template_obj)
               ? PyArray_SIZE ((PyArrayObject *)psd_template_obj) == 0
               : (PyList_Check (psd_template_obj)
                  || PyTuple_Check (psd_template_obj))
                     && PySequence_Size (psd_template_obj) == 0))
    {
      psd_template_arr = jm_array_arg (psd_template_obj, NPY_FLOAT,
                                       NPY_ARRAY_C_CONTIGUOUS, "psd_template");
      if (!psd_template_arr)
        {
          return -1;
        }
      if (PyArray_SIZE (psd_template_arr) == 0)
        {
          Py_DECREF (psd_template_arr);
          psd_template_arr = NULL;
        }
      else
        {
          psd_template_len = (size_t)PyArray_SIZE (psd_template_arr);
        }
    }
  self->handle = dp_carrier_acq_create (
      sample_rate_hz, symbol_rate_hz, resolution_hz, zero_pad, window, beta,
      psd_template_arr ? (const float *)PyArray_DATA (psd_template_arr) : NULL,
      psd_template_len, pfa, pd, design_snr, sequential, max_n_blocks);
  Py_XDECREF (psd_template_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "CarrierAcquisition: sample_rate_hz and "
                       "symbol_rate_hz must be above 0, pfa and pd between 0 "
                       "and 1, design_snr at least 0 and zero_pad at least "
                       "1; leave psd_template out, or give it one value for "
                       "each of the nfft bins (nfft on an object built "
                       "without it). A finer resolution_hz or a larger "
                       "zero_pad takes more memory");
      return -1;
    }
  return 0;
}

static PyObject *
CarrierAcquisitionObj_steps (CarrierAcquisitionObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", NULL };
  PyObject    *x_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &x_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  if (!self->handle)
    {
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  dp_carrier_acq_steps (self->handle, x, x_len);
  Py_DECREF (x_arr);
  Py_RETURN_NONE;
}

static PyObject *
CarrierAcquisitionObj_reset (CarrierAcquisitionObject *self,
                             PyObject                 *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  dp_carrier_acq_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
CarrierAcquisitionObj_set_telemetry (CarrierAcquisitionObject *self,
                                     PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  int _rc = dp_carrier_acq_set_telemetry (self->handle, tlm, prefix, decim);
  if (_rc != 0)
    {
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
CarrierAcquisitionObj_state_bytes (CarrierAcquisitionObject *self,
                                   PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_carrier_acq_state_bytes (self->handle));
}

static PyObject *
CarrierAcquisitionObj_get_state (CarrierAcquisitionObject *self,
                                 PyObject                 *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  size_t    _n = dp_carrier_acq_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_carrier_acq_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
CarrierAcquisitionObj_set_state (CarrierAcquisitionObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_carrier_acq_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_carrier_acq_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
CarrierAcquisition_getprop_ready (CarrierAcquisitionObject *self,
                                  void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(self->handle->ready));
}
static PyObject *
CarrierAcquisition_getprop_residual_hz (CarrierAcquisitionObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->residual_hz);
}
static PyObject *
CarrierAcquisition_getprop_n_blocks (CarrierAcquisitionObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->n_blocks);
}
static PyObject *
CarrierAcquisition_getprop_dwell_target (CarrierAcquisitionObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->dwell_target);
}
static PyObject *
CarrierAcquisition_getprop_max_n_blocks (CarrierAcquisitionObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->max_n_blocks);
}
static PyObject *
CarrierAcquisition_getprop_nfft (CarrierAcquisitionObject *self,
                                 void                     *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierAcquisition is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->nfft);
}

static PyGetSetDef CarrierAcquisition_getset[] = {
  { "ready", (getter)CarrierAcquisition_getprop_ready, NULL,
    "True once a detection has fired, and only then: residual_hz is "
    "meaningful once this is true. A dwell that reaches its give-up cap "
    "(dwell_target, or max_n_blocks in sequential mode) without detecting "
    "leaves it False, with n_blocks at the cap and steps() a no-op until "
    "reset().\n",
    NULL },
  { "residual_hz", (getter)CarrierAcquisition_getprop_residual_hz, NULL,
    "Sub-bin-refined residual carrier frequency estimate, Hz. Valid only when "
    "ready is true.\n",
    NULL },
  { "n_blocks", (getter)CarrierAcquisition_getprop_n_blocks, NULL,
    "Number of n_fft-length blocks actually folded into the PSD average so "
    "far.\n",
    NULL },
  { "dwell_target", (getter)CarrierAcquisition_getprop_dwell_target, NULL,
    "Non-sequential mode's precomputed fixed wait count, from "
    "det_n_noncoh(design_snr, ...) at construction. Ignored by sequential "
    "mode's own give-up bound -- see max_n_blocks.\n",
    NULL },
  { "max_n_blocks", (getter)CarrierAcquisition_getprop_max_n_blocks, NULL,
    "Sequential mode's own give-up cap (independent of dwell_target) -- the "
    "max_n_blocks constructor argument, echoed back.\n",
    NULL },
  { "nfft", (getter)CarrierAcquisition_getprop_nfft, NULL,
    "PSD transform length (next_pow_two(n_fft*zero_pad)) -- the length any "
    "caller-supplied template array must match.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
CarrierAcquisitionObj_destroy (CarrierAcquisitionObject *self,
                               PyObject                 *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_carrier_acq_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CarrierAcquisitionObj_enter (CarrierAcquisitionObject *self,
                             PyObject                 *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
CarrierAcquisitionObj_exit (CarrierAcquisitionObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_carrier_acq_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef CarrierAcquisitionObj_methods[] = {

  { "steps", (PyCFunction)(void *)CarrierAcquisitionObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x) -> None\n"
    "\n"
    "Fold raw complex samples into the running PSD average and test for a "
    "detection; any chunk size across repeated calls (a partial trailing "
    "block carries to the next call).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Raw complex input samples (cf32).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import CarrierAcquisition\n"
    ">>> rng = np.random.default_rng(12345)\n"
    ">>> bits = np.where(rng.integers(0, 2, 4000), 1.0, -1.0)\n"
    ">>> data = np.repeat(bits, 8)                 # 8 samples/symbol BPSK\n"
    ">>> t = np.arange(len(data))\n"
    ">>> x = (data * np.exp(2j * np.pi * 123.0 * t / 8000.0)).astype(\n"
    "...     np.complex64)  # residual carrier at 123 Hz\n"
    ">>> ca = CarrierAcquisition(\n"
    "...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,\n"
    "...     psd_template=np.array([], dtype=np.float32))\n"
    ">>> ca.steps(x)                   # fold the stream, testing each block\n"
    ">>> ca.ready\n"
    "True\n"
    ">>> round(ca.residual_hz, 0)      # recovered residual carrier, Hz\n"
    "123.0\n" },
  { "reset", (PyCFunction)CarrierAcquisitionObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Discard the running PSD average and detection state; counters return to "
    "zero.\n"
    "\n"
    "Use it to reuse one detector across successive captures: after a\n"
    "detection (or a give-up) the running average and counters are cleared,\n"
    "so the next steps() starts folding a fresh stream from zero.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import CarrierAcquisition\n"
    ">>> ca = CarrierAcquisition(\n"
    "...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,\n"
    "...     psd_template=np.array([], dtype=np.float32))\n"
    ">>> ca.steps(np.zeros(2048, dtype=np.complex64))  # accumulate looks\n"
    ">>> ca.n_blocks > 0\n"
    "True\n"
    ">>> ca.reset()                    # discard the running PSD average\n"
    ">>> ca.n_blocks\n"
    "0\n" },
  { "set_telemetry", (PyCFunction)(void *)CarrierAcquisitionObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the estimator's\n"
    "probes on it.\n"
    "\n"
    "Five probes, emitted once per TESTED block -- every block in sequential\n"
    "mode, once at dwell_target otherwise -- and thinned by decim:\n"
    "\n"
    "- \"<prefix>.stat\": the test statistic the decision compares, the\n"
    "  correlator's peak over its noise estimate (dimensionless);\n"
    "- \"<prefix>.thr\": the threshold it was compared against at this block\n"
    "  count (the ratio a detection must exceed; it falls as blocks accrue);\n"
    "- \"<prefix>.hz\": the frequency of the correlation peak, Hz, refined "
    "to\n"
    "  a sub-bin as the decision's residual_hz is -- so on the block that\n"
    "  decides, it IS residual_hz;\n"
    "- \"<prefix>.n\": blocks folded so far (n_blocks);\n"
    "- \"<prefix>.ready\": the decision, 0 or 1.\n"
    "\n"
    "A dwell that reaches its give-up cap without deciding shows as a last\n"
    "record with \".ready\" 0 at \".n\" equal to the cap.\n"
    "\n"
    "A record's `n` is the last input sample of the block tested, whatever\n"
    "blocks the input came in: the probes are on the enable\n"
    "\"<prefix>.dwell\", numbered from the attach, and from a reset or a\n"
    "restored state on. Setup path, never hot; the context is borrowed and\n"
    "must outlive the attachment (SPSC rules in dp_tlm/dp_tlm_core.h).\n"
    "Passing NULL detaches.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix; NULL means \"ca\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th tested block; >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_telemetry failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import CarrierAcquisition\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> ca = CarrierAcquisition(\n"
    "...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,\n"
    "...     psd_template=np.array([], dtype=np.float32))\n"
    ">>> ca.set_telemetry(tlm, \"ca\")\n"
    ">>> sorted(tlm.probe_names)\n"
    "['ca.hz', 'ca.n', 'ca.ready', 'ca.stat', 'ca.thr']\n"
    ">>> rng = np.random.default_rng(12345)\n"
    ">>> bits = np.where(rng.integers(0, 2, 4000), 1.0, -1.0)\n"
    ">>> data = np.repeat(bits, 8)\n"
    ">>> t = np.arange(len(data))\n"
    ">>> ca.steps((data * np.exp(2j * np.pi * 123.0 * t / 8000.0)).astype(\n"
    "...     np.complex64))\n"
    ">>> recs = tlm.read()        # five records per tested block\n"
    ">>> len(recs) % 5\n"
    "0\n"
    ">>> name = {i: n for n, i in tlm.probe_names.items()}\n"
    ">>> last = {name[int(r[\"probe\"])]: float(r[\"value\"]) for r in "
    "recs[-5:]}\n"
    ">>> last[\"ca.ready\"], round(last[\"ca.hz\"]), last[\"ca.stat\"] > "
    "last[\"ca.thr\"]\n"
    "(1.0, 123, True)\n" },
  { "state_bytes", (PyCFunction)CarrierAcquisitionObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the CarrierAcquisition has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)CarrierAcquisitionObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the CarrierAcquisition has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)CarrierAcquisitionObj_set_state, METH_O,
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
    "``RuntimeError`` if the CarrierAcquisition has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)CarrierAcquisitionObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)CarrierAcquisitionObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a CarrierAcquisition be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "CarrierAcquisition\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)CarrierAcquisitionObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the CarrierAcquisition.\n"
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

static PyTypeObject CarrierAcquisitionObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name
  = "doppler.acquire.CarrierAcquisition",
  .tp_basicsize = sizeof (CarrierAcquisitionObject),
  .tp_dealloc   = (destructor)CarrierAcquisitionObj_dealloc,
  .tp_flags     = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a PSD-template carrier acquisition (residual-carrier detector "
    "and\n"
    "estimator).\n"
    "\n"
    "In C the window is DP_PSD_WINDOW_HANN, DP_PSD_WINDOW_KAISER or\n"
    "DP_PSD_WINDOW_BLACKMAN_HARRIS; any other, the rectangular window "
    "included,\n"
    "returns NULL.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "sample_rate_hz : float\n"
    "    Sample rate of the input stream, Hz (required).\n"
    "symbol_rate_hz : float\n"
    "    Symbol rate, Hz -- builds the default template (required).\n"
    "resolution_hz : float, default 0.0\n"
    "    Desired FFT frequency resolution, Hz. <= 0.0 is a sentinel meaning\n"
    "    \"auto\": symbol_rate_hz/10.0. The block is\n"
    "    round(sample_rate_hz/resolution_hz) samples, floored at 3 -- a block "
    "of\n"
    "    1 or 2 gives no usable estimate (#1959).\n"
    "zero_pad : int, default 4\n"
    "    PSD zero-pad factor (>= 1); see psd_core.h.\n"
    "window : Literal[\"hann\", \"kaiser\", \"blackman-harris\"], default "
    "\"hann\"\n"
    "    The search window. `hann` is the default and the window the "
    "detection\n"
    "    threshold was fit at.\n"
    "    One of ``\"hann\"``, ``\"kaiser\"``, ``\"blackman-harris\"``.\n"
    "\n"
    "    - ``\"hann\"`` — Hann: the default.\n"
    "    - ``\"kaiser\"`` — Kaiser, shaped by `beta`.\n"
    "    - ``\"blackman-harris\"`` — 4-term Blackman-Harris.\n"
    "beta : float, default 0.0\n"
    "    Kaiser beta (ignored for hann/blackman-harris).\n"
    "psd_template : NDArray[np.float32], default None\n"
    "    Known PSD-shape template override, length must equal nfft =\n"
    "    next_pow_two(block * zero_pad), block as above; NULL/length-0 means\n"
    "    \"not supplied\" -- the default rectangular-pulse sinc^2 template "
    "(from\n"
    "    symbol_rate_hz) is used.\n"
    "pfa : float, default 1e-3\n"
    "    Target per-test false-alarm probability.\n"
    "pd : float, default 0.9\n"
    "    Target detection probability.\n"
    "design_snr : float, default 2.0\n"
    "    Assumed per-sample amplitude SNR used ONLY to precompute "
    "dwell_target\n"
    "    via dp_det_n_noncoh(); not a live measurement. An optimistic guess "
    "only\n"
    "    affects NON-sequential mode (which trusts this one-shot wait count\n"
    "    outright) -- sequential mode's own give-up bound is max_n_blocks, "
    "not\n"
    "    dwell_target, precisely so a wrong design_snr can't stop it from "
    "trying\n"
    "    more blocks once real data shows it needs to.\n"
    "sequential : bool, default True\n"
    "    True: test for a detection after EVERY block (the per-block CFAR "
    "ratio\n"
    "    threshold -- see carrier_acq_ratio_threshold() in carrier_acq_core.c "
    "--\n"
    "    tightens as more looks accumulate), stopping the moment one fires "
    "or\n"
    "    max_n_blocks is reached. False: accumulate silently and test once, "
    "at\n"
    "    dwell_target.\n"
    "max_n_blocks : int, default 100000\n"
    "    Sequential mode's own give-up cap (ignored by non-sequential mode,\n"
    "    which stops at dwell_target instead) -- deliberately a SEPARATE,\n"
    "    generous bound from dwell_target; capping sequential mode at\n"
    "    design_snr's own point estimate would defeat the reason to test "
    "every\n"
    "    block in the first place.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is "
    "``CarrierAcquisition:\n"
    "    sample_rate_hz and symbol_rate_hz must be above 0, pfa and pd "
    "between 0\n"
    "    and 1, design_snr at least 0 and zero_pad at least 1; leave\n"
    "    psd_template out, or give it one value for each of the nfft bins "
    "(nfft\n"
    "    on an object built without it). A finer resolution_hz or a larger\n"
    "    zero_pad takes more memory``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import CarrierAcquisition\n"
    ">>> rng = np.random.default_rng(12345)\n"
    ">>> bits = np.where(rng.integers(0, 2, 4000), 1.0, -1.0)\n"
    ">>> data = np.repeat(bits, 8)                 # 8 samples/symbol BPSK\n"
    ">>> t = np.arange(len(data))\n"
    ">>> x = (data * np.exp(2j * np.pi * 123.0 * t / 8000.0)).astype(\n"
    "...     np.complex64)  # residual carrier at 123 Hz\n"
    ">>> ca = CarrierAcquisition(\n"
    "...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,\n"
    "...     psd_template=np.array([], dtype=np.float32))\n"
    ">>> ca.steps(x)                   # fold the stream, testing each block\n"
    ">>> ca.ready                      # detection fired\n"
    "True\n"
    ">>> round(ca.residual_hz, 0)      # recovered residual carrier, Hz\n"
    "123.0\n",
  .tp_methods = CarrierAcquisitionObj_methods,
  .tp_getset  = CarrierAcquisition_getset,
  .tp_new     = CarrierAcquisitionObj_new,
  .tp_init    = (initproc)CarrierAcquisitionObj_init,
};
