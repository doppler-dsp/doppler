/* jm:generated track_ext_dll.c */
/*
 * track_ext_dll.c — Dll type for the track module.
 *
 * Included by track_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in track_ext_dll_extra.c.
 * Do NOT compile this file directly — only track_ext.c is compiled.
 */
/* ======================================================== */
/* DllObject — wraps dp_dll_state_t *       */
/* ======================================================== */

#include "doppler/dll/dll_core.h"

typedef struct
{
  PyObject_HEAD dp_dll_state_t *handle;
  dp_dll_state_t               *_jm_parked; /* gh-2187: freed by tp_dealloc */
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_jm_retain_set_telemetry_tlm;   /* keeps tlm's owner alive */
  PyObject *_jm_retain_set_steer_telemetry_tlm; /* keeps tlm's owner alive */
} DllObject;

static void
DllObj_dealloc (DllObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_dll_destroy (self->handle);
  if (self->_jm_parked)
    dp_dll_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_XDECREF (self->_jm_retain_set_steer_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DllObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DllObject *self = (DllObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DllObj_init (DllObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]     = { "code", "sps",     "init_chip", "bn",
                                      "zeta", "spacing", "segments",  NULL };
  PyObject          *code_obj     = NULL;
  double             sps          = 2.0;
  double             init_chip    = 0.0;
  double             bn           = 0.01;
  double             zeta         = 0.707;
  double             spacing      = 0.5;
  PyObject          *segments_obj = NULL;
  unsigned long long segments_raw = 1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|dddddO", kwlist, &code_obj,
                                    &sps, &init_chip, &bn, &zeta, &spacing,
                                    &segments_obj))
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
  size_t         segments = (size_t)segments_raw;
  PyArrayObject *code_arr
      = jm_array_arg (code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      return -1;
    }
  size_t code_len = (size_t)PyArray_SIZE (code_arr);
  self->handle
      = dp_dll_create ((const uint8_t *)PyArray_DATA (code_arr), code_len, sps,
                       init_chip, bn, zeta, spacing, segments);
  Py_DECREF (code_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Dll: invalid parameter (need a non-empty code, a "
                       "finite sps >= 1, segments >= 1, a finite init_chip, "
                       "bn >= 0 and zeta > 0 both finite, whose loop gains "
                       "come out finite, and 0 < spacing < len(code)/2)");
      return -1;
    }
  return 0;
}

static PyObject *
DllObj_steps_max_out (DllObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_dll_steps_max_out (self->handle, (size_t)x_len));
}

