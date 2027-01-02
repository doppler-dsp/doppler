/* jm:generated track_ext_ratesync.c */
/*
 * track_ext_ratesync.c — RateSync type for the track module.
 *
 * Included by track_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in track_ext_ratesync_extra.c.
 * Do NOT compile this file directly — only track_ext.c is compiled.
 */
/* ======================================================== */
/* RateSyncObject — wraps dp_ratesync_state_t *       */
/* ======================================================== */

#include "doppler/ratesync/ratesync_core.h"

typedef struct
{
  PyObject_HEAD dp_ratesync_state_t *handle;
  dp_ratesync_state_t *_jm_parked;        /* gh-2187: freed by tp_dealloc */
  jm_inflight_t        _jm_inflight;      /* gh-2272: GIL-free calls running */
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} RateSyncObject;

static void
RateSyncObj_dealloc (RateSyncObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_ratesync_destroy (self->handle);
  if (self->_jm_parked)
    dp_ratesync_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
RateSyncObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  RateSyncObject *self = (RateSyncObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
RateSyncObj_init (RateSyncObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "sps",        "pulse", "beta", "span", "m",
                             "num_phases", "bn",    "zeta", "ted",  NULL };
  double       sps       = 4.0;
  const char  *pulse_str = "rrc";
  double       beta      = 0.35;
  PyObject    *span_obj  = NULL;
  unsigned long long span_raw       = 8;
  PyObject          *m_obj          = NULL;
  unsigned long long m_raw          = 2;
  PyObject          *num_phases_obj = NULL;
  unsigned long long num_phases_raw = 1024;
  double             bn             = 0.01;
  double             zeta           = 0.707;
  const char        *ted_str        = "gardner";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dsdOOOdds", kwlist, &sps,
                                    &pulse_str, &beta, &span_obj, &m_obj,
                                    &num_phases_obj, &bn, &zeta, &ted_str))
    return -1;
  int pulse = 0;
  if (strcmp (pulse_str, "iandd") == 0)
    pulse = 0;
  else if (strcmp (pulse_str, "rrc") == 0)
    pulse = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "pulse must be one of \"iandd\", \"rrc\", got '%s'",
                    pulse_str);
      return -1;
    }
  if (span_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (span_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      span_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((span_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || span_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "span: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t span = (size_t)span_raw;
  if (m_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (m_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      m_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((m_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || m_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "m: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t m = (size_t)m_raw;
  if (num_phases_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (num_phases_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      num_phases_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((num_phases_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || num_phases_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "num_phases: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t num_phases = (size_t)num_phases_raw;
  int    ted        = 0;
  if (strcmp (ted_str, "gardner") == 0)
    ted = 0;
  else if (strcmp (ted_str, "dttl") == 0)
    ted = 1;
  else if (strcmp (ted_str, "dttl_inphase") == 0)
    ted = 2;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "ted must be one of \"gardner\", \"dttl\", "
                    "\"dttl_inphase\", got '%s'",
                    ted_str);
      return -1;
    }
  self->handle = dp_ratesync_create (sps, pulse, beta, span, m, num_phases, bn,
                                     zeta, ted);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "RateSync: invalid parameter (need sps >= m, 0 <= "
                       "beta <= 1, span >= 1, m even in [2, 8], num_phases a "
                       "power of two >= 2, bn >= 0 and zeta > 0 both finite, "
                       "whose loop gains come out finite)");
      return -1;
    }
  return 0;
}

/* String-enum tables — order is the C int (the [[enum]] SSOT). */
static const char *const _enum_8_RateSync_ratesync_lifecycle[] = {
  "acquiring",
  "tracking",
  "coasting",
  NULL,
};
static const int _enumval_8_RateSync_ratesync_lifecycle[] = {
  DP_RATESYNC_ACQUIRING,
  DP_RATESYNC_TRACKING,
  DP_RATESYNC_COASTING,
};
static inline const char *
_enumstr_8_RateSync_ratesync_lifecycle (long v)
{
  for (int j = 0; j < 3; j++)
    if (_enumval_8_RateSync_ratesync_lifecycle[j] == v)
      return _enum_8_RateSync_ratesync_lifecycle[j];
  return NULL;
}

static PyObject *
RateSyncObj_steps_max_out (RateSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_ratesync_steps_max_out (self->handle));
}

static PyObject *
RateSyncObj_steps (RateSyncObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
          return NULL;
        }
      size_t _omax    = dp_ratesync_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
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
        n_out = dp_ratesync_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "RateSync.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_ratesync_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "RateSync.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_ratesync_steps (_jm_h, x, x_len, _d0, _cap);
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
      PyErr_Format (PyExc_RuntimeError,
                    "RateSync.steps: wrote %zu elements into a buffer of %zu",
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
RateSyncObj_set_telemetry (RateSyncObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  int _rc = dp_ratesync_set_telemetry (self->handle, tlm, prefix, decim);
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
RateSyncObj_configure (RateSyncObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "bn", "zeta", NULL };
  double       bn        = 0.0;
  double       zeta      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &bn, &zeta))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  int _rc = dp_ratesync_configure (self->handle, bn, zeta);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "RateSync: (bn, zeta) is outside the loop filter's "
                    "domain (need bn >= 0 and zeta > 0, both finite, whose "
                    "loop gains come out finite)",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
RateSyncObj_configure_lock_raw (RateSyncObject *self, PyObject *args,
                                PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "avgs", "up_thresh", "down_thresh", "n_up", "n_down", NULL };
  PyObject          *avgs_obj    = NULL;
  unsigned long long avgs_raw    = 0ULL;
  double             up_thresh   = 0.0;
  double             down_thresh = 0.0;
  long long          n_up_raw    = 0LL;
  long long          n_down_raw  = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OddLL", _kwlist, &avgs_obj,
                                    &up_thresh, &down_thresh, &n_up_raw,
                                    &n_down_raw))
    return NULL;
  if (avgs_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (avgs_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      avgs_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((avgs_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || avgs_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "avgs: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t avgs = (size_t)avgs_raw;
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
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  dp_ratesync_configure_lock_raw (self->handle, avgs, up_thresh, down_thresh,
                                  n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
RateSyncObj_configure_acquisition (RateSyncObject *self, PyObject *args,
                                   PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  static char       *_kwlist[]   = { "symbols", "quality", NULL };
  PyObject          *symbols_obj = NULL;
  unsigned long long symbols_raw = 0ULL;
  double             quality     = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od", _kwlist, &symbols_obj,
                                    &quality))
    return NULL;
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
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  int _rc = dp_ratesync_configure_acquisition (self->handle, symbols, quality);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "RateSync: acquisition needs sps >= 4 and 0 < quality < "
                    "1",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
RateSyncObj_seed (RateSyncObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "eye", "rate", NULL };
  double       eye       = 0.0;
  double       rate      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d|d", _kwlist, &eye, &rate))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  int _rc = dp_ratesync_seed (self->handle, eye, rate);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "RateSync: seed needs a finite eye and |rate| < 0.5",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
RateSyncObj_reset (RateSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  dp_ratesync_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
RateSyncObj_state_bytes (RateSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_ratesync_state_bytes (self->handle));
}

static PyObject *
RateSyncObj_get_state (RateSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  size_t    _n = dp_ratesync_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_ratesync_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
RateSyncObj_set_state (RateSyncObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_ratesync_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_ratesync_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
RateSync_getprop_settle_time (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_settle_time (self->handle));
}
static PyObject *
RateSync_getprop_bn (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_bn (self->handle));
}
static int
RateSync_setprop_bn (RateSyncObject *self, PyObject *value,
                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return -1;
    }
  int _rc = dp_ratesync_set_bn (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "RateSync: bn is outside the loop filter's domain (need "
                    "bn >= 0, finite, whose loop gains come out finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
RateSync_getprop_timing_error (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_timing_error (self->handle));
}
static PyObject *
RateSync_getprop_rate (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_rate (self->handle));
}
static PyObject *
RateSync_getprop_ctrl (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_ctrl (self->handle));
}
static PyObject *
RateSync_getprop_lock_stat (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_lock_stat (self->handle));
}
static PyObject *
RateSync_getprop_lock_interval (RateSyncObject *self,
                                void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_ratesync_get_lock_interval (self->handle));
}
static PyObject *
RateSync_getprop_locked (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_ratesync_get_locked (self->handle)));
}
static PyObject *
RateSync_getprop_presence (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_ratesync_get_presence (self->handle));
}
static int
RateSync_setprop_presence (RateSyncObject *self, PyObject *value,
                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return -1;
    }
  int v = 0;
  if (!PyArg_Parse (value, "i", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return -1;
    }
  dp_ratesync_set_presence (self->handle, v);
  return 0;
}
static PyObject *
RateSync_getprop_valid (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_ratesync_get_valid (self->handle)));
}
static PyObject *
RateSync_getprop_lifecycle (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  long        _v = (long)(self->handle->loop.state);
  const char *_s = _enumstr_8_RateSync_ratesync_lifecycle (_v);
  if (!_s)
    {
      PyErr_Format (
          PyExc_ValueError,
          "lifecycle holds ratesync_lifecycle value %ld, which is none of"
          " its choices",
          _v);
      return NULL;
    }
  return PyUnicode_FromString (_s);
}
static PyObject *
RateSync_getprop_clipped (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_ratesync_get_clipped (self->handle)));
}
static PyObject *
RateSync_getprop__capsule (RateSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "RateSync is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds RateSync, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->loop.lock),
                          "doppler.detection.lockdet", (PyObject *)self);
}

