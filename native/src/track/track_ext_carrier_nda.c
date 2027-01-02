/* jm:generated track_ext_carrier_nda.c */
/*
 * track_ext_carrier_nda.c — CarrierNda type for the track module.
 *
 * Included by track_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in track_ext_carrier_nda_extra.c.
 * Do NOT compile this file directly — only track_ext.c is compiled.
 */
/* ======================================================== */
/* CarrierNdaObject — wraps dp_carrier_nda_state_t *       */
/* ======================================================== */

#include "doppler/carrier_nda/carrier_nda_core.h"

typedef struct
{
  PyObject_HEAD dp_carrier_nda_state_t *handle;
  dp_carrier_nda_state_t *_jm_parked;     /* gh-2187: freed by tp_dealloc */
  jm_inflight_t           _jm_inflight;   /* gh-2272: GIL-free calls running */
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} CarrierNdaObject;

static void
CarrierNdaObj_dealloc (CarrierNdaObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_carrier_nda_destroy (self->handle);
  if (self->_jm_parked)
    dp_carrier_nda_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
CarrierNdaObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  CarrierNdaObject *self = (CarrierNdaObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
CarrierNdaObj_init (CarrierNdaObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "bn", "zeta", "init_norm_freq", "sps", "n", "m", NULL };
  double             bn             = 0.01;
  double             zeta           = 0.707;
  double             init_norm_freq = 0.0;
  PyObject          *sps_obj        = NULL;
  unsigned long long sps_raw        = 8;
  int                n              = 4;
  int                m              = 4;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dddOii", kwlist, &bn, &zeta,
                                    &init_norm_freq, &sps_obj, &n, &m))
    return -1;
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
  size_t sps   = (size_t)sps_raw;
  self->handle = dp_carrier_nda_create (bn, zeta, init_norm_freq, sps, n, m);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "CarrierNda: invalid parameter (need m in {2,4,8}, "
                       "sps a whole multiple of n with sps / n <= 64, and bn "
                       ">= 0 and zeta > 0, both finite, whose loop gains "
                       "come out finite)");
      return -1;
    }
  return 0;
}

static PyObject *
CarrierNdaObj_steps_max_out (CarrierNdaObject *self,
                             PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_carrier_nda_steps_max_out (self->handle));
}

static PyObject *
CarrierNdaObj_steps (CarrierNdaObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
          return NULL;
        }
      size_t _omax    = dp_carrier_nda_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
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
        n_out = dp_carrier_nda_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "CarrierNda.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_carrier_nda_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "CarrierNda.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_carrier_nda_steps (_jm_h, x, x_len, _d0, _cap);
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
          "CarrierNda.steps: wrote %zu elements into a buffer of %zu",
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
CarrierNdaObj_set_telemetry (CarrierNdaObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  int _rc = dp_carrier_nda_set_telemetry (self->handle, tlm, prefix, decim);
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
CarrierNdaObj_configure_lock (CarrierNdaObject *self, PyObject *args,
                              PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "up_thresh", "down_thresh", "n_up", "n_down", NULL };
  double    up_thresh   = 0.0;
  double    down_thresh = 0.0;
  long long n_up_raw    = 0LL;
  long long n_down_raw  = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddLL", _kwlist, &up_thresh,
                                    &down_thresh, &n_up_raw, &n_down_raw))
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
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  dp_carrier_nda_configure_lock (self->handle, up_thresh, down_thresh, n_up,
                                 n_down);
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_set_update_period (CarrierNdaObject *self, PyObject *args,
                                 PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "t_upd", NULL };
  double       t_upd     = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &t_upd))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  int _rc = dp_carrier_nda_set_update_period (self->handle, t_upd);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: the update period must be finite and >= 1, "
                    "and is set before order 3",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_set_denominator (CarrierNdaObject *self, PyObject *args,
                               PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "alpha", "gamma_d", NULL };
  double       alpha     = 1.0;
  double       gamma_d   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dd", _kwlist, &alpha,
                                    &gamma_d))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  int _rc = dp_carrier_nda_set_denominator (self->handle, alpha, gamma_d);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: the denominator needs alpha in (0, 1] and a "
                    "finite gamma_d >= 0, and any form but the limiter "
                    "(alpha 1, gamma_d 0) needs m = 2",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_set_block_lock (CarrierNdaObject *self, PyObject *args,
                              PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[]  = { "len", "pfa", "n_up", "n_down", NULL };
  long long    len_raw    = 0LL;
  double       pfa        = 1e-3;
  long long    n_up_raw   = 2;
  long long    n_down_raw = 3;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "L|dLL", _kwlist, &len_raw,
                                    &pfa, &n_up_raw, &n_down_raw))
    return NULL;
  if (len_raw < 0 || len_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "len: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)len_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t len = (uint32_t)len_raw;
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
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  int _rc
      = dp_carrier_nda_set_block_lock (self->handle, len, pfa, n_up, n_down);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: the block lock needs m = 2, len 0 or >= 2 "
                    "and pfa in (0, 1)",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_hold_here (CarrierNdaObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  dp_carrier_nda_hold_here (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_set_coast (CarrierNdaObject *self, PyObject *args,
                         PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "coast", NULL };
  int          coast_raw = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "p", _kwlist, &coast_raw))
    return NULL;
  bool coast = (int)coast_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  dp_carrier_nda_set_coast (self->handle, coast);
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_set_order (CarrierNdaObject *self, PyObject *args,
                         PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "order", "bn", NULL };
  int          order     = 0;
  double       bn        = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "id", _kwlist, &order, &bn))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  int _rc = dp_carrier_nda_set_order (self->handle, order, bn);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: the order must be 2 or 3 and bn one its "
                    "filter takes (order 3 has a largest bn, 0.12); nothing "
                    "changed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_set_rate_average (CarrierNdaObject *self, PyObject *args,
                                PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "t_avg", NULL };
  double       t_avg     = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &t_avg))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  int _rc = dp_carrier_nda_set_rate_average (self->handle, t_avg);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: the rate average needs order 3 and a finite "
                    "t_avg >= 0; nothing changed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_reset (CarrierNdaObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  dp_carrier_nda_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