static PyObject *
DllObj_steps (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
          return NULL;
        }
      size_t _omax
          = dp_dll_steps_max_out (self->handle, (size_t)PyArray_SIZE (x_arr));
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
          PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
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
        n_out = dp_dll_steps (_jm_h, x, x_len, _ng0, _cap);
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
                        "Dll.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap
      = dp_dll_steps_max_out (self->handle, (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Dll.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_dll_steps (_jm_h, x, x_len, _d0, _cap);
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
                    "Dll.steps: wrote %zu elements into a buffer of %zu",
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
DllObj_set_telemetry (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  int _rc = dp_dll_set_telemetry (self->handle, tlm, prefix, decim);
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
DllObj_set_steer_telemetry (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  int _rc = dp_dll_set_steer_telemetry (self->handle, tlm, prefix, decim);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "set_steer_telemetry failed", (long long)_rc);
      return NULL;
    }
  /* retain: the kernel keeps `tlm`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (tlm_obj != Py_None)
    Py_INCREF (tlm_obj);
  Py_XSETREF (self->_jm_retain_set_steer_telemetry_tlm,
              tlm_obj != Py_None ? tlm_obj : NULL);
  Py_RETURN_NONE;
}

static PyObject *
DllObj_configure (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "bn", "zeta", NULL };
  double       bn        = 0.0;
  double       zeta      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &bn, &zeta))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  int _rc = dp_dll_configure (self->handle, bn, zeta);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "configure failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DllObj_set_rate_aid (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "rate_aid", NULL };
  double       rate_aid  = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &rate_aid))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  dp_dll_set_rate_aid (self->handle, rate_aid);
  Py_RETURN_NONE;
}

static PyObject *
DllObj_take_error_mean (DllObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  double y = dp_dll_take_error_mean (self->handle);
  return PyFloat_FromDouble (y);
}

static PyObject *
DllObj_set_code_phase (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "chips", NULL };
  double       chips     = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &chips))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  dp_dll_set_code_phase (self->handle, chips);
  Py_RETURN_NONE;
}

static PyObject *
DllObj_set_symbol_period (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  static char *_kwlist[]           = { "partials_per_symbol", NULL };
  double       partials_per_symbol = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist,
                                    &partials_per_symbol))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  int _rc = dp_dll_set_symbol_period (self->handle, partials_per_symbol);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "set_symbol_period failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DllObj_set_lock_verify (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  static char *_kwlist[]  = { "n_up", "n_down", NULL };
  long long    n_up_raw   = 0LL;
  long long    n_down_raw = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "LL", _kwlist, &n_up_raw,
                                    &n_down_raw))
    return NULL;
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
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  int _rc = dp_dll_set_lock_verify (self->handle, n_up, n_down);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_lock_verify failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DllObj_configure_lock (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  static char       *_kwlist[]   = { "pfa", "n_looks", "ref_snr_db", NULL };
  double             pfa         = 0.0;
  PyObject          *n_looks_obj = NULL;
  unsigned long long n_looks_raw = 0ULL;
  double             ref_snr_db  = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dO|d", _kwlist, &pfa,
                                    &n_looks_obj, &ref_snr_db))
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
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  int _rc = dp_dll_configure_lock (self->handle, pfa, n_looks, ref_snr_db);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "configure_lock failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DllObj_configure_lock_raw (DllObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  dp_dll_configure_lock_raw (self->handle, up_thresh, down_thresh, n_looks,
                             alpha, n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
DllObj_reset (DllObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  dp_dll_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DllObj_state_bytes (DllObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_dll_state_bytes (self->handle));
}

static PyObject *
DllObj_get_state (DllObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  size_t    _n = dp_dll_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_dll_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
DllObj_set_state (DllObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_dll_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_dll_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Dll_getprop_bn (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_bn (self->handle));
}
static int
Dll_setprop_bn (DllObject *self, PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return -1;
    }
  int _rc = dp_dll_set_bn (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Dll: bn is outside the loop filter's domain (need bn >= "
                    "0, finite, whose loop gains come out finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Dll_getprop_code_phase (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_code_phase (self->handle));
}
static PyObject *
Dll_getprop_code_rate (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_code_rate (self->handle));
}
static PyObject *
Dll_getprop_last_error (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_last_error (self->handle));
}
static PyObject *
Dll_getprop_segments (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dll_get_segments (self->handle));
}
static PyObject *
Dll_getprop_symbol_window (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dll_get_symbol_window (self->handle));
}
static PyObject *
Dll_getprop_locked (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_dll_get_locked (self->handle)));
}
static PyObject *
Dll_getprop_lock_stat (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_lock_stat (self->handle));
}
static PyObject *
Dll_getprop_lock_interval (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_lock_interval (self->handle));
}
static PyObject *
Dll_getprop_noise_est (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_dll_get_noise_est (self->handle));
}
static PyObject *
Dll_getprop__capsule (DllObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Dll is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds Dll, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->lock),
                          "doppler.detection.lockdet", (PyObject *)self);
}

static PyGetSetDef Dll_getset[] = {
  { "bn", (getter)Dll_getprop_bn, (setter)Dll_setprop_bn,
    "Loop noise bandwidth currently in use.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_dll_set_bn`` refuses the value by returning\n"
    "    non-zero. The exception message is ``Dll: bn is outside the loop\n"
    "    filter's domain (need bn >= 0, finite, whose loop gains come out\n"
    "    finite)``, with the return code appended.\n",
    NULL },
  { "code_phase", (getter)Dll_getprop_code_phase, NULL,
    "Current prompt code phase.\n", NULL },
  { "code_rate", (getter)Dll_getprop_code_rate, NULL,
    "The loop's own code rate, without the carrier rate aid.\n", NULL },
  { "last_error", (getter)Dll_getprop_last_error, NULL,
    "Last discriminator output, the loop stress.\n", NULL },
  { "segments", (getter)Dll_getprop_segments, NULL,
    "Partial correlations per code period.\n", NULL },
  { "symbol_window", (getter)Dll_getprop_symbol_window, NULL,
    "The lock detector's coherent window in partials when set_symbol_period "
    "is on (0 = off) -- size n_looks from it.\n",
    NULL },
  { "locked", (getter)Dll_getprop_locked, NULL,
    "Current lock decision: True after the verify count of consecutive "
    "above-threshold N-look decisions, False again after the drop count of "
    "consecutive below-threshold ones (see configure_lock).\n",
    NULL },
  { "lock_stat", (getter)Dll_getprop_lock_stat, NULL,
    "Last code-lock test statistic R = sqrt(2*sum|P|^2 / E|O|^2); compare "
    "against det_threshold_noncoherent(pfa, n_looks).\n",
    NULL },
  { "lock_interval", (getter)Dll_getprop_lock_interval, NULL,
    "Samples between two decisions of the code lock.\n", NULL },
  { "noise_est", (getter)Dll_getprop_noise_est, NULL,
    "Current CFAR noise-power estimate E|O|^2 from the off-peak (noise) tap "
    "EMA.\n",
    NULL },
  { "_capsule", (getter)Dll_getprop__capsule, NULL,
    "This object's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
DllObj_destroy (DllObject *self, PyObject *Py_UNUSED (ignored))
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
DllObj_enter (DllObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DllObj_exit (DllObject *self, PyObject *args)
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

static PyMethodDef DllObj_methods[] = {

  { "steps", (PyCFunction)(void *)DllObj_steps, METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Correlate a carrier-wiped cf32 block against the local code with "
    "early/prompt/late taps and steer the code NCO on the power discriminator "
    "0.5*(|E|^2-|L|^2)/|P|^2. With segments=1 (default) this is a coherent "
    "full-epoch integrate-and-dump: one prompt symbol per period. With "
    "segments>1 each epoch is split into that many sub-epoch partial "
    "correlations: it emits that many partial prompts per period (a stream at "
    "~segments samples/symbol when the symbol rate is near the code rate) and "
    "steers on coherent sums over the one-period window its look-back finds "
    "free of a data transition, so a data flip cannot collapse it (robust to "
    "an asynchronous data-symbol clock). segments>1 is the streaming "
    "despreader: it removes the PN code and outputs samples. The sums are "
    "coherent and the discriminator takes their powers, so the loop is blind "
    "to the carrier's phase but not to its frequency: wipe the carrier first, "
    "and recover symbol timing (SymbolSync) downstream, from the partial "
    "output. Returned blocks are safe to keep across calls (block-size "
    "invariant): a block whose array is still referenced is never overwritten "
    "by a later call (jm gh-437).\n"
    "\n"
    "The Python face of the loop. Each code period the early/prompt/late\n"
    "correlators dump, the power-domain early-minus-late discriminator runs,\n"
    "and the fixed-point code-phase NCO is re-steered; the prompt correlator\n"
    "value is emitted as one output symbol per period (or `segments` partial\n"
    "prompts per period when `segments > 1`). At `segments > 1` each emitted\n"
    "partial is its window's prompt sum over the samples it spans, divided\n"
    "by a slowly tracked level -- a running mean of the period's look-back\n"
    "magnitude over DP_DLL_OUT_LEVEL_PERIODS (32) periods -- so the output\n"
    "sits near unit amplitude at any input gain, which the timing detectors\n"
    "downstream assume. Never by the period's own magnitude: that divisor\n"
    "carries the period's own noise, and it made the despread error\n"
    "non-circular and cost the error rate (doppler#2495). The level settles\n"
    "to 1% 146 periods after a step in the input's level or a put of the\n"
    "code phase, and the output's scale follows the step until then; over\n"
    "the first periods after create or reset the level is their plain mean,\n"
    "so it is not yet slow. The discriminator's early, late and prompt are\n"
    "coherent sums over its window -- one code period, or with\n"
    "dp_dll_set_symbol_period() the transition-free window of a symbol --\n"
    "and it takes their powers. So the loop is blind to the carrier's phase\n"
    "but not to its frequency: a residual `df` costs a window of `T` seconds\n"
    "`sinc^2(df * T)` of its power, and a whole `1/T` cycle nulls it. Wipe\n"
    "the carrier before this call: AsyncDsssReceiver runs its carrier loop\n"
    "upstream of its Dll and hands the same estimate to\n"
    "dp_dll_set_rate_aid(). Symbol-timing recovery runs downstream, on this\n"
    "output. Returned blocks are block-size invariant and safe to keep\n"
    "across calls (a block still referenced is never overwritten, jm\n"
    "gh-437).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Carrier-wiped input samples (one contiguous block).\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer for the emitted prompt symbols.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of prompt symbols written — one per completed code period\n"
    "    (`segments` per period when `segments > 1`) — up to max_out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> chip = np.where(code & 1, -1.0, 1.0)    # BPSK spreading code\n"
    ">>> one = np.repeat(chip, 2)                # one period: 31 chips x 2\n"
    ">>> x = np.concatenate([np.tile(one, 40), one[:31]])  # 40.5 periods\n"
    ">>> d = Dll(code=code, sps=2)\n"
    ">>> sym = d.steps(x.astype(np.complex64))   # one prompt per period\n"
    ">>> len(sym)                                # the half period ends "
    "mid-period\n"
    "40\n"
    ">>> sym.dtype\n"
    "dtype('complex64')\n"
    ">>> round(float(np.mean(sym.real[-10:])), 1)  # despread to a clean +1\n"
    "1.0\n"
    ">>> round(d.code_rate, 3)                   # locked at nominal rate\n"
    "1.0\n" },
  { "steps_max_out", (PyCFunction)DllObj_steps_max_out, METH_VARARGS,
    "steps_max_out(x_len) -> int\n"
    "\n"
    "The most partials one dp_dll_steps() call on x_len samples can emit:\n"
    "the capacity to size its out from.\n"
    "\n"
    "`segments x min(x_len, floor(2 x_len / P) + 1)`, with `P = sf x sps`\n"
    "the code period in samples (a real number: a period need not be a whole\n"
    "number of samples). A code period closes when the code NCO's phase\n"
    "wraps forward, and a close emits the period's `segments` partials\n"
    "together (one prompt at `segments` 1). The terms:\n"
    "\n"
    "- `floor(2 x_len / P) + 1` closes: a call that begins just before a\n"
    "  wrap closes a period at its first sample, then one every `P / 2`\n"
    "  samples at most. The 2 is headroom for a loop that is tracking, or\n"
    "  pulling in near nominal (a locked loop sits within 1e-4 of it); it is\n"
    "  not a limit the Dll enforces, which has no rate clamp, and it is not\n"
    "  a tracking-free guarantee: a loop that is acquiring or re-acquiring\n"
    "  can change its rate wildly and slip cycles, so no rate is assumed to\n"
    "  hold there. It needs no carried phase: the +1 is the worst carried\n"
    "  phase.\n"
    "- `min(x_len, ...)`: one wrap a sample at most, because the increment\n"
    "  is a 32-bit word. A call of 0 samples emits nothing.\n"
    "\n"
    "The hard ceiling, which holds at any rate and in any loop state: an\n"
    "epoch closes at most once per input sample, so `segments x x_len`\n"
    "partials are never exceeded. A caller that must not lose a partial\n"
    "under any loop state sizes to that, and pays for it in memory: a call\n"
    "of 1e6 samples at 127 chips, 2 samples per chip and 8 segments is\n"
    "8,000,000 partials (64 MB of complex64) against this bound's 63,000\n"
    "(0.5 MB), 127 times as much.\n"
    "\n"
    "Sizing max_out from this keeps a tracking loop's call from ever having\n"
    "to stop. A call that must emit more than its max_out -- a capacity\n"
    "below the bound, or a loop past the headroom -- stops there without\n"
    "writing out of range and drops the rest: with the bound it is the\n"
    "caller's error, and past the headroom it is the price of a rate the\n"
    "bound does not assume. A Debug build (no `NDEBUG`) tells the two apart:\n"
    "an emission refused when max_out is at least this bound and the loop's\n"
    "code rate has stayed within twice nominal all call means the bound\n"
    "itself is wrong, and aborts (#3282). A Release build compiles the check\n"
    "away.\n"
    "\n"
    "Held by test_dll_core.c: a one-sample call that completes a carried\n"
    "period at `segments` 4 emits all four partials, random call lengths at\n"
    "`segments` 1, 4 and 8 and at 2, 2.2 and 3.4219 samples per chip never\n"
    "exceed it, and a code rate of 1.9 times nominal does not either.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Number of input samples the call will be given.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The bound, in partials; 0 for x_len 0.\n" },
  { "set_telemetry", (PyCFunction)(void *)DllObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the code loop's\n"
    "probes on it. Registers nine probes, emitted once per code epoch\n"
    "(period) and further thinned by decim: \"<prefix>.e\" (the\n"
    "early-minus-late envelope discriminator — the loop stress),\n"
    "\"<prefix>.rate\" (the tracked code rate, chips advanced per nominal\n"
    "chip, ~1.0 at lock — dp_dll_get_code_rate(), the loop's own rate,\n"
    "without the carrier aid; a held loop reports its held integrator's),\n"
    "\"<prefix>.lock\" (the CFAR lock statistic R; compare against the\n"
    "configured threshold), \"<prefix>.locked\" (the verify-counted lock\n"
    "decision, 0/1 — the lockdet output, so a consumer sees where the\n"
    "declare/drop rule fired without re-deriving it from the statistic) and\n"
    "\"<prefix>.nco\" (what the code NCO is commanded: the complete\n"
    "loop-filter output, the integrator, the proportional term and the\n"
    "carrier aid, as chips per nominal chip, at the NCO's resolution of one\n"
    "phase-increment step; a held loop's held command), and the two terms\n"
    "the lock statistic is formed from, for its decomposition (#3134):\n"
    "\"<prefix>.prompt_amp\" (the epoch's last look's prompt magnitude |P|,\n"
    "the signal term) and \"<prefix>.offset_pwr\" (that look's offset "
    "(noise)\n"
    "tap power |O|^2, the noise reference's input, of which R's denominator\n"
    "E|O|^2 is the running mean). Both are in the units the statistic is\n"
    "formed in -- the look's normalized correlation. They are ONE look's\n"
    "terms -- the epoch's last look -- not the epoch's sum: with segments >\n"
    "1 an epoch holds several looks, and R sums |P|^2 over n_looks of them,\n"
    "so R = sqrt(2 sum |P|^2 / E|O|^2) is rebuilt from these only as their\n"
    "moments (n_looks E|P|^2 over E|O|^2), never from one epoch's pair. The\n"
    "last two are the correlation beside the prompt: \"<prefix>.early\" and\n"
    "\"<prefix>.late\", the magnitudes of the early and the late tap over "
    "the\n"
    "prompt's, all three summed over the window the last \".e\" was formed "
    "on,\n"
    "so that `e = (early^2 - late^2) / 2` where it is not clamped. On a\n"
    "clean signal at lock both read `4 (1 + s) / (7 + s)` at a `spacing` of\n"
    "half a chip, `s` the code's own correlation one chip apart: 0.57 for a\n"
    "code that has none, 0.54 for the CCSDS 415.1-B-1 Gold code, whose is\n"
    "-65 / 1023. The replica changes sign over half a chip, which rounds the\n"
    "correlation's peak to 7/8. The loop holds the two equal, so an echo\n"
    "within a chip shows as both above that, and as one against the other\n"
    "while the loop is held. Noise adds to both. Passing NULL detaches.\n"
    "\n"
    "A record's `n` is the input sample whose arrival closed the code\n"
    "period, whatever blocks the input came in: the probes are on the enable\n"
    "\"<prefix>.epoch\", numbered from the attach, and from a reset or a\n"
    "restored state on. `decim` keeps the periods whose number it divides.\n"
    "\"<prefix>.locked\" is a flag and is recorded when it changes, not at\n"
    "every period (dp_tlm_probe_state()). Setup path, never hot: call before\n"
    "the producer thread starts stepping; the context is borrowed and must\n"
    "outlive the attachment (SPSC rules in dp_tlm/dp_tlm_core.h).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"code\" or \"ch0.code\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th epoch; >= 1.\n"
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
    ">>> from doppler.track import Dll\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> code = np.zeros(31, dtype=np.uint8)\n"
    ">>> d = Dll(code=code, sps=2)\n"
    ">>> d.set_telemetry(tlm, \"code\")\n"
    ">>> sorted(tlm.probe_names)\n"
    "['code.e', 'code.early', 'code.late', 'code.lock', 'code.locked', "
    "'code.nco', 'code.offset_pwr', 'code.prompt_amp', 'code.rate']\n"
    ">>> x = np.ones(31 * 2 * 50 + 31, dtype=np.complex64)  # 50.5 periods\n"
    ">>> _ = d.steps(x)\n"
    ">>> recs = tlm.read_dict()   # of a value, one per code epoch\n"
    ">>> len(recs[\"code.e\"]), len(recs[\"code.lock\"])\n"
    "(50, 50)\n"
    ">>> len(recs[\"code.locked\"])   # of a flag, its first and each change\n"
    "1\n" },
  { "set_steer_telemetry", (PyCFunction)(void *)DllObj_set_steer_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_steer_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) the per-steer telemetry set: the loop filter's\n"
    "outputs at each steer of the symbol-period aid.\n"
    "\n"
    "dp_dll_set_telemetry()'s probes flush once a code epoch, but with the\n"
    "symbol-period aid on (dp_dll_set_symbol_period()) the loop steers once\n"
    "a symbol window, so those probes hold the last steer. This set is\n"
    "emitted at the steer itself, in aid_look(): \"<prefix>.e\" (the\n"
    "discriminator), \".prop\" (kp * e), \".integ\" (the filter's "
    "integrator),\n"
    "\".ctrl\" (what the steer adds to the nominal code rate, code periods a\n"
    "sample, the rate aid excluded) and \".aid\" (the rate aid,\n"
    "dp_dll_set_rate_aid()). A held loop (dp_dll_set_coast()) still emits:\n"
    "its discriminator reads, and its filter outputs are the held ones. With\n"
    "the aid off nothing is emitted: the steer is the epoch's, and the epoch\n"
    "set shows it. Its own context, so a composer that does not ask for it\n"
    "(the despreader) registers and emits nothing more. Observation only: no\n"
    "decision reads it. A record's `n` is the input sample whose arrival\n"
    "closed the window the loop steered on (enable \"<prefix>.steer\").\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context, or NULL to detach this set.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"rx.code.steer\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th steer; >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_steer_telemetry failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> code = np.random.default_rng(1).integers(0, 2, 31).astype(np.uint8)\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> d = Dll(code=code, sps=2)\n"
    ">>> d.set_steer_telemetry(tlm, \"code.steer\")\n"
    ">>> sorted(n.split(\".\")[-1] for n in tlm.probe_names)\n"
    "['aid', 'ctrl', 'e', 'integ', 'prop']\n" },
  { "configure", (PyCFunction)(void *)DllObj_configure,
    METH_VARARGS | METH_KEYWORDS,
    "configure(bn, zeta) -> None\n"
    "\n"
    "Recompute the loop gains for a new (bn, zeta); preserves the code "
    "phase/rate. Raises ValueError, changing nothing, when (bn, zeta) is "
    "outside the loop filter's domain: bn >= 0 and zeta > 0, both finite, "
    "whose loop gains come out finite.\n"
    "\n"
    "Re-derives the 2nd-order loop filter's proportional and integral gains\n"
    "for a new noise bandwidth and damping, leaving the tracked code phase,\n"
    "code rate and correlator accumulators untouched — retune the loop\n"
    "mid-run (e.g. narrow the bandwidth once pulled in) without dropping\n"
    "lock.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bn : float\n"
    "    Loop noise bandwidth, normalised to the code-period rate.\n"
    "zeta : float\n"
    "    Damping factor (1.0 = critical; 0.707 usual).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``configure failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> d = Dll(code=code, sps=2, bn=0.01)\n"
    ">>> d.configure(bn=0.02, zeta=0.707)   # widen the bandwidth mid-run\n"
    ">>> round(d.bn, 3)\n"
    "0.02\n" },
  { "set_rate_aid", (PyCFunction)(void *)DllObj_set_rate_aid,
    METH_VARARGS | METH_KEYWORDS,
    "set_rate_aid(rate_aid) -> None\n"
    "\n"
    "Set the carrier-aiding code-rate deviation (ratio; 0 = off): a fixed "
    "fractional rate bias summed into the code NCO's phase_inc every epoch, "
    "on top of the loop's own control. For physically-coupled Doppler, pass "
    "carrier_offset_hz / carrier_freq_hz so the code NCO rides the code-rate "
    "dilation the discriminator alone can't pull in at low SNR. Applied "
    "continuously across the epoch (not a phase pulse). The call only stores "
    "the aid: it reaches phase_inc at the next steer (a period boundary), and "
    "until then the NCO runs the increment it already has (the last steer's, "
    "or the nominal one on a fresh or seeded loop). code_rate stays the "
    "loop's own observable and is unaffected.\n"
    "\n"
    "A fixed fractional rate bias summed into the sample-and-hold\n"
    "`phase_inc` on top of the loop's own control every epoch -- for\n"
    "physically-coupled Doppler, `carrier_offset_hz / carrier_freq_hz`, so\n"
    "the code NCO rides the code-rate dilation the discriminator alone can't\n"
    "pull in at low SNR. Applied continuously across the epoch (via\n"
    "`phase_inc`), not as a phase pulse. The call only stores the aid: it\n"
    "reaches `phase_inc` at the next steer (a period boundary), and until\n"
    "then the NCO runs the increment it already has -- the last steer's on a\n"
    "loop that has been running, the nominal `1 / (sf * sps)` on a fresh or\n"
    "seeded one. Calling it every period, as a carrier-aided receiver does,\n"
    "therefore leads the NCO by one update. `code_rate` stays the loop's own\n"
    "observable and is unaffected. A HELD loop (dp_dll_set_coast()) takes\n"
    "the new aid at its next period boundary, where the held rate is\n"
    "converted with the aid in it: a holder that refreshes the Doppler it\n"
    "holds (a searcher-timed receiver's fold) sees the code rate follow, and\n"
    "refreshing it any number of times within a period changes nothing a\n"
    "conversion carries.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rate_aid : float\n"
    "    Fractional code-rate deviation (e.g. 8e-6). 0 disables.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(11)\n"
    ">>> code = rng.integers(0, 2, 63).astype(np.uint8)\n"
    ">>> delta = 5e-4                                   # code-rate Doppler\n"
    ">>> idx = (np.arange(63 * 4 * 300) * (1 + delta) / 4).astype(\n"
    "...     np.int64) % 63\n"
    ">>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)\n"
    ">>> plain = Dll(code, sps=4, bn=0.05)  # wn 0.09 per period: a ramp of\n"
    ">>> _ = plain.steps(x)                 # 0.03 chip/period stays in "
    "range\n"
    ">>> round(plain.code_rate, 4)      # loop had to pull the whole Doppler\n"
    "1.0005\n"
    ">>> aided = Dll(code, sps=4, bn=0.05)\n"
    ">>> aided.set_rate_aid(delta)      # feed the Doppler forward instead\n"
    ">>> _ = aided.steps(x)\n"
    ">>> round(aided.code_rate, 4)      # loop integrator stays at nominal\n"
    "1.0\n" },
  { "take_error_mean", (PyCFunction)DllObj_take_error_mean, METH_NOARGS,
    "take_error_mean() -> float\n"
    "\n"
    "dp_dll_take_error() as one number: the mean of the steers taken, or\n"
    "NaN when none were -- the Python face of the primitive.\n"
    "\n"
    "The block-mean discriminator a holder corrects a coasting loop on\n"
    "(dp_dll_set_code_phase()), read once per interval; each read starts the\n"
    "next interval's sum from zero.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The mean of the steers since the last take; NaN when there were\n"
    "    none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> code = rng.integers(0, 2, 63).astype(np.uint8)\n"
    ">>> idx = (np.arange(63 * 4 * 200 + 126) // 4) % 63\n"
    ">>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)\n"
    ">>> d = Dll(code, sps=4, init_chip=0.15, bn=0.005)   # 0.15 chip off\n"
    ">>> _ = d.steps(x)                        # 200.5 periods: the loop "
    "pulls in\n"
    ">>> m = d.take_error_mean()               # the 200 steers' mean\n"
    ">>> 0.0 < abs(m) < 0.5                    # the pull-in's transient\n"
    "True\n"
    ">>> import math\n"
    ">>> math.isnan(d.take_error_mean())       # taken: nothing left\n"
    "True\n" },
  { "set_code_phase", (PyCFunction)(void *)DllObj_set_code_phase,
    METH_VARARGS | METH_KEYWORDS,
    "set_code_phase(chips) -> None\n"
    "\n"
    "Set the prompt code phase, in chips: the correction a holder applies\n"
    "to a coasting loop.\n"
    "\n"
    "Moves the code NCO to chips (modulo the code length): the loop filter,\n"
    "the rate aid, the lock detector and the symbol-period aid keep their\n"
    "state. Within a period the accumulators of the period in progress\n"
    "finish on the new phase. Across the period wrap -- where a holder fed\n"
    "whole periods sits -- the move is taken the short way round and the\n"
    "epoch follows it: a put forward across the wrap closes the epoch in\n"
    "progress on the next sample (the wrap it was waiting for has happened),\n"
    "and a put back across it closes nothing until the next wrap (those\n"
    "samples are the tail of an epoch already closed) and starts the epoch\n"
    "there. Either way a put never emits a burst of short partials and never\n"
    "folds a second period into one epoch. This is the other half of\n"
    "dp_dll_set_coast(): a coasting loop advances at its held rate, which\n"
    "its 32-bit NCO quantises to a few parts in 10^7 -- about 0.06 chip per\n"
    "31 ms block at 5 Mcps (design §12.22) -- so whoever holds it on another\n"
    "clock (a searcher's cell, a carrier aid) puts it back where that clock\n"
    "says, once per block, and reads the discriminator between. Nominally at\n"
    "a period boundary; called mid-period it costs that one period's read.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "chips : float\n"
    "    The prompt's code phase, chips; folded into [0, code_len).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> code = rng.integers(0, 2, 63).astype(np.uint8)\n"
    ">>> d = Dll(code, sps=4, init_chip=0.0, bn=0.01)\n"
    ">>> d.set_code_phase(5.25)\n"
    ">>> round(d.code_phase, 2)\n"
    "5.25\n"
    ">>> d.set_code_phase(63.0 + 1.5)      # folded into the period\n"
    ">>> round(d.code_phase, 2)\n"
    "1.5\n" },
  { "set_symbol_period", (PyCFunction)(void *)DllObj_set_symbol_period,
    METH_VARARGS | METH_KEYWORDS,
    "set_symbol_period(partials_per_symbol) -> None\n"
    "\n"
    "Give the code-lock detector the data-symbol period in partials (segments "
    "* chip_rate / (sf * symbol_rate); 0 = off), so its looks are coherent "
    "over a symbol instead of a quarter-epoch partial. The per-epoch "
    "max-power look-back lifted to the symbol scale: ceil(period) "
    "boundary-phase hypotheses each own a transition-free window of L = "
    "min(floor(period) - 1, 4 * segments) partials per symbol, the hypothesis "
    "whose windows carry the most power (an EMA over ~32 symbols) is the "
    "symbol timing, and its windows become the detector's looks -- 7.8 dB "
    "more per look at 1.8 epochs per symbol and four partials per epoch, and "
    "never across a transition. Size n_looks with detection.det_n_noncoh over "
    "L * (sf * sps / segments) samples. The discriminator steers once per "
    "symbol on the same winning window, its filter re-timed so bn keeps its "
    "per-epoch meaning; the emitted partial stream is untouched. Raises "
    "ValueError when segments <= 1, or the period is not finite, is negative, "
    "is in (0, 2) or is past 2^20 partials, or when the bandwidth's loop "
    "gains would overflow at the period's interval or at t = 1 (the bandwidth "
    "domain). Exactly 0 turns the aid off; a negative period is refused, not "
    "taken as 0.\n"
    "\n"
    "In `segments > 1` mode every partial is a look for the code-lock\n"
    "detector (dp_dll_configure_lock()) and the discriminator sees one epoch\n"
    "through the per-epoch look-back: the smallest integrations the\n"
    "asynchronous data allows when nothing is known about where its\n"
    "transitions fall, and therefore the weakest. This is the same max-power\n"
    "search the per-epoch look-back already runs, lifted to the symbol scale\n"
    "once the symbol PERIOD is known: with `P = partials_per_symbol` the\n"
    "transitions recur every `P` partials, so `ceil(P)` boundary-phase\n"
    "hypotheses each define a transition-free window of `L = min(floor(P) -\n"
    "1, 4 * segments)` partials per symbol. Each hypothesis accumulates the\n"
    "power of its coherently summed windows (an EMA over the last ~32\n"
    "symbols); the one with the most power IS the symbol timing, and its\n"
    "windows become the detector's looks and the discriminator's windows. A\n"
    "look then integrates `L` partials coherently -- at 1.81 epochs per\n"
    "symbol (1,023 chips at 5 Mcps, 2,700 sym/s) and four partials per\n"
    "epoch, six partials instead of one, 7.8 dB more per look; at the\n"
    "specification's 1.11 epochs, three and 4.8 dB -- and never straddles a\n"
    "transition. Size `n_looks` for it with detection.det_n_noncoh() over `L\n"
    "* (sf * sps / segments)` samples.\n"
    "\n"
    "The code loop steers once per symbol, on the early/prompt/late sums\n"
    "over the winning window, instead of once per epoch on the look-back's:\n"
    "the same discriminator on a window half again as long and never across\n"
    "a transition. The loop filter is re-timed to the symbol interval, so\n"
    "`bn` keeps its per-epoch meaning and the tracked rate is continuous\n"
    "across the switch either way -- a loop that has pulled in a code\n"
    "Doppler keeps it when the aid is turned on or off. Measured against the\n"
    "per-epoch loop at the operating point\n"
    "(docs/design/async-dsss-receiver-measurements.md §12.5,\n"
    "`validate_dll_aid_jitter`): pull-in about 20% faster, and a code jitter\n"
    "0.8x the per-epoch loop's above 45 dB-Hz -- where the look-back's own\n"
    "handling of the data transitions sets it -- and 1.2-1.4x at the 40\n"
    "dB-Hz floor, where the noise sets it and the window's unused partials\n"
    "cost more than its coherence buys; hundredths of a chip either way. The\n"
    "emitted partial stream is untouched by the aid. The search is blind to\n"
    "WHICH hypothesis is right on any one symbol -- it needs no decision and\n"
    "no external timing -- so it costs nothing at cold start and follows a\n"
    "slowly drifting symbol clock by itself. `L` is capped at four epochs of\n"
    "partials so a long symbol (a low data rate) does not ask for coherence\n"
    "across more carrier than the wipe-off holds.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "partials_per_symbol : float\n"
    "    Data-symbol period in emitted partials, `segments * chip_rate / (sf\n"
    "    * symbol_rate)`; >= 2. 0 disables (per-partial looks again).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_symbol_period failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> code = (np.arange(63) * 7 % 2).astype(np.uint8)\n"
    ">>> d = Dll(code, sps=2, segments=4)\n"
    ">>> d.set_symbol_period(7.24)      # 1.81 epochs per symbol, 4 "
    "partials/epoch\n"
    ">>> d.symbol_window                # coherent partials per look\n"
    "6\n"
    ">>> d.set_symbol_period(0.0)       # back to per-partial looks\n"
    ">>> d.symbol_window\n"
    "0\n" },
  { "set_lock_verify", (PyCFunction)(void *)DllObj_set_lock_verify,
    METH_VARARGS | METH_KEYWORDS,
    "set_lock_verify(n_up, n_down) -> None\n"
    "\n"
    "Set the lock detector's verify counts, keeping its thresholds and noise "
    "reference: n_up consecutive above-threshold decisions to declare, n_down "
    "consecutive below-threshold decisions to drop. configure_lock derives "
    "n_up from pfa and fixes n_down at 2; a caller that sized n_looks for a "
    "target Pd knows the per-decision miss probability 1 - pd, and "
    "detection.det_verify_count(1 - pd, budget) is the drop count that holds "
    "the false-drop rate under a budget (3 for pd = 0.99 at 1e-6 per "
    "decision). The running verify counter and the flag restart. Raises "
    "ValueError when either count is 0.\n"
    "\n"
    "dp_dll_configure_lock() derives the declare count from `pfa` and fixes\n"
    "the drop count at 2. A caller that has sized `n_looks` for a target Pd\n"
    "knows the per-decision miss probability `1 - pd`, and\n"
    "det_verify_count(1 - pd, budget) is the drop count that holds the\n"
    "false-drop rate under a budget -- three consecutive misses for pd =\n"
    "0.99 at 1e-6 per decision. This sets both counts without touching the\n"
    "thresholds or the noise reference; the running verify counter and the\n"
    "flag restart.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_up : int\n"
    "    Consecutive above-threshold decisions to declare (>= 1).\n"
    "n_down : int\n"
    "    Consecutive below-threshold decisions to drop (>= 1).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_lock_verify failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> from doppler.detection import det_verify_count\n"
    ">>> d = Dll(np.zeros(31, dtype=np.uint8), sps=2, segments=4)\n"
    ">>> d.set_lock_verify(2, det_verify_count(0.01, 1e-6))\n"
    ">>> d.locked\n"
    "False\n" },
  { "configure_lock", (PyCFunction)(void *)DllObj_configure_lock,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock(pfa, n_looks, ref_snr_db) -> None\n"
    "\n"
    "Tune the always-on code-lock detector to a target (pfa, n_looks). The "
    "detector reuses acquisition's non-coherent statistic R = sqrt(2*sum|P|^2 "
    "/ E|O|^2), where the prompt powers of n_looks consecutive looks are "
    "summed and E|O|^2 is an EMA of a random off-peak (noise) correlation "
    "re-drawn each epoch; a decision compares R against "
    "det_threshold_noncoherent(pfa, n_looks). Size n_looks with "
    "detection.det_n_noncoh(snr, ...) for your operating C/N0. The EMA "
    "bandwidth is sized probabilistically (detection.det_ema_alpha): "
    "ref_snr_db sets the noise reference's estimator SNR (mean^2/variance of "
    "the EMA output); the default 0.0 derives it from n_looks so the "
    "reference's std stays an eighth of the statistic's intrinsic H0 spread, "
    "floored at ~33 dB. Decisions feed a verify-counted lock detector rather "
    "than a single-comparison latch: locked flips up only after "
    "det_verify_count(pfa, pfa*1e-3) consecutive above-threshold decisions (2 "
    "for the default pfa=1e-3, compounding the false-declare rate three "
    "decades under pfa) and drops only after 2 consecutive below-threshold "
    "decisions, so a statistic grazing the threshold cannot chatter the flag. "
    "The default config is pfa=1e-3 over 20 looks. Raises ValueError for pfa "
    "outside (0, 1). Read the result from the locked / lock_stat / noise_est "
    "properties.\n"
    "\n"
    "The DLL carries a lock detector that reuses acquisition's non-coherent\n"
    "test statistic. Every emitted look (a partial in segments mode, or the\n"
    "full-epoch prompt when segments == 1) is also correlated at a *random\n"
    "off-peak* code phase — re-drawn each epoch and kept `noise_guard` chips\n"
    "clear of the prompt/early/late lobe — to give a signal-free CFAR noise\n"
    "sample (valid for a low-sidelobe code, e.g. Gold). The offset power\n"
    "feeds an EMA reference `E|O|^2`; the prompt powers of n_looks\n"
    "consecutive looks are summed into `S = sum|P_k|^2`, and the detector\n"
    "declares lock when\n"
    "\n"
    "R = sqrt(2 * S / E|O|^2) > det_threshold_noncoherent(pfa, n_looks)\n"
    "\n"
    "which under H0 has `P(R > eta) = marcum_q(n_looks, 0, eta)`. Size\n"
    "n_looks with det_n_noncoh(snr, ...) for the operating C/N0.\n"
    "\n"
    "The noise-reference EMA bandwidth is sized probabilistically via\n"
    "dp_det_ema_alpha(): the signal-free `|O|^2` samples are exponential (0\n"
    "dB estimator SNR per sample — a DC level in fluctuation of equal\n"
    "power), and ref_snr_db chooses the EMA output's estimator SNR\n"
    "(mean^2/variance). Passing 0 derives it from n_looks: the reference's\n"
    "relative std is held to an eighth of the statistic's intrinsic H0\n"
    "spread (`1/sqrt(N)`), floored at ~33 dB — which reproduces the classic\n"
    "`1/alpha = max(1024, 32*N)` sizing exactly, now as a consequence\n"
    "instead of a constant.\n"
    "\n"
    "The detector needs an off-peak code phase to sample noise from: with a\n"
    "very short code (fewer than ~2*(spacing+2)+1 chips, i.e. sf <= 6 at the\n"
    "default spacing) no offset clears the prompt/early/late lobe, the noise\n"
    "tap aliases the prompt, and the statistic pins below threshold — locked\n"
    "stays 0 (fail-closed) no matter the signal. Use a code of >= 7 chips\n"
    "(real spreading codes are far longer) for a meaningful lock decision.\n"
    "\n"
    "The decision itself runs through an embedded lock detector\n"
    "(lockdet_core.h) rather than a single-comparison latch: `locked` flips\n"
    "up only after det_verify_count(pfa, pfa*1e-3) CONSECUTIVE\n"
    "above-threshold decisions (the false-declare budget held three decades\n"
    "under the per-decision pfa — 2 straight for the default 1e-3), and\n"
    "drops only after 2 straight below-threshold decisions, so a statistic\n"
    "grazing the threshold cannot chatter the flag. Full control of the\n"
    "verify counts and a split declare/drop threshold pair is C-only via\n"
    "dp_dll_configure_lock_raw().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Per-decision false-alarm probability, in (0, 1).\n"
    "n_looks : int\n"
    "    Non-coherent integration depth N (looks); clamped >= 1.\n"
    "ref_snr_db : float, default 0.0\n"
    "    Noise-reference estimator SNR in dB (> 0), or 0 to derive from\n"
    "    n_looks as above.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``configure_lock failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> d = Dll(code=np.zeros(31, dtype=np.uint8), sps=2)\n"
    ">>> d.configure_lock(1e-3, 20)\n"
    ">>> d.locked\n"
    "False\n"
    ">>> d.configure_lock(1e-3, 20, ref_snr_db=20.0)   # ~50-look reference\n"
    ">>> d.configure_lock(2.0, 20)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: configure_lock failed (rc=-4)\n" },
  { "configure_lock_raw", (PyCFunction)(void *)DllObj_configure_lock_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock_raw(up_thresh, down_thresh, n_looks, alpha, n_up, n_down) "
    "-> None\n"
    "\n"
    "Escape hatch under configure_lock() for direct control of the lock "
    "detector's geometry: a split declare/drop threshold pair on the "
    "statistic R (level hysteresis), the noise-EMA coefficient alpha, and "
    "both verify counts n_up/n_down (time hysteresis) independently -- "
    "configure_lock() only ever derives a symmetric threshold (up_thresh == "
    "down_thresh) and a fixed n_down=2. Re-tuning clears the in-flight "
    "statistic and drops the lock so the next decision uses only looks "
    "gathered under the new config. Size up_thresh/down_thresh with "
    "detection.det_threshold_noncoherent(pfa, n_looks), alpha with "
    "detection.det_ema_alpha, and n_up/n_down with "
    "detection.det_verify_count. Read the result from the locked / lock_stat "
    "/ noise_est properties.\n"
    "\n"
    "The escape hatch under dp_dll_configure_lock() for a composing C caller\n"
    "that derives its own threshold/EMA/hysteresis geometry — the full\n"
    "lockdet decision rule is exposed: a split declare/drop threshold pair\n"
    "(level hysteresis) and both verify counts (time hysteresis; size them\n"
    "with dp_det_verify_count()). Re-tuning clears the in-flight statistic\n"
    "and drops the lock so the next decision uses only looks gathered under\n"
    "the new config.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "up_thresh : float\n"
    "    Declare threshold on the statistic R (e.g. the CFAR eta from\n"
    "    dp_det_threshold_noncoherent()).\n"
    "down_thresh : float\n"
    "    Drop threshold on R; choose <= up_thresh for level hysteresis.\n"
    "n_looks : int\n"
    "    Non-coherent integration depth N (looks); clamped >= 1.\n"
    "alpha : float\n"
    "    EMA coefficient for the noise reference, in (0, 1].\n"
    "n_up : int\n"
    "    Consecutive above-threshold decisions to declare lock; clamped to\n"
    "    >= 1.\n"
    "n_down : int\n"
    "    Consecutive below-threshold decisions to drop it; clamped to >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> # >= 7 chips gives a usable lock statistic\n"
    ">>> code = rng.integers(0, 2, 63).astype(np.uint8)\n"
    ">>> chip = np.where(code & 1, -1.0, 1.0)\n"
    ">>> one = np.repeat(chip, 4)                # one period: 63 chips x 4\n"
    ">>> x = np.concatenate([np.tile(one, 400), one[:126]])  # 400.5 periods\n"
    ">>> x = x.astype(np.complex64)\n"
    ">>> d = Dll(code, sps=4, bn=0.005)\n"
    ">>> # raw geometry: declare at R>3, drop at R<2.5, 8-look,\n"
    ">>> # 2-of-2 hysteresis\n"
    ">>> d.configure_lock_raw(3.0, 2.5, 8, 1.0 / 1024, 2, 2)\n"
    ">>> _ = d.steps(x)\n"
    ">>> d.locked                       # cleared the declare threshold\n"
    "True\n"
    ">>> bool(d.lock_stat > 3.0)\n"
    "True\n" },
  { "reset", (PyCFunction)DllObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the loop to the create-time code phase; preserve config.\n"
    "\n"
    "Restores the code phase, loop filter, correlator accumulators and lock\n"
    "detector to their post-construction state while preserving the tuned\n"
    "configuration (bn/zeta, spacing, segments, lock geometry). Re-running\n"
    "the same input after a reset therefore reproduces the same tracked\n"
    "state bit-for-bit — the basis of a deterministic replay.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(21)\n"
    ">>> code = rng.integers(0, 2, 63).astype(np.uint8)\n"
    ">>> idx = (np.arange(63 * 4 * 300) * (1 + 3e-4) / 4).astype(\n"
    "...     np.int64) % 63\n"
    ">>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)\n"
    ">>> d = Dll(code, sps=4, bn=0.005)\n"
    ">>> _ = d.steps(x)\n"
    ">>> first = round(d.code_rate, 6)\n"
    ">>> d.reset()                     # back to the create-time code phase\n"
    ">>> _ = d.steps(x)                # same input -> same tracked rate\n"
    ">>> round(d.code_rate, 6) == first\n"
    "True\n" },
  { "state_bytes", (PyCFunction)DllObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Dll has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)DllObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the Dll has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)DllObj_set_state, METH_O,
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
    "``RuntimeError`` if the Dll has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)DllObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)DllObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Dll be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Dll\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DllObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Dll.\n"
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

static PyTypeObject DllObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.track.Dll",
  .tp_basicsize                           = sizeof (DllObject),
  .tp_dealloc                             = (destructor)DllObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a code/timing delay-locked loop over a spreading code.\n"
    "\n"
    "An early/prompt/late DLL that tracks the code phase of a repeating\n"
    "spreading sequence (PN / Gold) on a carrier-wiped sample stream. Each "
    "code\n"
    "period it correlates the input against three replica taps — early\n"
    "(`+spacing` chips), prompt, late (`-spacing` chips) — runs the "
    "power-domain\n"
    "early-minus-late discriminator, filters it through a 2nd-order loop, "
    "and\n"
    "steers a fixed-point code-phase NCO. With `segments == 1` it emits one\n"
    "prompt symbol per period (a coherent full-epoch integrate-and-dump); "
    "with\n"
    "`segments > 1` it splits each epoch into that many partial "
    "correlations,\n"
    "emits them, and steers on the one-period window its look-back finds free "
    "of\n"
    "a data transition, summed coherently: robust to an asynchronous "
    "data-symbol\n"
    "clock. An always-on CFAR lock detector (see dp_dll_configure_lock) "
    "reports\n"
    "whether the loop is tracking; carrier-aiding (dp_dll_set_rate_aid) lets "
    "the\n"
    "code NCO ride a physically-coupled Doppler the discriminator alone "
    "cannot\n"
    "pull in at low SNR.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : NDArray[np.uint8]\n"
    "    Spreading code (0/1 chips), one period; copied internally.\n"
    "sps : float, default 2.0\n"
    "    Samples per chip (default 2), finite and >= 1: the partials close "
    "on\n"
    "    the code NCO's phase, so a code period need not be a whole number "
    "of\n"
    "    samples (11 MSa/s over 5 Mcps is 2.2).\n"
    "init_chip : float, default 0.0\n"
    "    Seed code phase, chips (default 0.0).\n"
    "bn : float, default 0.01\n"
    "    Loop noise bandwidth (default 0.01), of the closed loop given a\n"
    "    unit-slope detector (see LoopFilter). At `segments` 1 and spacing "
    "0.5\n"
    "    the delivered bandwidth is `bn` times (4 zeta^2 Kd + 1) / (4 zeta^2 "
    "+\n"
    "    1), whatever the code length, where Kd is the discriminator's slope "
    "per\n"
    "    chip: 1.31 at 4 samples per chip (1.02 at 2). The slope is 0 at a\n"
    "    spacing of one chip or more. TRACKING: the perfect integrator holds "
    "the\n"
    "    code rate, so a constant code-rate offset is followed with zero\n"
    "    steady-state error; the offset tracked is not bounded by `bn` or "
    "the\n"
    "    natural frequency wn = 8 zeta bn / (4 zeta^2 + 1). ACQUISITION: what "
    "is\n"
    "    bounded is the transient of an unseeded loop handed a rate step. "
    "The\n"
    "    phase error peaks near (rate step) / wn before the integrator has\n"
    "    wound, and the discriminator is not periodic (a carrier loop's is), "
    "so\n"
    "    once the peak leaves the correlation triangle there is no slip to\n"
    "    recover through. An offset `delta` is a ramp of `delta * sf` chips "
    "per\n"
    "    period; measured at bn 0.005 (wn 0.0094, so a ramp of 7e-5 at 127 "
    "chips\n"
    "    and 9e-6 at 1023 is 1 wn) the unseeded step is held to twice wn,\n"
    "    erratic from 2.2 to 2.6 times it and lost from 2.8\n"
    "    (examples/dll_demo.py, dsss/tests/test_despreader.py). Past that, "
    "seed\n"
    "    the rate (the rate aid, dp_dll_set_rate_aid()) or widen `bn` for\n"
    "    acquisition.\n"
    "zeta : float, default 0.707\n"
    "    Damping factor (default 0.707).\n"
    "spacing : float, default 0.5\n"
    "    Early/late tap offset, chips (default 0.5).\n"
    "segments : int, default 1\n"
    "    Partial correlations per code epoch (default 1). 1 = a coherent\n"
    "    full-epoch integrate-and-dump (one prompt/period). >1 splits each "
    "epoch\n"
    "    into that many sub-epoch partials: it emits that many partial\n"
    "    prompts/period and steers on the transition-free one-period window "
    "its\n"
    "    look-back finds among them (robust to an asynchronous data-symbol\n"
    "    clock). segments/epoch ~ samples/symbol at a downstream SymbolSync "
    "when\n"
    "    the symbol rate is near the code rate, so choose >= 2 for "
    "symbol-timing\n"
    "    recovery.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Dll: invalid\n"
    "    parameter (need a non-empty code, a finite sps >= 1, segments >= 1, "
    "a\n"
    "    finite init_chip, bn >= 0 and zeta > 0 both finite, whose loop "
    "gains\n"
    "    come out finite, and 0 < spacing < len(code)/2)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Dll\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)  # a 31-chip PN code\n"
    ">>> chip = np.where(code & 1, -1.0, 1.0)    # BPSK spreading code\n"
    ">>> one = np.repeat(chip, 2)                # one period: 31 chips x 2\n"
    ">>> x = np.concatenate([np.tile(one, 60), one[:31]])  # 60.5 periods\n"
    ">>> d = Dll(code=code, sps=2)               # 2 samples/chip loop\n"
    ">>> sym = d.steps(x.astype(np.complex64))   # one prompt per period\n"
    ">>> len(sym)                                # the half period ends "
    "mid-period\n"
    "60\n"
    ">>> round(float(np.mean(sym.real[-10:])), 1)  # despread to a clean +1\n"
    "1.0\n"
    ">>> round(d.code_rate, 3)                   # code NCO at nominal rate\n"
    "1.0\n",
  .tp_methods = DllObj_methods,
  .tp_getset  = Dll_getset,
  .tp_new     = DllObj_new,
  .tp_init    = (initproc)DllObj_init,
};
