/* jm:generated agc_ext_agc.c */
/*
 * agc_ext_agc.c — AGC type for the agc module.
 *
 * Included by agc_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in agc_ext_agc_extra.c.
 * Do NOT compile this file directly — only agc_ext.c is compiled.
 */
/* ======================================================== */
/* AGCObject — wraps dp_agc_state_t *       */
/* ======================================================== */

#include "doppler/agc/agc_core.h"

typedef struct
{
  PyObject_HEAD dp_agc_state_t *handle;
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} AGCObject;

static void
AGCObj_dealloc (AGCObject *self)
{
  if (self->handle)
    dp_agc_destroy (self->handle);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
AGCObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  AGCObject *self = (AGCObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
AGCObj_init (AGCObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "ref_db", "loop_bw", "alpha", NULL };
  double       ref_db   = 0.0;
  double       loop_bw  = 0.0025;
  double       alpha    = 0.05;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|ddd", kwlist, &ref_db,
                                    &loop_bw, &alpha))
    return -1;
  self->handle = dp_agc_create (ref_db, loop_bw, alpha);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_agc_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
AGCObj_reset (AGCObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  dp_agc_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
AGC_step (AGCObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  Py_complex x_raw = { 0.0, 0.0 };
  if (!PyArg_ParseTuple (args, "D", &x_raw))
    return NULL;
  float _Complex x = (float)x_raw.real + (float)x_raw.imag * I;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  float _Complex y = dp_agc_step (self->handle, x);
  return PyComplex_FromDoubles ((double)crealf (y), (double)cimagf (y));
}

static PyObject *
AGC_steps (AGCObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj   = NULL;
  PyObject    *out_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", kwlist, &in_obj,
                                    &out_obj))
    return NULL;

  PyArrayObject *in_arr = (PyArrayObject *)jm_array_arg (
      in_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    return NULL;

  Py_ssize_t n = PyArray_SIZE (in_arr);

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
      PyArrayObject *out_arr = (PyArrayObject *)jm_array_arg (
          out_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE,
          "out");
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
          Py_DECREF (in_arr);
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
          return NULL;
        }
      dp_agc_steps (self->handle,
                    (const float _Complex *)PyArray_DATA (in_arr),
                    (float _Complex *)PyArray_DATA (out_arr), (size_t)n);
      Py_DECREF (in_arr);
      return (PyObject *)out_arr;
    }

  npy_intp  dims[]  = { n };
  PyObject *out_arr = PyArray_SimpleNew (1, dims, NPY_COMPLEX64);
  if (!out_arr)
    {
      Py_DECREF (in_arr);
      return NULL;
    }

  if (!self->handle)
    {
      Py_DECREF (in_arr);
      Py_DECREF (out_arr);
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  dp_agc_steps (self->handle, (const float _Complex *)PyArray_DATA (in_arr),
                (float _Complex *)PyArray_DATA ((PyArrayObject *)out_arr),
                (size_t)n);

  Py_DECREF (in_arr);
  return out_arr;
}

static PyObject *
AGCObj_set_telemetry (AGCObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  int _rc = dp_agc_set_telemetry (self->handle, tlm, prefix, decim);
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
AGCObj_state_bytes (AGCObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_agc_state_bytes (self->handle));
}