CarrierNdaObj_state_bytes (CarrierNdaObject *self,
                           PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_carrier_nda_state_bytes (self->handle));
}

static PyObject *
CarrierNdaObj_get_state (CarrierNdaObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  size_t    _n = dp_carrier_nda_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_carrier_nda_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
CarrierNdaObj_set_state (CarrierNdaObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_carrier_nda_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_carrier_nda_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
CarrierNda_getprop_norm_freq (CarrierNdaObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_norm_freq (self->handle));
}
static int
CarrierNda_setprop_norm_freq (CarrierNdaObject *self, PyObject *value,
                              void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return -1;
    }
  dp_carrier_nda_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
CarrierNda_getprop_lock (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_lock (self->handle));
}
static PyObject *
CarrierNda_getprop_locked (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_carrier_nda_get_locked (self->handle)));
}
static PyObject *
CarrierNda_getprop_last_error (CarrierNdaObject *self,
                               void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_last_error (self->handle));
}
static PyObject *
CarrierNda_getprop_bn (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_bn (self->handle));
}
static int
CarrierNda_setprop_bn (CarrierNdaObject *self, PyObject *value,
                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return -1;
    }
  int _rc = dp_carrier_nda_set_bn (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: bn is outside the loop filter's domain "
                    "(need bn >= 0, finite, whose loop gains come out "
                    "finite, and at order 3 at most 0.12)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
CarrierNda_getprop_order (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_carrier_nda_get_order (self->handle));
}
static PyObject *
CarrierNda_getprop_norm_rate (CarrierNdaObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_norm_rate (self->handle));
}
static int
CarrierNda_setprop_norm_rate (CarrierNdaObject *self, PyObject *value,
                              void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return -1;
    }
  int _rc = dp_carrier_nda_set_norm_rate (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "CarrierNda: norm_rate needs order 3 (set_order); the "
                    "second-order loop has no rate",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
CarrierNda_getprop_block_thresh (CarrierNdaObject *self,
                                 void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_block_thresh (self->handle));
}
static PyObject *
CarrierNda_getprop_lock_interval (CarrierNdaObject *self,
                                  void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_lock_interval (self->handle));
}
static PyObject *
CarrierNda_getprop_settle_time (CarrierNdaObject *self,
                                void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_carrier_nda_get_settle_time (self->handle));
}
static PyObject *
CarrierNda_getprop_m (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_carrier_nda_get_m (self->handle));
}
static PyObject *
CarrierNda_getprop_n (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_carrier_nda_get_n (self->handle));
}
static PyObject *
CarrierNda_getprop_sps (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_carrier_nda_get_sps (self->handle));
}
static PyObject *
CarrierNda_getprop__capsule (CarrierNdaObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "CarrierNda is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds CarrierNda, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->lockdet),
                          "doppler.detection.lockdet", (PyObject *)self);
}