static PyGetSetDef RateSync_getset[] = {
  { "settle_time", (getter)RateSync_getprop_settle_time, NULL,
    "Symbols emitted before the timing has settled: where a steady-state "
    "measurement of the output may start.\n",
    NULL },
  { "bn", (getter)RateSync_getprop_bn, (setter)RateSync_setprop_bn,
    "Timing-loop noise bandwidth, normalised to the symbol rate. Writing\n"
    "it re-derives the loop gains at the damping already in use, exactly as\n"
    "configure() does.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_ratesync_set_bn`` refuses the value by\n"
    "    returning non-zero. The exception message is ``RateSync: bn is\n"
    "    outside the loop filter's domain (need bn >= 0, finite, whose loop\n"
    "    gains come out finite)``, with the return code appended.\n",
    NULL },
  { "timing_error", (getter)RateSync_getprop_timing_error, NULL,
    "Last normalised TED error — the loop stress.\n", NULL },
  { "rate", (getter)RateSync_getprop_rate, NULL,
    "Smoothed tracked samples per symbol. Departs from the nominal `sps` by "
    "exactly the sample-clock offset being tracked, so it is the estimator a "
    "rate-disciplining caller reads.\n",
    NULL },
  { "ctrl", (getter)RateSync_getprop_ctrl, NULL,
    "Current per-input rate deviation steering the terminal stage's "
    "accumulator.\n",
    NULL },
  { "lock_stat", (getter)RateSync_getprop_lock_stat, NULL,
    "Last block-averaged lock statistic: "
    "mean(2*(|on-time|^2-|mid|^2)/(|on-time|^2+|mid|^2)) over the configured "
    "avgs looks. This, not an error-vector magnitude, is the honest lock "
    "indicator -- a single cycle slip during acquisition drags a windowed EVM "
    "by 20 dB while the eye stays wide open at +0.75.\n",
    NULL },
  { "lock_interval", (getter)RateSync_getprop_lock_interval, NULL,
    "Input samples between two decisions of the lock.\n", NULL },
  { "locked", (getter)RateSync_getprop_locked, NULL,
    "Current timing-lock decision: True after the verify count of consecutive "
    "above-threshold decisions, False again after the drop count of "
    "consecutive below-threshold ones.\n",
    NULL },
  { "presence", (getter)RateSync_getprop_presence,
    (setter)RateSync_setprop_presence,
    "The presence input: is the signal known to be there by evidence other "
    "than the symbol lock (a code lock and a carrier lock, in a DSSS "
    "receiver)? It decides where a lost symbol lock goes: coasting at the "
    "held rate with it, acquiring from a zero rate without. Lowering it "
    "during a coast ends the coast in acquiring. Non-zero is present, and it "
    "reads back as set; 0 after create or reset.\n",
    NULL },
  { "valid", (getter)RateSync_getprop_valid, NULL,
    "Is the symbol just emitted valid: the loop tracking, no seed in progress "
    "and the lock declared. With no acquisition configured it is `locked`.\n",
    NULL },
  { "lifecycle", (getter)RateSync_getprop_lifecycle, NULL,
    "Where the timing loop is, by name: \"acquiring\" (the loop open, the "
    "estimator running), \"tracking\" (the loop closed) or \"coasting\" (the "
    "loop held at its rate, the estimator running). Always \"tracking\" with "
    "no acquisition configured.\n",
    NULL },
  { "clipped", (getter)RateSync_getprop_clipped, NULL,
    "True if the cascade's CIC stage has clipped its input since the last "
    "reset(). A CIC bounds its input to its full scale (4.0 as built) and "
    "clips silently at and past that, which no timing metric reveals -- an "
    "overdriven front end degrades EVM by 25 dB with a perfectly healthy "
    "lock. Always False when the plan contains no CIC stage.\n",
    NULL },
  { "_capsule", (getter)RateSync_getprop__capsule, NULL,
    "This object's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
RateSyncObj_destroy (RateSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      /* gh-2187: the capsule this object lent points into the
         state; the free waits for tp_dealloc, and every method
         refuses from here on. */
      self->_jm_parked = self->handle;
      self->handle     = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
RateSyncObj_enter (RateSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
RateSyncObj_exit (RateSyncObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      /* gh-2187: the capsule this object lent points into the
         state; the free waits for tp_dealloc, and every method
         refuses from here on. */
      self->_jm_parked = self->handle;
      self->handle     = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef RateSyncObj_methods[] = {

  { "steps", (PyCFunction)(void *)RateSyncObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Recover symbols from an oversampled cf32 baseband block. The owned "
    "RateConverter's terminal stage IS the matched filter, and the polyphase "
    "arm its accumulator selects IS the fractional timing delay, so one dot "
    "product does the rate conversion, the matched filtering and the "
    "interpolation. Every m-th output is an on-time strobe and the output m/2 "
    "back is the transition gate; a Gardner or DTTL detector drives a PI loop "
    "that steers the terminal stage's control port. State carries across "
    "calls, so contiguous blocks give the same symbols as one large block.\n"
    "\n"
    "dp_ratesync_step() in a loop, with the TED specialised per detector;\n"
    "state carries across calls, so contiguous blocks give the same symbols\n"
    "as one large block.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Recovered symbols.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Symbols written to out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import RateSync\n"
    ">>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,\n"
    "...                 1.0, -1.0)\n"
    ">>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)  # 8 samp/sym\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.01)\n"
    ">>> y = rs.steps(x)             # one symbol per transmitted symbol\n"
    ">>> round(rs.rate, 2)           # tracked samples per symbol\n"
    "8.0\n"
    ">>> bool(rs.lock_stat > 0.55)   # the timing loop has locked\n"
    "True\n" },
  { "steps_max_out", (PyCFunction)RateSyncObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Output-buffer hint for the generated binding; 0 means \"the input\n"
    "length is already a safe bound\" — with `sps >= m >= 2` a block can\n"
    "never yield more symbols than it has samples (mirrors symsync).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0.\n" },
  { "set_telemetry", (PyCFunction)(void *)RateSyncObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the probes.\n"
    "\n"
    "Registers eight probes, emitted once per recovered symbol and further\n"
    "thinned by decim: \"<prefix>.e\" (normalised TED error), "
    "\"<prefix>.ctrl\"\n"
    "(the per-input control steering the strobe), \"<prefix>.rate\" (tracked\n"
    "samples/symbol), \"<prefix>.lock\" (last block-averaged lock_signal),\n"
    "\"<prefix>.locked\" (0/1), \"<prefix>.mu\" (the timing NCO's fractional\n"
    "phase — see dp_resamp_get_ctrl_acc()), \"<prefix>.prop\" (the loop\n"
    "filter's proportional term, kp times `e`) and \"<prefix>.integ\" (its\n"
    "integrator). Passing NULL detaches.\n"
    "\n"
    "A record's `n` is the input sample whose push brought the symbol out,\n"
    "whatever blocks the input came in: when it was observed. Behind a\n"
    "decimation by D that is up to D - 1 inputs after the timing NCO\n"
    "strobed; the symbol's center is dp_RateConverter_get_group_delay()\n"
    "inputs before the strobe. The probes are on the enable\n"
    "\"<prefix>.symbol\", numbered from the attach, and from a reset or a\n"
    "restored state on. \"<prefix>.locked\" is a flag and is recorded when "
    "it\n"
    "changes, not at every symbol (dp_tlm_probe_state()). Setup path, never\n"
    "hot: the context is borrowed and must outlive the attachment (SPSC\n"
    "rules in dp_tlm/dp_tlm_core.h).\n"
    "\n"
    "The three form one readable picture of the loop: `e` is what the\n"
    "detector saw, `ctrl` is what the filter did about it, and `mu` is where\n"
    "the sampling instant ended up as a result — the only one of the three\n"
    "that is a physical position rather than a correction.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"sync\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th symbol; >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_telemetry failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import RateSync\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 14)\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.01)\n"
    ">>> rs.set_telemetry(tlm, \"sync\")   # register the eight timing "
    "probes\n"
    ">>> tlm.probe_count\n"
    "8\n"
    ">>> \"sync.rate\" in tlm.probe_names   # tracked samples/symbol\n"
    "True\n" },
  { "configure", (PyCFunction)(void *)RateSyncObj_configure,
    METH_VARARGS | METH_KEYWORDS,
    "configure(bn, zeta) -> None\n"
    "\n"
    "Recompute the loop gains for a new (bn, zeta); preserve the timing "
    "estimate. Raises ValueError, changing nothing, when (bn, zeta) is "
    "outside the loop filter's domain: bn >= 0 and zeta > 0, both finite, "
    "with finite gains.\n"
    "\n"
    "Only the PI coefficients change; the integrator, and therefore the\n"
    "tracked rate and the lock, carries through untouched. Use it to narrow\n"
    "the loop after acquisition (a wide bn pulls in fast, a narrow one\n"
    "tracks with less jitter) without forcing a re-acquire.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bn : float\n"
    "    Loop noise bandwidth, normalised to the symbol rate.\n"
    "zeta : float\n"
    "    Damping factor (1.0 = critical; 0.707 usual).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``RateSync: (bn, zeta) is outside the loop filter's domain (need bn\n"
    "    >= 0 and zeta > 0, both finite, whose loop gains come out\n"
    "    finite)``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import RateSync\n"
    ">>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,\n"
    "...                 1.0, -1.0)\n"
    ">>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)  # 8 samp/sym\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.01)\n"
    ">>> _ = rs.steps(x)              # acquire and lock\n"
    ">>> rs.locked\n"
    "True\n"
    ">>> rs.configure(0.002, 0.707)   # narrow the loop; lock is kept\n"
    ">>> round(rs.bn, 3)\n"
    "0.002\n"
    ">>> rs.locked\n"
    "True\n" },
  { "configure_lock_raw", (PyCFunction)(void *)RateSyncObj_configure_lock_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock_raw(avgs, up_thresh, down_thresh, n_up, n_down) -> None\n"
    "\n"
    "Direct control of the lock detector's geometry: an explicit non-coherent "
    "block size (avgs), a split declare/drop threshold pair on lock_stat "
    "(level hysteresis), and both verify counts (time hysteresis) "
    "independently. Re-tuning clears the in-flight block sum and drops the "
    "lock so the next decision uses only looks gathered under the new config. "
    "The (pfa, pd) sizing entry point symsync exposes is deliberately not "
    "mirrored here: its constants were calibrated against symsync's own "
    "geometry by Monte Carlo, and re-exposing the formula for a different "
    "front end without repeating that validation would assert a calibration "
    "nobody measured.\n"
    "\n"
    "The block size (avgs), a split declare/drop threshold pair on lock_stat\n"
    "(level hysteresis) and both verify counts (time hysteresis). Re-tuning\n"
    "clears the in-flight block sum and drops the lock, so the next decision\n"
    "uses only looks gathered under the new config.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "avgs : int\n"
    "    Looks per decision; clamped >= 1. A look is a symbol, or with\n"
    "    \"dttl_inphase\" a symbol whose sign differs from the last one's.\n"
    "up_thresh : float\n"
    "    Declare threshold on lock_stat.\n"
    "down_thresh : float\n"
    "    Drop threshold; <= up_thresh for level hysteresis.\n"
    "n_up : int\n"
    "    Consecutive above-threshold decisions to declare.\n"
    "n_down : int\n"
    "    Consecutive below-threshold decisions to drop.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import RateSync\n"
    ">>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,\n"
    "...                 1.0, -1.0)\n"
    ">>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.01)\n"
    ">>> _ = rs.steps(x)\n"
    ">>> rs.locked\n"
    "True\n"
    ">>> rs.configure_lock_raw(64, 0.5, 0.4, 2, 4)  # drops the lock\n"
    ">>> rs.locked\n"
    "False\n"
    ">>> rs.lock_stat                 # the in-flight block was cleared\n"
    "0.0\n" },
  { "configure_acquisition",
    (PyCFunction)(void *)RateSyncObj_configure_acquisition,
    METH_VARARGS | METH_KEYWORDS,
    "configure_acquisition(symbols, quality) -> None\n"
    "\n"
    "Turn the built-in acquisition on (symbols > 0) or off (0). On, the "
    "object estimates the symbol timing feedforward over `symbols` symbols on "
    "a matched filter of its own, repeats until an estimate's quality is "
    "`quality` or more, and seeds the loop with it, so the time to a closed "
    "loop is a count. A declared lock that drops starts it again. Raises "
    "ValueError, changing nothing, for a quality outside (0, 1) or an sps "
    "under 4.\n"
    "\n"
    "On, the object starts by estimating: a feedforward timing estimate over\n"
    "symbols symbols on a matched filter of its own\n"
    "(dp_timing_est_create_matched()), repeated until one has a quality of\n"
    "quality or more, then handed to the loop as a seed. The loop closes on\n"
    "it, so the time to a closed loop is a count: the estimator's lead-in,\n"
    "then symbols symbols an attempt. A declared lock that drops starts it\n"
    "again (dp_ratesync_set_presence() says from which rate).\n"
    "dp_ratesync_get_settle_time() counts one attempt.\n"
    "\n"
    "Both figures are the caller's. The block's length sets the estimate's\n"
    "error and the threshold its false-alarm probability, and neither has a\n"
    "derived default yet: the estimator's validation report\n"
    "(`src/doppler/estimation/tests/validation/timing_est/results.md`) gives\n"
    "the error and the pass rate against both.\n"
    "\n"
    "If the lock is not declared when this is called the loop is put in\n"
    "acquiring at once. Off (symbols 0), the loop is in tracking and stays\n"
    "there, which is the object as it was built.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "symbols : int\n"
    "    Symbols an attempt estimates over; 0 turns it off.\n"
    "quality : float\n"
    "    The estimate's `quality` at or above which it seeds; over 0 and\n"
    "    under 1. Ignored when symbols is 0.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``RateSync: acquisition needs sps >= 4 and 0 < quality < 1``, with\n"
    "    the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import RateSync\n"
    ">>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,\n"
    "...                 1.0, -1.0)\n"
    ">>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.01)\n"
    ">>> rs.configure_acquisition(128, 0.05)\n"
    ">>> rs.lifecycle\n"
    "'acquiring'\n"
    ">>> y = rs.steps(x)\n"
    ">>> rs.lifecycle, rs.valid\n"
    "('tracking', True)\n" },
  { "seed", (PyCFunction)(void *)RateSyncObj_seed,
    METH_VARARGS | METH_KEYWORDS,
    "seed(eye, rate) -> None\n"
    "\n"
    "Seed the loop from a timing the caller already has: `eye` is an eye "
    "center on the input's timeline, in samples since create or reset (any "
    "one of them, past or future), and `rate` the symbol clock's offset to "
    "start from, sps / true_sps - 1. The loop closes on it. Raises "
    "ValueError, changing nothing, for a non-finite eye or a rate of "
    "magnitude 0.5 or more.\n"
    "\n"
    "eye is an eye center on the input's timeline: the index, counted from\n"
    "create or reset and not whole, of a sample instant where a symbol is to\n"
    "be read. Other eye centers are whole symbols either side, so any one of\n"
    "them will do, past or future. The object finds how far the terminal\n"
    "stage's next output is from one (the stage's accumulator and the\n"
    "cascade's group delay say where that output reads) and seeds the loop\n"
    "with it, dp_ratesync_loop_seed(). The built-in acquisition makes this\n"
    "call with its estimate.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "eye : float\n"
    "    An eye center, input samples since create or reset.\n"
    "rate : float, default 0.0\n"
    "    The symbol clock's offset to start the loop's rate state from,\n"
    "    symbols a symbol: `sps / true_sps - 1`, 0 for the nominal clock.\n"
    "    Magnitude under 0.5.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``RateSync: seed needs a finite eye and |rate| < 0.5``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import RateSync\n"
    ">>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,\n"
    "...                 1.0, -1.0)\n"
    ">>> x = np.repeat(syms, 8)[5:].astype(np.complex64)  # edges at 3, 11, "
    "...\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.0)  # does not "
    "steer\n"
    ">>> rs.seed(6.5)                         # a symbol's center\n"
    ">>> v = np.array(rs.steps(x)).real[4:-4]\n"
    ">>> bool(np.mean(np.abs(v)) ** 2 / np.mean(v ** 2) > 0.99)  # in the "
    "eye\n"
    "True\n" },
  { "reset", (PyCFunction)RateSyncObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the timing loop, the cascade's filter memories, the strobe ring "
    "and the prime countdown.\n"
    "\n"
    "Configuration (sps, pulse, bank, bn, zeta, ted, lock geometry) is kept;\n"
    "only the running state is cleared, so a re-run of the same stream from\n"
    "a reset object reproduces its first-run symbols bit for bit.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import RateSync\n"
    ">>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,\n"
    "...                 1.0, -1.0)\n"
    ">>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)\n"
    ">>> rs = RateSync(sps=8.0, pulse=\"iandd\", m=4, bn=0.01)\n"
    ">>> first = np.array(rs.steps(x))\n"
    ">>> rs.reset()\n"
    ">>> rs.ctrl, rs.locked           # back to the post-create state\n"
    "(0.0, False)\n"
    ">>> bool(np.array_equal(first, np.array(rs.steps(x))))  # reproducible\n"
    "True\n" },
  { "state_bytes", (PyCFunction)RateSyncObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the RateSync has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)RateSyncObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the RateSync has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)RateSyncObj_set_state, METH_O,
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
    "``RuntimeError`` if the RateSync has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)RateSyncObj_destroy, METH_NOARGS,
    "Close the object; the memory goes with its last user.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this, or use the object as a context manager,\n"
    "to end its use at a definite point.\n"
    "\n"
    "A consumer this object's ``_capsule`` was handed to may still hold its\n"
    "pointer, and keeps this object alive while it does: the memory is freed\n"
    "when the last of them, and this object, are gone, not here (gh-2346).\n"
    "Idempotent: calling it again does nothing. Every other method raises\n"
    "``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)RateSyncObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a RateSync be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateSync\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)RateSyncObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the RateSync.\n"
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

static PyTypeObject RateSyncObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.track.RateSync",
  .tp_basicsize                           = sizeof (RateSyncObject),
  .tp_dealloc                             = (destructor)RateSyncObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a RateSync instance.\n"
    "\n"
    "Builds a `RateConverter(rate = m/sps, pulse, ..., pulse_sps = m)` with "
    "CIC\n"
    "droop compensation on — folded into the bank, so it costs six taps per "
    "arm\n"
    "and no extra stage, and is worth ~28 dB of EVM on any cascade that plans "
    "a\n"
    "CIC. See dp_RateConverter_create_matched().\n"
    "\n"
    "**The level axis is two-sided and it is not monotone**, so \"as long as "
    "it\n"
    "is not clipping\" is not a level check. Both ends cost EVM for one "
    "reason:\n"
    "the Gardner error carries an `A^2` factor, so the input level "
    "multiplies\n"
    "the loop gain and the level axis IS the `bn` axis — too hot tracks "
    "noisily,\n"
    "too cold has not settled. Measured, EVM is flat to within a few tenths "
    "of a\n"
    "dB either side of the contracted level and falls off sharply outside "
    "that,\n"
    "by well over 15 dB at twice amplitude and again at a quarter of it "
    "(report\n"
    "§2.6, regenerated every push).\n"
    "\n"
    "**Nothing here reports either end reliably.** Over-drive is reported "
    "only\n"
    "on the subset of plans that happen to contain a CIC:\n"
    "dp_ratesync_get_clipped() is a CIC quantiser flag, and whether the plan "
    "HAS\n"
    "a CIC is the planner's decision, not the caller's — a CIC-free cascade\n"
    "(which is what `sps = 8` plans) reads 0 however hard it is driven.\n"
    "Under-drive has no flag on any plan at all; that gap is tracked as "
    "gh-661.\n"
    "And `locked` is not a substitute for either: it answers \"is the eye "
    "open\",\n"
    "which even a badly mis-levelled loop eventually manages, so it declares\n"
    "lock while demodulating far worse. Judge the input level by measuring "
    "it,\n"
    "not by reading a flag off this object.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "sps : float, default 4.0\n"
    "    Nominal samples per symbol. Any double >= `m` -- 17.33389 is as "
    "valid\n"
    "    as 4, because the terminal stage's accumulator is a double and the "
    "loop\n"
    "    only has to steer the strobe. That is the real-world case whenever "
    "the\n"
    "    ADC clock is free-running against the symbol clock.\n"
    "pulse : Literal[\"iandd\", \"rrc\"], default \"rrc\"\n"
    "    Matched-filter pulse shape: \"rrc\" (root-raised cosine, roll-off "
    "`beta`)\n"
    "    or \"iandd\" (unit rectangle one symbol wide -- the matched filter "
    "for a\n"
    "    rectangular symbol, and exactly what an integrate-and-dump "
    "computes).\n"
    "    The rectangle needs far fewer taps, so an NRZ link's matched filter "
    "is\n"
    "    cheaper.\n"
    "    One of ``\"iandd\"``, ``\"rrc\"``.\n"
    "beta : float, default 0.35\n"
    "    RRC roll-off in `[0, 1]` (ignored for the rectangle).\n"
    "span : int, default 8\n"
    "    One-sided RRC span in symbols (ignored for the rectangle, whose "
    "support\n"
    "    is always one symbol).\n"
    "m : int, default 2\n"
    "    Terminal outputs per symbol: even, 2 <= m <= 8. Gardner needs a\n"
    "    transition gate half a symbol from the on-time strobe, which is why "
    "m\n"
    "    must be even and at least 2. The oversampled stream is a by-product "
    "of\n"
    "    the same dot products, not an extra cost. Both pulses lock at every "
    "m.\n"
    "    With pulse=\"iandd\" a small m costs EVM, not lock: on a noiseless "
    "NRZ\n"
    "    stream at 8 samples a symbol the error vector is largest at m=2,\n"
    "    smaller at m=4 and gone at m=6 and 8. The RRC reads the same at "
    "every\n"
    "    m.\n"
    "num_phases : int, default 1024\n"
    "    Matched-filter arms; a power of two. Sets the fractional-timing\n"
    "    resolution to 1/num_phases of an output period.\n"
    "bn : float, default 0.01\n"
    "    Loop noise bandwidth, normalised to the symbol rate, of the closed "
    "loop\n"
    "    given a unit-slope detector (see LoopFilter). The detector is\n"
    "    normalised by its own slope against the pulse, which makes the slope "
    "1\n"
    "    at UNIT symbol amplitude only: Gardner's goes as the amplitude "
    "squared\n"
    "    and DTTL's as the amplitude, so a quarter-amplitude stream runs a\n"
    "    Gardner loop at 1/16 of `bn`.\n"
    "zeta : float, default 0.707\n"
    "    Damping factor (1.0 = critical; 0.707 usual).\n"
    "ted : Literal[\"gardner\", \"dttl\", \"dttl_inphase\"], default "
    "\"gardner\"\n"
    "    Timing-error detector: \"gardner\" (blind, works for any "
    "constellation)\n"
    "    or \"dttl\" (decision-directed sign-sign Data Transition Tracking "
    "Loop;\n"
    "    lower self-noise near lock but degrades faster at low SNR. "
    "BPSK/QPSK\n"
    "    only -- invalid for 8PSK/QAM) or \"dttl_inphase\" (the DTTL on the "
    "real\n"
    "    rail alone, for BPSK whose carrier phase is already removed: about "
    "half\n"
    "    the DTTL's noise there, and blind to a signal on the imaginary "
    "rail).\n"
    "    One of ``\"gardner\"``, ``\"dttl\"``, ``\"dttl_inphase\"``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``RateSync: invalid\n"
    "    parameter (need sps >= m, 0 <= beta <= 1, span >= 1, m even in [2, "
    "8],\n"
    "    num_phases a power of two >= 2, bn >= 0 and zeta > 0 both finite, "
    "whose\n"
    "    loop gains come out finite)``.\n"
    "\n"
    "Notes\n"
    "-----\n"
    "The caller owns the input level Present **unit-amplitude symbols**. "
    "This\n"
    "object carries no AGC, and that is deliberate: a receiver composing it\n"
    "already levels in its own front-end cascade "
    "(dp_RateConverter_enable_agc(),\n"
    "one per receiver), so an AGC here would be a second one integrating "
    "against\n"
    "the first. The level to hit is not a tuned number — the TED normalises "
    "by\n"
    "its own construct-time slope, and that slope is computed for the "
    "reference\n"
    "the bank already defines, `10*log10(bank_e0 / bank_sps)`, which is ~0 "
    "dB\n"
    "because the bank normalises by its own pulse energy. See\n"
    "dp_RateConverter_agc_ref_db(), which is defined for any matched cascade\n"
    "whether or not an AGC is enabled.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.track import RateSync\n"
    ">>> obj = RateSync()\n",
  .tp_methods = RateSyncObj_methods,
  .tp_getset  = RateSync_getset,
  .tp_new     = RateSyncObj_new,
  .tp_init    = (initproc)RateSyncObj_init,
};