static PyObject *
AGCObj_get_state (AGCObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  size_t    _n = dp_agc_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_agc_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
AGCObj_set_state (AGCObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_agc_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_agc_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
AGC_getprop_gain_db (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->gain_db);
}
static PyObject *
AGC_getprop_applied_gain_db (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_agc_get_applied_gain_db (self->handle));
}
static PyObject *
AGC_getprop_ref_db (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->ref_db);
}
static int
AGC_setprop_ref_db (AGCObject *self, PyObject *value,
                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  self->handle->ref_db = v;
  return 0;
}
static PyObject *
AGC_getprop_loop_bw (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->loop_bw);
}
static int
AGC_setprop_loop_bw (AGCObject *self, PyObject *value,
                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  self->handle->loop_bw = v;
  return 0;
}
static PyObject *
AGC_getprop_alpha (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->alpha);
}
static int
AGC_setprop_alpha (AGCObject *self, PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  self->handle->alpha = v;
  return 0;
}
static PyObject *
AGC_getprop_decim (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->decim);
}
static int
AGC_setprop_decim (AGCObject *self, PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  unsigned long long v_raw = 0ULL;
  {
    PyObject *_ix = PyNumber_Index (value);
    if (_ix == NULL)
      {
        return -1;
      }
    v_raw = PyLong_AsUnsignedLongLong (_ix);
    if ((v_raw == (unsigned long long)-1 && PyErr_Occurred ())
        || v_raw > (unsigned long long)SIZE_MAX)
      {
        PyErr_Format (PyExc_OverflowError,
                      "decim: %S is out of range for size_t [0, %llu]", _ix,
                      (unsigned long long)SIZE_MAX);
        Py_DECREF (_ix);
        return -1;
      }
    Py_DECREF (_ix);
  }
  size_t v = (size_t)v_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  self->handle->decim = v;
  return 0;
}
static PyObject *
AGC_getprop_clip_db (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->clip_db);
}
static int
AGC_setprop_clip_db (AGCObject *self, PyObject *value,
                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  self->handle->clip_db = v;
  return 0;
}
static PyObject *
AGC_getprop_gain_update_period (AGCObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->gain_update_period);
}
static int
AGC_setprop_gain_update_period (AGCObject *self, PyObject *value,
                                void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  unsigned long long v_raw = 0ULL;
  {
    PyObject *_ix = PyNumber_Index (value);
    if (_ix == NULL)
      {
        return -1;
      }
    v_raw = PyLong_AsUnsignedLongLong (_ix);
    if ((v_raw == (unsigned long long)-1 && PyErr_Occurred ())
        || v_raw > (unsigned long long)SIZE_MAX)
      {
        PyErr_Format (
            PyExc_OverflowError,
            "gain_update_period: %S is out of range for size_t [0, %llu]", _ix,
            (unsigned long long)SIZE_MAX);
        Py_DECREF (_ix);
        return -1;
      }
    Py_DECREF (_ix);
  }
  size_t v = (size_t)v_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AGC is destroyed");
      return -1;
    }
  self->handle->gain_update_period = v;
  return 0;
}