static PyGetSetDef CarrierNda_getset[] = {
  { "norm_freq", (getter)CarrierNda_getprop_norm_freq,
    (setter)CarrierNda_setprop_norm_freq,
    "Tracked carrier frequency: the NCO centre plus the loop's integrated "
    "correction (integrator only, smoothed), spread over the update period.\n",
    NULL },
  { "lock", (getter)CarrierNda_getprop_lock, NULL,
    "Lock-signal EMA: Re((z/|z|)^M) smoothed per sample by "
    "DP_CARRIER_NDA_LOCK_ALPHA.\n",
    NULL },
  { "locked", (getter)CarrierNda_getprop_locked, NULL,
    "Current lock decision: True after the verify count of consecutive "
    "above-threshold samples, False again after the drop count of consecutive "
    "below-threshold ones (see configure_lock).\n",
    NULL },
  { "last_error", (getter)CarrierNda_getprop_last_error, NULL,
    "Last phase error from the M-th-power discriminator, raw.\n", NULL },
  { "bn", (getter)CarrierNda_getprop_bn, (setter)CarrierNda_setprop_bn,
    "Loop noise bandwidth currently in use.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_carrier_nda_set_bn`` refuses the value by\n"
    "    returning non-zero. The exception message is ``CarrierNda: bn is\n"
    "    outside the loop filter's domain (need bn >= 0, finite, whose loop\n"
    "    gains come out finite, and at order 3 at most 0.12)``, with the\n"
    "    return code appended.\n",
    NULL },
  { "order", (getter)CarrierNda_getprop_order, NULL, "The loop's order.\n",
    NULL },
  { "norm_rate", (getter)CarrierNda_getprop_norm_rate,
    (setter)CarrierNda_setprop_norm_rate,
    "The rate the loop has found, cycles per sample per sample.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_carrier_nda_set_norm_rate`` refuses the\n"
    "    value by returning non-zero. The exception message is ``CarrierNda:\n"
    "    norm_rate needs order 3 (set_order); the second-order loop has no\n"
    "    rate``, with the return code appended.\n",
    NULL },
  { "block_thresh", (getter)CarrierNda_getprop_block_thresh, NULL,
    "The block lock's threshold on R (0 when the EMA decides).\n", NULL },
  { "lock_interval", (getter)CarrierNda_getprop_lock_interval, NULL,
    "Samples between two decisions of the block lock.\n", NULL },
  { "settle_time", (getter)CarrierNda_getprop_settle_time, NULL,
    "Samples until the loop has settled from a phase step.\n", NULL },
  { "m", (getter)CarrierNda_getprop_m, NULL,
    "Constellation order the discriminator strips.\n", NULL },
  { "n", (getter)CarrierNda_getprop_n, NULL,
    "Arm-window divisor: the moving average spans sps / n samples.\n", NULL },
  { "sps", (getter)CarrierNda_getprop_sps, NULL,
    "Samples per symbol the arm window is sized from.\n", NULL },
  { "_capsule", (getter)CarrierNda_getprop__capsule, NULL,
    "This object's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
CarrierNdaObj_destroy (CarrierNdaObject *self, PyObject *Py_UNUSED (ignored))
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
CarrierNdaObj_enter (CarrierNdaObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
CarrierNdaObj_exit (CarrierNdaObject *self, PyObject *args)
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

static PyMethodDef CarrierNdaObj_methods[] = {

  { "steps", (PyCFunction)(void *)CarrierNdaObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "De-rotate a cf32 block with the integer-NCO carrier and return the "
    "de-rotated samples (one per input sample). Internally the loop runs a "
    "non-data-aided M-th-power discriminator on an I/Q arm integrate-and-dump "
    "at n dumps per symbol and steers the NCO, so it acquires the carrier "
    "with no symbol timing and no data present (it strips the M-PSK "
    "modulation by raising the arm sample to the Mth power). It locks to one "
    "of m phases (M-fold ambiguity), resolved downstream. Read norm_freq for "
    "the tracked carrier and lock for the carrier lock metric.\n"
    "\n"
    "Runs the non-data-aided carrier loop over the block: each sample is\n"
    "wiped off by the integer-phase NCO, the de-rotated sample slides the\n"
    "I/Q moving-average arm, and the M-th-power discriminator (which strips\n"
    "the M-PSK data modulation) steers the NCO frequency and phase. Because\n"
    "the discriminator is data- and timing-independent, this acquires the\n"
    "carrier with no symbol timing and no data present — a bare carrier, or\n"
    "a modulated carrier before timing lock. It resolves to one of m carrier\n"
    "phases (M-fold ambiguity, resolved downstream). Read norm_freq for the\n"
    "tracked carrier (cycles/sample) and lock for the carrier lock metric.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples (average power at or below unity).\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    De-rotated samples, one per input.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of de-rotated samples written to out (equals x_len); 0, with\n"
    "    nothing written, when an update period other than 1 is set\n"
    "    (dp_carrier_nda_set_update_period()).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,\n"
    "...                sps=8, n=4, m=4)\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> k = np.arange(40000)\n"
    ">>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (\n"
    "...      rng.standard_normal(k.size)\n"
    "...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)\n"
    ">>> y = c.steps(x)                 # de-rotated toward DC\n"
    ">>> y.shape[0]\n"
    "40000\n"
    ">>> round(c.norm_freq, 4)          # tracked carrier, cycles/sample\n"
    "0.001\n"
    ">>> c.lock > 0.5                    # carrier lock metric, ~1 at lock\n"
    "True\n" },
  { "steps_max_out", (PyCFunction)CarrierNdaObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Output capacity hint for dp_carrier_nda_steps(): always 0.\n"
    "\n"
    "The output is one sample per input, so size out to the input length.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0 (no state-derived bound).\n" },
  { "set_telemetry", (PyCFunction)(void *)CarrierNdaObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the carrier\n"
    "loop's probes on it. Registers seven probes, a record of each at every\n"
    "update, which is every input sample (use decim to thin the stream):\n"
    "\"<prefix>.lock\" (the lock statistic: the EMA, ~1 when phase-locked, "
    "or\n"
    "the last block's R), \"<prefix>.e\" (the M-th-power phase discriminator "
    "—\n"
    "the loop stress), \"<prefix>.freq\" (the tracked carrier frequency,\n"
    "cycles/sample), \"<prefix>.locked\" (the verify-counted lockdet "
    "decision,\n"
    "0/1), \"<prefix>.nco\" (the full NCO command, cycles/sample),\n"
    "\"<prefix>.freq_rate\" (the rate in use, cycles/sample^2) and\n"
    "\"<prefix>.freq_rate_held\" (the averaged one a mark would take, the "
    "same\n"
    "unit); the last two are 0 at order 2. Passing NULL detaches.\n"
    "\"<prefix>.locked\" is a flag and is recorded when it changes, not at\n"
    "every update (dp_tlm_probe_state()). Setup path, never hot: call before\n"
    "the producer thread starts stepping; the context is borrowed and must\n"
    "outlive the attachment (SPSC rules in dp_tlm/dp_tlm_core.h).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"car\" or \"rx.car\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th update; >= 1.\n"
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
    ">>> from doppler.track import CarrierNda\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 14)\n"
    ">>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)\n"
    ">>> c.set_telemetry(tlm, \"car\", decim=8)\n"
    ">>> sorted(tlm.probe_names)\n"
    "['car.e', 'car.freq', 'car.freq_rate', 'car.freq_rate_held', 'car.lock', "
    "'car.locked', 'car.nco']\n"
    ">>> x = np.exp(2j * np.pi * 0.005 * np.arange(4096)).astype(\n"
    "...     np.complex64)\n"
    ">>> _ = c.steps(x)\n"
    ">>> recs = tlm.read()\n"
    ">>> len(recs[recs[\"probe\"] == tlm.probe_id(\"car.e\")]) == 4096 // 8\n"
    "True\n" },
  { "configure_lock", (PyCFunction)(void *)CarrierNdaObj_configure_lock,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock(up_thresh, down_thresh, n_up, n_down) -> None\n"
    "\n"
    "Re-tune the carrier lock detector: locked flips up after n_up "
    "consecutive samples with the lock-signal EMA above up_thresh, and drops "
    "after n_down consecutive samples below down_thresh (level + time "
    "hysteresis; see detection.LockDet). Defaults are 0.5/0.4 with 64 up / 32 "
    "down. The THRESHOLDS are Pfa-derived: 0.5 is 4.416 sigma on the "
    "statistic's H0 spread, a per-look false-alarm rate of 5e-6, and it means "
    "that at every M because the limited statistic's H0 variance is 1/2 for "
    "all of them. The VERIFY COUNT is not derived that way and must not be. "
    "Compounding a per-look Pfa over n_up assumes successive looks are "
    "independent; this detector steps once per sample and its lock EMA stays "
    "correlated for roughly 39 samples, so a shorter count is counting one "
    "look several times. Measured against noise-only input, n_up=8 -- the "
    "value MpskReceiver uses on this same statistic -- false-locked 4 trials "
    "in 30, while 64 was the smallest count clean over 300. Raise n_up rather "
    "than lower it unless you have re-measured. A live lock survives the "
    "re-tune; the in-flight verify run restarts.\n"
    "\n"
    "Full lockdet control, mirroring dp_costas_configure_lock(): a split\n"
    "declare/drop threshold pair on the lock-signal EMA (level hysteresis)\n"
    "and both verify counts (time hysteresis). Defaults (0.5/0.4, 64 up / 32\n"
    "down) start from MpskReceiver's own carrier lock-indicator thresholds,\n"
    "but size n_up independently: `lock` is a fast per-sample EMA, so\n"
    "consecutive looks are highly autocorrelated and MpskReceiver's own\n"
    "n_up=8 does not compound the false-declare rate the way it would for\n"
    "independent looks (direct Monte Carlo against a noise-only, no-carrier\n"
    "input found real false locks at n_up=8; n_up=64 was the smallest verify\n"
    "count that reliably eliminated them -- see carrier_nda_core.c's\n"
    "CARRIER_NDA_LOCK_DEFAULT_* comment for the exact trial data). A live\n"
    "lock survives the re-tune; the in-flight verify run restarts. It\n"
    "re-tunes the EMA's rule: with a block lock set\n"
    "(dp_carrier_nda_set_block_lock()), it returns to the EMA first, so\n"
    "block_thresh and the rule in force never disagree.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "up_thresh : float\n"
    "    Declare threshold on the lock-signal EMA.\n"
    "down_thresh : float\n"
    "    Drop threshold; choose <= up_thresh for level hysteresis.\n"
    "n_up : int\n"
    "    Consecutive above-threshold samples to declare; clamped >= 1.\n"
    "n_down : int\n"
    "    Consecutive below-threshold samples to drop; clamped >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)\n"
    ">>> c.locked\n"
    "False\n"
    ">>> c.configure_lock(0.6, 0.5, 16, 64)   # tighter declare, slower "
    "drop\n" },
  { "set_update_period", (PyCFunction)(void *)CarrierNdaObj_set_update_period,
    METH_VARARGS | METH_KEYWORDS,
    "set_update_period(t_upd) -> None\n"
    "\n"
    "Set the loop's update period: t_upd samples a loop update.\n"
    "\n"
    "For a composer that updates the loop once a block\n"
    "(dp_carrier_nda_update() once a sum, dp_carrier_nda_wipeoff() once a\n"
    "sample). The loop is designed per update: `bn` becomes the noise\n"
    "bandwidth times the update period (`B_L * t_upd / fs`), and the\n"
    "filter's output, a frequency in cycles an update, is spread over the\n"
    "update's samples (dp_carrier_nda_steer()). The frequency readouts\n"
    "follow. The configured `bn` and `zeta` are kept. On a running loop the\n"
    "integrator, which holds cycles an update, is rescaled by the new period\n"
    "over the old, so the tracked frequency (cycles a sample) and the\n"
    "command held for the next sample are unchanged by the call; the NCO and\n"
    "the lock are not touched.\n"
    "\n"
    "dp_carrier_nda_steps() runs the loop once a sample, so it is defined at\n"
    "the default 1 only: at any other period it writes nothing and returns\n"
    "0.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "t_upd : float\n"
    "    Samples an update, finite and >= 1 (it may be fractional: a code\n"
    "    period of 2,750.4 samples).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``CarrierNda: the update period must be finite and >= 1, and is set\n"
    "    before order 3``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)\n"
    ">>> c.set_update_period(3500.0)   # once a code period of 3,500 samples\n"
    ">>> len(c.steps(np.ones(8, dtype=np.complex64)))   # steps() is per "
    "sample\n"
    "0\n" },
  { "set_denominator", (PyCFunction)(void *)CarrierNdaObj_set_denominator,
    METH_VARARGS | METH_KEYWORDS,
    "set_denominator(alpha, gamma_d) -> None\n"
    "\n"
    "Choose what divides the phase error: the update's power averaged\n"
    "with weight alpha, less the caller's noise power when gamma_d is set.\n"
    "\n"
    "One parametrization covers the three forms:\n"
    "\n"
    "- `alpha = 1, gamma_d = 0`: one update's own `|z|^2`, the limiter (the\n"
    "  default; dp_carrier_nda_disc()'s arithmetic, exactly);\n"
    "- `alpha < 1, gamma_d = 0`: the average, the averaged form;\n"
    "- `gamma_d > 0`: the average less the noise, clamped between the design\n"
    "  point's signal share, `avg * gamma_d/(gamma_d + 1)`, and the average\n"
    "  itself, the unit form.\n"
    "\n"
    "At update SNR `gamma` the limiter's gain falls with the SNR, the\n"
    "averaged form's is `gamma/(gamma + 1)`, and the unit form's is 1 while\n"
    "the caller's noise power holds (dp_carrier_nda_update()). The clamp\n"
    "keeps the unit form's gain at most the design point's 1, and its sign\n"
    "the average's, at boot or when the noise estimate is off.\n"
    "\n"
    "Every form but the limiter is derived at M = 2 only and refused at M =\n"
    "4 and 8. Setting a form clears the running average; the loop's other\n"
    "state is untouched.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "alpha : float, default 1.0\n"
    "    The average's EMA weight an update, in (0, 1]: 1/256 at the\n"
    "    415.1-B-1 point, 1 for the limiter.\n"
    "gamma_d : float, default 0.0\n"
    "    The design update SNR, linear: > 0 for the unit form, 0 otherwise.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``CarrierNda: the denominator needs alpha in (0, 1] and a finite\n"
    "    gamma_d >= 0, and any form but the limiter (alpha 1, gamma_d 0)\n"
    "    needs m = 2``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> c = CarrierNda(bn=0.01, sps=8, n=1, m=2)\n"
    ">>> c.set_denominator(1.0 / 256.0, 2.4)   # the unit form, gamma_d 3.8 "
    "dB\n"
    ">>> c.set_denominator(1.0, 0.0)           # back to the limiter\n" },
  { "set_block_lock", (PyCFunction)(void *)CarrierNdaObj_set_block_lock,
    METH_VARARGS | METH_KEYWORDS,
    "set_block_lock(len, pfa, n_up, n_down) -> None\n"
    "\n"
    "Decide the lock on a block: the ratio of sums over len updates,\n"
    "against the exact threshold at pfa.\n"
    "\n"
    "`R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` over a block of updates, dumped\n"
    "once a block. On noise alone `(R + 1)/2` is exactly `Beta(len/2,\n"
    "len/2)`: the block's own total power is the noise reference, so the\n"
    "threshold needs no noise estimate. It is that law's upper pfa point,\n"
    "through dp_det_threshold_f() (`R > r` is `X/Y > (1 + r)/(1 - r)` for\n"
    "`X, Y` chi-square on len degrees). The decision takes n_up blocks above\n"
    "it to declare and n_down below it to drop (one threshold, time\n"
    "hysteresis only). `lock` then reads the last block's R.\n"
    "\n"
    "len 0 returns to the per-sample EMA and its default rule\n"
    "(dp_carrier_nda_configure_lock()'s). M = 2 only. Either way the lock\n"
    "decision restarts unlocked, and the block in progress is cleared.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "len : int\n"
    "    Updates a block, 2 to DP_CARRIER_NDA_BLOCK_MAX_LEN; or 0 for the\n"
    "    EMA.\n"
    "pfa : float, default 1e-3\n"
    "    The false-alarm rate a block, in (0, 1/2): at 1/2 or more the\n"
    "    threshold is at or under 0 and the lock declares on noise as often\n"
    "    as not.\n"
    "n_up : int, default 2\n"
    "    Blocks above the threshold to declare; clamped >= 1.\n"
    "n_down : int, default 3\n"
    "    Blocks below it to drop; clamped >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``CarrierNda: the block lock needs m = 2, len 0 or >= 2 and pfa in\n"
    "    (0, 1)``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)\n"
    ">>> c.set_block_lock(31, 1e-3, 2, 3)\n"
    ">>> round(c.block_thresh, 3)   # the Beta(15.5, 15.5) upper 1e-3 point\n"
    "0.518\n" },
  { "hold_here", (PyCFunction)CarrierNdaObj_hold_here, METH_NOARGS,
    "hold_here() -> None\n"
    "\n"
    "Mark the point a coast returns to: this frequency, and the averages\n"
    "and the lock's block as they are.\n"
    "\n"
    "Call while the loop is known to be on its signal. The updates between\n"
    "the last mark and the loss were made on noise, and set_coast() undoes\n"
    "them. A retune of the update period carries the mark with it. A new\n"
    "seed, a reset, or a new denominator or lock drops it.\n"
    "\n"
    "At order 3 the mark is a frequency and a rate, and it moves on by that\n"
    "rate every period, so a coast goes back to where the marked ramp is\n"
    "now. Writing `norm_rate` is a new mark too, at the present frequency.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> x = np.exp(2j * np.pi * 0.01 * "
    "np.arange(4000)).astype(np.complex64)\n"
    ">>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)\n"
    ">>> for block in np.split(x, 4):        # as the samples arrive\n"
    "...     _ = loop.steps(block)\n"
    "...     if loop.locked:                 # still on the signal: mark it\n"
    "...         loop.hold_here()\n"
    ">>> loop.locked, round(loop.norm_freq, 4)\n"
    "(True, 0.01)\n" },
  { "set_coast", (PyCFunction)(void *)CarrierNdaObj_set_coast,
    METH_VARARGS | METH_KEYWORDS,
    "set_coast(coast) -> None\n"
    "\n"
    "Hold the loop through a dropout, or run it (the default).\n"
    "\n"
    "On entry the loop goes back to the last hold_here(), if there is one,\n"
    "and the NCO runs at that integrator's frequency from the phase it has\n"
    "now: the phase at the mark is old, and going back to it would throw\n"
    "away the phase the signal returns on. While held the carrier is still\n"
    "wiped off, and no update is made, so the lock has no new evidence: it\n"
    "is down, and needs its whole count to declare again.\n"
    "\n"
    "At order 3 the frequency goes on along the marked rate, one\n"
    "dp_carrier_nda_hold() or dp_carrier_nda_update() a period. When the\n"
    "coast ends the loop pulls in with that rate held, until lock is\n"
    "declared or for DP_CARRIER_NDA_BACK_BN `/ bn` updates. A second coast\n"
    "in the same dropout is the first one continued: what the loop did in\n"
    "between is dropped. That holds without a hold_here() too: a coast then\n"
    "marks where it starts, and the mark lasts until the loop is back, by\n"
    "lock or by that many updates.\n"
    "\n"
    "Setting the value it already has changes nothing.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "coast : bool\n"
    "    True to hold, False to run. C: nonzero or 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> x = np.exp(2j * np.pi * 0.01 * "
    "np.arange(4000)).astype(np.complex64)\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> noise = rng.standard_normal(4000).astype(np.complex64)\n"
    ">>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)\n"
    ">>> _ = loop.steps(x)\n"
    ">>> loop.locked, round(loop.norm_freq, 4)\n"
    "(True, 0.01)\n"
    ">>> loop.hold_here()                    # on the signal: mark it\n"
    ">>> good = loop.norm_freq\n"
    ">>> _ = loop.steps(noise)               # it is gone, and the loop "
    "walks\n"
    ">>> loop.norm_freq == good\n"
    "False\n"
    ">>> loop.set_coast(True)\n"
    ">>> _ = loop.steps(noise)               # held: no walk\n"
    ">>> loop.norm_freq == good, loop.locked\n"
    "(True, False)\n"
    ">>> loop.set_coast(False)               # it is back\n" },
  { "set_order", (PyCFunction)(void *)CarrierNdaObj_set_order,
    METH_VARARGS | METH_KEYWORDS,
    "set_order(order, bn) -> None\n"
    "\n"
    "Choose the loop's order: 2, the default, or 3.\n"
    "\n"
    "On a live loop. The tracked frequency and the hold point's go with it;\n"
    "the rate starts at 0 going to order 3 and is dropped going to 2. At the\n"
    "order it already has it is a retune to bn. Order 3's bandwidth is bn\n"
    "too, and `zeta` does not apply to it.\n"
    "\n"
    "Order 3 is unstable when the detector's gain is under about a quarter\n"
    "of its nominal one, and nothing refuses that. At `m` of 4 and 8 noise\n"
    "alone lowers it so far: the arm sum's SNR has to be above 4.5 dB at 4\n"
    "and 10.6 dB at 8, which at the CCSDS 415.1 point is an Es/N0 of 5.8 and\n"
    "11.9 dB. At `m` of 2 with a known SNR it is stable at that point's 4\n"
    "dB, with 10 dB to spare. `carrier_nda_fade.c need` prints the three.\n"
    "\n"
    "The rate starts at 0, and on a steep ramp the loop does not find it by\n"
    "itself: give it with dp_carrier_nda_set_norm_rate(), which has the\n"
    "figures.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "order : int\n"
    "    2 or 3.\n"
    "bn : float\n"
    "    Loop noise bandwidth, as dp_carrier_nda_set_bn().\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``CarrierNda: the order must be 2 or 3 and bn one its filter takes\n"
    "    (order 3 has a largest bn, 0.12); nothing changed``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> n = np.arange(20000)\n"
    ">>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp\n"
    ">>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)\n"
    ">>> _ = c.steps(x[:4000].astype(np.complex64))\n"
    ">>> c.set_order(3, 0.005)\n"
    ">>> _ = c.steps(x[4000:].astype(np.complex64))\n"
    ">>> c.order, round(c.norm_rate, 9)     # it has found the ramp\n"
    "(3, 2e-07)\n"
    ">>> abs(c.last_error) < 1e-4           # and follows it with no error\n"
    "True\n" },
  { "set_rate_average", (PyCFunction)(void *)CarrierNdaObj_set_rate_average,
    METH_VARARGS | METH_KEYWORDS,
    "set_rate_average(t_avg) -> None\n"
    "\n"
    "Average the rate a coast runs on, over t_avg updates.\n"
    "\n"
    "dp_state_filter_set_rate_average() on the loop's filter; 0, which is\n"
    "where set_order() starts it, averages nothing. A long average has less\n"
    "noise and is later on a rate that changes.\n"
    "dp_state_filter_coast_noise() and dp_state_filter_coast_lag() on `sf`\n"
    "give both, in cycles an update.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "t_avg : float\n"
    "    Updates; finite and >= 0.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``CarrierNda: the rate average needs order 3 and a finite t_avg >=\n"
    "    0; nothing changed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> n = np.arange(20000)\n"
    ">>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp\n"
    ">>> x += 0.5 * (rng.normal(size=n.size) + 1j * rng.normal(size=n.size))\n"
    ">>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)\n"
    ">>> c.set_order(3, 0.005)\n"
    ">>> c.set_rate_average(4000.0)\n"
    ">>> _ = c.steps(x.astype(np.complex64))\n"
    ">>> now = c.norm_rate                  # the rate in use, noise and all\n"
    ">>> c.set_coast(True)                  # a coast runs on the average\n"
    ">>> abs(c.norm_rate - 2e-7) < abs(now - 2e-7) / 2\n"
    "True\n" },
  { "reset", (PyCFunction)CarrierNdaObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the loop to the create-time frequency/phase; preserve config.\n"
    "\n"
    "Restores the object to its post-create state: the carrier NCO is reset\n"
    "to the seed frequency it was constructed with (init_norm_freq) with\n"
    "zero phase, the moving-average arm, the loop-filter integrator and the\n"
    "lock EMA are cleared, and the lock detector is dropped. The configured\n"
    "(bn, zeta), the arm geometry (sps, n) and the constellation order m are\n"
    "preserved, so the same object can re-acquire a fresh capture.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,\n"
    "...                sps=8, n=4, m=4)\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> k = np.arange(40000)\n"
    ">>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (\n"
    "...      rng.standard_normal(k.size)\n"
    "...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)\n"
    ">>> _ = c.steps(x)\n"
    ">>> round(c.norm_freq, 4), round(c.lock, 2)   # acquired the carrier\n"
    "(0.001, 0.99)\n"
    ">>> c.reset()\n"
    ">>> round(c.norm_freq, 4), round(c.lock, 2)   # back to seed, unlocked\n"
    "(0.0, 0.0)\n" },
  { "state_bytes", (PyCFunction)CarrierNdaObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the CarrierNda has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)CarrierNdaObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the CarrierNda has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)CarrierNdaObj_set_state, METH_O,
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
    "``RuntimeError`` if the CarrierNda has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)CarrierNdaObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)CarrierNdaObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a CarrierNda be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "CarrierNda\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)CarrierNdaObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the CarrierNda.\n"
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

static PyTypeObject CarrierNdaObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.track.CarrierNda",
  .tp_basicsize                           = sizeof (CarrierNdaObject),
  .tp_dealloc                             = (destructor)CarrierNdaObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an NDA carrier loop instance.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bn : float, default 0.01\n"
    "    Loop noise bandwidth (default 0.01), of the closed loop at high SNR; "
    "it\n"
    "    falls with the SNR per arm as the discriminator's gain does.\n"
    "zeta : float, default 0.707\n"
    "    Damping factor (default 0.707).\n"
    "init_norm_freq : float, default 0.0\n"
    "    Seed carrier frequency, cycles/sample (default 0.0).\n"
    "sps : int, default 8\n"
    "    Samples per symbol (default 8).\n"
    "n : int, default 4\n"
    "    MA window divisor: window = sps/n (default 4; sps%n==0).\n"
    "m : int, default 4\n"
    "    Constellation order M, 2/4/8 (default 4 = QPSK).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``CarrierNda: "
    "invalid\n"
    "    parameter (need m in {2,4,8}, sps a whole multiple of n with sps / n "
    "<=\n"
    "    64, and bn >= 0 and zeta > 0, both finite, whose loop gains come "
    "out\n"
    "    finite)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.track import CarrierNda\n"
    ">>> obj = CarrierNda()\n",
  .tp_methods = CarrierNdaObj_methods,
  .tp_getset  = CarrierNda_getset,
  .tp_new     = CarrierNdaObj_new,
  .tp_init    = (initproc)CarrierNdaObj_init,
};