static PyGetSetDef AGC_getset[] = {
  { "gain_db", (getter)AGC_getprop_gain_db, NULL,
    "Loop-filter integrator: commanded gain, dB (running state; 0 at "
    "create/reset).\n",
    NULL },
  { "applied_gain_db", (getter)AGC_getprop_applied_gain_db, NULL,
    "Return the gain (in dB) actually applied to the most recent sample. "
    "Computes 20*log10(g_last), where g_last is the linear multiplier that "
    "was used on the most recently processed sample.  This differs from "
    "gain_db (the loop integrator's current command) because the loop filter "
    "advances the command one step ahead after each sample: immediately after "
    "dp_agc_step() gain_db already reflects the updated command while "
    "applied_gain_db still reflects what the signal actually saw.  At loop "
    "convergence the two values are numerically equal.  At create/reset both "
    "are 0.0 dB (unity).\n",
    NULL },
  { "ref_db", (getter)AGC_getprop_ref_db, (setter)AGC_setprop_ref_db,
    "Target output power, dB (config, writable).\n", NULL },
  { "loop_bw", (getter)AGC_getprop_loop_bw, (setter)AGC_setprop_loop_bw,
    "Loop noise bandwidth, cycles/sample (config, writable); filter time "
    "constant 1/(4*loop_bw).\n",
    NULL },
  { "alpha", (getter)AGC_getprop_alpha, (setter)AGC_setprop_alpha,
    "Power-detector EMA coefficient in (0, 1] (config, writable).\n", NULL },
  { "decim", (getter)AGC_getprop_decim, (setter)AGC_setprop_decim,
    "Envelope decimation: the detector and loop filter run once per chunk of "
    "this many samples, >= 1 (typically 8, 16 or 32).\n",
    NULL },
  { "clip_db", (getter)AGC_getprop_clip_db, (setter)AGC_setprop_clip_db,
    "Output square-clip level, dB: each of I and Q is limited to +/- "
    "10^(clip_db/20) (config, writable; default DP_AGC_CLIP_DB_DEFAULT).\n",
    NULL },
  { "gain_update_period", (getter)AGC_getprop_gain_update_period,
    (setter)AGC_setprop_gain_update_period,
    "dp_agc_step() control-update period, samples (config, >= 1): the "
    "detector + gain-apply run every sample, but the loop-filter command (the "
    "exp10/log10 work) refreshes once per this many samples — a zero-order "
    "hold on the gain that amortises the transcendentals on a sample-rate hot "
    "loop.  1 (default) is the exact per-sample loop; >1 trades gain-update "
    "latency for speed (keep well below 1/(4*loop_bw)).  The same shape as "
    "decim's `4*decim*loop_bw <= 0.05`, but only decim's is measured — this "
    "one is a zero-order hold on a different quantity.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
AGCObj_destroy (AGCObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_agc_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AGCObj_enter (AGCObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
AGCObj_exit (AGCObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_agc_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef AGCObj_methods[] = {
  { "reset", (PyCFunction)AGCObj_reset, METH_NOARGS,
    "Reset the AGC loop state to its post-create condition. Sets gain_db\n"
    "back to 0 dB, g_last to 1.0 (unity), restarts the update period,\n"
    "refreshes clip_lin, and re-seeds the power-detector EMA p_avg from the\n"
    "current ref_db so that the first post-reset block produces no\n"
    "transient. All configuration fields (ref_db, loop_bw, alpha, decim,\n"
    "clip_db) are left untouched. Use this to process a new, independent\n"
    "signal segment without re-allocating.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.agc import AGC\n"
    ">>> import numpy as np\n"
    ">>> agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)\n"
    ">>> _ = agc.steps(np.full(1000, 4.0+0.0j, dtype=np.complex64))\n"
    ">>> round(agc.gain_db, 1)   # converged to -12 dB\n"
    "-12.0\n"
    ">>> agc.reset()\n"
    ">>> agc.gain_db, agc.applied_gain_db\n"
    "(0.0, 0.0)\n" },
  { "step", (PyCFunction)AGC_step, METH_VARARGS,
    "step(x) -> float _Complex\n"
    "\n"
    "Process one complex sample through the per-sample AGC loop. Applies\n"
    "the current gain, measures the output power via the EMA detector,\n"
    "advances the loop-filter integrator, then square-clips the returned\n"
    "sample to clip_db. The clip is applied after the detector update, so\n"
    "clipping never disturbs convergence. With the default\n"
    "gain_update_period == 1 this is the exact per-sample reference path;\n"
    "with gain_update_period P > 1 the detector and gain-apply still run\n"
    "every sample but the loop-filter command (and the exp10/log10 it needs)\n"
    "refreshes once per P samples — a zero-order hold on the gain that\n"
    "amortises the transcendentals on a sample-rate hot loop, the streaming\n"
    "analogue of dp_agc_steps()' decimation. dp_agc_steps() is the faster\n"
    "block equivalent; neither is bit-identical to the P == 1 loop once\n"
    "decimated, but both converge to the same steady state.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    Complex input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "complex\n"
    "    Gained, clipped output sample x * 10^(gain_db/20) with each\n"
    "    component independently clamped to +/-10^(clip_db/20).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.agc import AGC\n"
    ">>> agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)\n"
    ">>> agc.step(1.0+0.0j)   # unity gain at start, 0 dB in = 0 dB out\n"
    "(1+0j)\n"
    ">>> agc.gain_db           # loop already advanced from 0 dB\n"
    "0.0\n"
    ">>> agc2 = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)\n"
    ">>> agc2.step(4.0+0.0j)  # 12 dB loud; first sample at unity gain\n"
    "(4+0j)\n"
    ">>> round(agc2.gain_db, 6)  # loop starts driving gain negative\n"
    "-0.024276\n"
    "\n" },
  { "steps", (PyCFunction)(void *)AGC_steps, METH_VARARGS | METH_KEYWORDS,
    "steps(x[, out]) -> ndarray\n"
    "\n"
    "Process a block of complex samples through the decimated AGC loop.\n"
    "Splits the input into chunks of decim samples. Within each chunk the\n"
    "gain is linearly interpolated from the previous chunk's end value to\n"
    "the new loop-filter output (a first-order hold) so there is no\n"
    "inter-chunk gain staircase. The detector and loop filter run once per\n"
    "chunk on the chunk's mean power — O(n/decim) control-loop work versus\n"
    "O(n) for dp_agc_step(). The output array may alias the input\n"
    "(in-place).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.agc import AGC\n"
    ">>> import numpy as np\n"
    ">>> agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)\n"
    ">>> _ = agc.steps(np.full(1000, 4.0+0.0j, dtype=np.complex64))\n"
    ">>> round(agc.gain_db, 1)   # gain converged to -12 dB\n"
    "-12.0\n"
    ">>> x = np.full(8, 4.0+0.0j, dtype=np.complex64)\n"
    ">>> y = agc.steps(x)\n"
    ">>> y.shape, y.dtype\n"
    "((8,), dtype('complex64'))\n"
    ">>> [round(abs(v)**2, 2) for v in y.tolist()]  # output power ~1.0\n"
    "[1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0]\n"
    "\n" },

  { "set_telemetry", (PyCFunction)(void *)AGCObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the AGC's probes\n"
    "on it. Registers two probes, both recorded once per gain-update event\n"
    "and further thinned by decim:\n"
    "\n"
    "- \"<prefix>.gain_db\" — the loop-filter integrator, i.e. the gain the\n"
    "  loop is commanding, in dB.\n"
    "- \"<prefix>.level_db\" — the level the power detector measures,\n"
    "  `10*log10(p_avg)`, in dB. This is the loop's *input*: the integrator\n"
    "  drives `ref_db - level_db` to zero, so level_db is the\n"
    "  zero-referenced settling indicator. Reading it says whether the loop\n"
    "  has converged without knowing the true input level, which gain_db\n"
    "  alone cannot — gain_db settles to an offset that depends on how loud\n"
    "  the signal happens to be.\n"
    "\n"
    "The pair is emitted from one update, with level_db being the belief\n"
    "that update was answering (measured before the correction is applied).\n"
    "Passing NULL detaches (probe sites revert to their single-branch\n"
    "disabled cost); re-attaching after a reset is idempotent (same name ->\n"
    "same probe id). Setup path, never hot: call before the producer thread\n"
    "starts stepping, and keep every object attached to one context on that\n"
    "one thread (the ring is SPSC — see dp_tlm/dp_tlm_core.h). The context\n"
    "is borrowed, not owned: it must outlive the attachment.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"agc\" or \"rx.agc\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th gain update; >= 1.\n"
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
    ">>> from doppler.agc import AGC\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)\n"
    ">>> agc.set_telemetry(tlm, \"agc\")\n"
    ">>> sorted(tlm.probe_names)\n"
    "['agc.gain_db', 'agc.level_db']\n"
    ">>> x = (0.5 + 0j) * np.ones(4096, dtype=np.complex64)\n"
    ">>> _ = agc.steps(x)\n"
    ">>> recs = tlm.read()      # both probes, per decim-chunk update\n"
    ">>> gain = recs[recs[\"probe\"] == "
    "tlm.probe_id(\"agc.gain_db\")][\"value\"]\n"
    ">>> lvl = recs[recs[\"probe\"] == "
    "tlm.probe_id(\"agc.level_db\")][\"value\"]\n"
    ">>> len(gain) == len(lvl) == 4096 // agc.decim\n"
    "True\n"
    ">>> round(float(gain[-1]), 1)   # -6 dB input, 0 dB ref -> +6 dB gain\n"
    "6.0\n"
    ">>> round(float(lvl[-1]), 1)    # settled: measured level == ref\n"
    "0.0\n" },
  { "state_bytes", (PyCFunction)AGCObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the AGC has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)AGCObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the AGC has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)AGCObj_set_state, METH_O,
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
    "``RuntimeError`` if the AGC has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)AGCObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)AGCObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a AGC be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "AGC\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)AGCObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the AGC.\n"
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

static PyTypeObject AGCObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.agc.AGC",
  .tp_basicsize                           = sizeof (AGCObject),
  .tp_dealloc                             = (destructor)AGCObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Construct a log-domain feedback AGC and return its heap state. The loop\n"
    "integrator starts at 0 dB (unity gain) and the power detector p_avg is\n"
    "pre-seeded to 10^(ref_db/10) linear, so the first block of on-target\n"
    "samples produces no transient. Three parameters tune the closed-loop\n"
    "behaviour: ref_db sets the target, loop_bw sets the convergence speed, "
    "and\n"
    "alpha sets the detector smoothing.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ref_db : float, default 0.0\n"
    "    Target output power in dB (e.g. 0.0 for unity power).\n"
    "loop_bw : float, default 0.0025\n"
    "    Loop noise bandwidth in cycles/sample. The FILTER's time constant "
    "is\n"
    "    1/(4*loop_bw) samples; the object settles more slowly than that on "
    "a\n"
    "    quiet input, because the detector is inside the loop and measures "
    "in\n"
    "    power (see the Linear-in-dB note above — measured 1.7x to 2.2x at "
    "-40\n"
    "    dB in, worse at small alpha). Treat 1/(4*loop_bw) as a floor on\n"
    "    settling, not an estimate of it. Smaller values are slower and\n"
    "    smoother. With dp_agc_steps(), the pairing rule is 4*decim*loop_bw "
    "<=\n"
    "    0.05 — see \"Choosing decim\".\n"
    "alpha : float, default 0.05\n"
    "    Power-detector EMA coefficient in (0, 1]; smaller values smooth "
    "harder\n"
    "    but react slower to envelope changes.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.agc import AGC\n"
    ">>> agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)\n"
    ">>> agc.ref_db, agc.loop_bw, agc.alpha\n"
    "(0.0, 0.0025, 0.05)\n"
    ">>> agc.gain_db, agc.applied_gain_db\n"
    "(0.0, 0.0)\n"
    ">>> agc.decim, agc.clip_db\n"
    "(8, 120.0)\n",
  .tp_methods = AGCObj_methods,
  .tp_getset  = AGC_getset,
  .tp_new     = AGCObj_new,
  .tp_init    = (initproc)AGCObj_init,
};
