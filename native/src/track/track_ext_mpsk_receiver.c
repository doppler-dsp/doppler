/* jm:generated track_ext_mpsk_receiver.c */
/*
 * track_ext_mpsk_receiver.c — MpskReceiver type for the track module.
 *
 * Included by track_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in track_ext_mpsk_receiver_extra.c.
 * Do NOT compile this file directly — only track_ext.c is compiled.
 */
/* ======================================================== */
/* MpskReceiverObject — wraps dp_mpsk_receiver_state_t *       */
/* ======================================================== */

#include "doppler/mpsk_receiver/mpsk_receiver_core.h"

typedef struct
{
  PyObject_HEAD dp_mpsk_receiver_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} MpskReceiverObject;

static void
MpskReceiverObj_dealloc (MpskReceiverObject *self)
{
  if (self->handle)
    dp_mpsk_receiver_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
MpskReceiverObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  MpskReceiverObject *self = (MpskReceiverObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
MpskReceiverObj_init (MpskReceiverObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "m",          "sps",         "m_out",          "pulse",
          "rrc_beta",   "rrc_span",    "bn_carrier",     "zeta",
          "bn_timing",  "lock_thresh", "init_norm_freq", "differential",
          "num_phases", "agc",         "bn_agc_ratio",   NULL };
  int                m              = 4;
  double             sps            = 8.0;
  PyObject          *m_out_obj      = NULL;
  unsigned long long m_out_raw      = 0;
  const char        *pulse_str      = "iandd";
  double             rrc_beta       = 0.35;
  int                rrc_span       = 8;
  double             bn_carrier     = 0.01;
  double             zeta           = 0;
  double             bn_timing      = 0.01;
  double             lock_thresh    = 0;
  double             init_norm_freq = 0.0;
  int                differential   = 0;
  PyObject          *num_phases_obj = NULL;
  unsigned long long num_phases_raw = 0;
  int                agc            = 1;
  double             bn_agc_ratio   = 0;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "|idOsdidddddiOid", kwlist, &m, &sps, &m_out_obj,
          &pulse_str, &rrc_beta, &rrc_span, &bn_carrier, &zeta, &bn_timing,
          &lock_thresh, &init_norm_freq, &differential, &num_phases_obj, &agc,
          &bn_agc_ratio))
    return -1;
  if (m_out_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (m_out_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      m_out_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((m_out_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || m_out_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "m_out: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t m_out = (size_t)m_out_raw;
  int    pulse = 0;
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
  self->handle      = dp_mpsk_receiver_create (
      m, sps, m_out, pulse, rrc_beta, rrc_span, bn_carrier, zeta, bn_timing,
      lock_thresh, init_norm_freq, differential, num_phases, agc,
      bn_agc_ratio);
  if (!self->handle)
    {
      PyErr_SetString (PyExc_ValueError,
                       "MpskReceiver: invalid parameter (need m in {2,4,8}, "
                       "sps >= m_out -- sps > 2*m_out on the real-input "
                       "MpskReceiverR, whose cascade runs behind a 2:1 "
                       "halfband, m_out even in [2, 8], 0 <= rrc_beta <= 1, "
                       "rrc_span >= 1, num_phases a power of two >= 2, bn >= "
                       "0 and zeta > 0 both finite, whose loop gains come "
                       "out finite, 0 < bn_agc_ratio < 1)");
      return -1;
    }
  return 0;
}

static PyObject *
MpskReceiverObj_configure_hold (MpskReceiverObject *self, PyObject *args,
                                PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char *_kwlist[]  = { "hold_k", NULL };
  long long    hold_k_raw = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "L", _kwlist, &hold_k_raw))
    return NULL;
  if (hold_k_raw < 0 || hold_k_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "hold_k: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)hold_k_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t hold_k = (uint32_t)hold_k_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  int _rc = dp_mpsk_receiver_configure_hold (self->handle, hold_k);
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INVALID:
          PyErr_SetString (
              PyExc_ValueError,
              "configure_hold: the lock hold is sized for BPSK only (k counts "
              "sign "
              "transitions of one symbol at transition probability 1/2). A "
              "nonzero "
              "threshold needs M = 2; QPSK per-rail and M > 2 counts are not "
              "derived yet (#3578). 0 turns it off.");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "configure_hold failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
MpskReceiverObj_set_telemetry (MpskReceiverObject *self, PyObject *args,
                               PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  int _rc = dp_mpsk_receiver_set_telemetry (self->handle, tlm, prefix, decim);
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
MpskReceiverObj_steps_max_out (MpskReceiverObject *self,
                               PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_mpsk_receiver_steps_max_out (self->handle));
}

static PyObject *
MpskReceiverObj_steps (MpskReceiverObject *self, PyObject *args,
                       PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax    = dp_mpsk_receiver_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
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
        n_out = dp_mpsk_receiver_steps (_jm_h, x, x_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MpskReceiver.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_mpsk_receiver_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "MpskReceiver.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_mpsk_receiver_steps (_jm_h, x, x_len, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "MpskReceiver.steps: wrote %zu elements into a buffer of %zu",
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
MpskReceiverObj_bits_max_out (MpskReceiverObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_mpsk_receiver_bits_max_out (self->handle, (size_t)x_len));
}

static PyObject *
MpskReceiverObj_bits (MpskReceiverObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT8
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
          = jm_array_arg (out_obj, NPY_UINT8,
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_mpsk_receiver_bits_max_out (
          self->handle, (size_t)PyArray_SIZE (x_arr));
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      uint8_t *_ng0 = (uint8_t *)PyArray_DATA (out_arr);
      size_t   n_out;
      void    *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_mpsk_receiver_bits (_jm_h, x, x_len, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MpskReceiver.bits: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT8,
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_mpsk_receiver_bits_max_out (self->handle,
                                                (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "MpskReceiver.bits: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_mpsk_receiver_bits (_jm_h, x, x_len, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "MpskReceiver.bits: wrote %zu elements into a buffer of %zu",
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
MpskReceiverObj_reset (MpskReceiverObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_mpsk_receiver_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
MpskReceiverObj_state_bytes (MpskReceiverObject *self,
                             PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_mpsk_receiver_state_bytes (self->handle));
}

static PyObject *
MpskReceiverObj_get_state (MpskReceiverObject *self,
                           PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t    _n = dp_mpsk_receiver_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_mpsk_receiver_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
MpskReceiverObj_set_state (MpskReceiverObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  if ((size_t)PyBytes_GET_SIZE (arg)
      != dp_mpsk_receiver_state_bytes (self->handle))
    {
      PyErr_SetString (PyExc_ValueError, "state blob size mismatch");
      return NULL;
    }
  if (dp_mpsk_receiver_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
MpskReceiver_getprop_agc_gain_db (MpskReceiverObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_agc_gain_db (self->handle));
}
static PyObject *
MpskReceiver_getprop_norm_freq (MpskReceiverObject *self,
                                void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_norm_freq (self->handle));
}
static int
MpskReceiver_setprop_norm_freq (MpskReceiverObject *self, PyObject *value,
                                void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return -1;
    }
  dp_mpsk_receiver_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
MpskReceiver_getprop_lock (MpskReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_lock (self->handle));
}
static PyObject *
MpskReceiver_getprop_zeta (MpskReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_zeta (self->handle));
}
static PyObject *
MpskReceiver_getprop_num_phases (MpskReceiverObject *self,
                                 void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_mpsk_receiver_get_num_phases (self->handle));
}
static PyObject *
MpskReceiver_getprop_lock_thresh (MpskReceiverObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_lock_thresh (self->handle));
}
static PyObject *
MpskReceiver_getprop_lock_drop_thresh (MpskReceiverObject *self,
                                       void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_mpsk_receiver_get_lock_drop_thresh (self->handle));
}
static PyObject *
MpskReceiver_getprop_sync_lock_thresh (MpskReceiverObject *self,
                                       void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_mpsk_receiver_get_sync_lock_thresh (self->handle));
}
static PyObject *
MpskReceiver_getprop_sync_lock_drop_thresh (MpskReceiverObject *self,
                                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_mpsk_receiver_get_sync_lock_drop_thresh (self->handle));
}
static PyObject *
MpskReceiver_getprop_bn_agc_ratio (MpskReceiverObject *self,
                                   void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_bn_agc_ratio (self->handle));
}
static PyObject *
MpskReceiver_getprop_locked (MpskReceiverObject *self,
                             void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_mpsk_receiver_get_locked (self->handle));
}
static PyObject *
MpskReceiver_getprop_sync_locked (MpskReceiverObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_mpsk_receiver_get_sync_locked (self->handle));
}
static PyObject *
MpskReceiver_getprop_lock_time (MpskReceiverObject *self,
                                void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLongLong (
      (long long)dp_mpsk_receiver_get_lock_time (self->handle));
}
static PyObject *
MpskReceiver_getprop_settle_time (MpskReceiverObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_settle_time (self->handle));
}
static PyObject *
MpskReceiver_getprop_timing_rate (MpskReceiverObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_timing_rate (self->handle));
}
static PyObject *
MpskReceiver_getprop_m (MpskReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_mpsk_receiver_get_m (self->handle));
}
static PyObject *
MpskReceiver_getprop_sps (MpskReceiverObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_mpsk_receiver_get_sps (self->handle));
}
static PyObject *
MpskReceiver_getprop_m_out (MpskReceiverObject *self,
                            void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_mpsk_receiver_get_m_out (self->handle));
}
static PyObject *
MpskReceiver_getprop_clipped (MpskReceiverObject *self,
                              void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_mpsk_receiver_get_clipped (self->handle));
}

static PyGetSetDef MpskReceiver_getset[] = {
  { "agc_gain_db", (getter)MpskReceiver_getprop_agc_gain_db, NULL,
    "Gain the front-end AGC is applying, in dB; 0.0 when `agc=0`. The "
    "diagnostic for a level problem: a receiver that will not lock with a "
    "healthy `lock` statistic, or one whose timing loop behaves differently "
    "at two input levels, is asking about this number. It settles at "
    "-10*log10(P_in / P_ref), where P_ref is the power a unit-amplitude "
    "symbol stream has where the AGC sits, so a reading far from 0 dB says "
    "the input is far from the level the cascade was built for -- which is "
    "fine, and is what the AGC is for, but is worth knowing. Distinct from "
    "the cascade's filter response, which stays unity; the two multiply.\n",
    NULL },
  { "norm_freq", (getter)MpskReceiver_getprop_norm_freq,
    (setter)MpskReceiver_setprop_norm_freq,
    "Carrier frequency the receiver is tracking, cycles/sample at the input "
    "rate: the create-time centre plus the loop's own estimate.\n",
    NULL },
  { "lock", (getter)MpskReceiver_getprop_lock, NULL,
    "The raw carrier lock statistic: the EMA of the M-th-power NDA lock "
    "signal, near 1 when locked and near 0 on noise. It chatters at the "
    "threshold; `locked` is the de-chattered decision made on it.\n",
    NULL },
  { "zeta", (getter)MpskReceiver_getprop_zeta, NULL,
    "Loop damping actually in use. Reads back the DERIVED `1/sqrt(2)` when "
    "the constructor was given 0, or whatever was pinned instead. Everything "
    "derived is reported (docs/design/mpsk.md §8.1), on the same argument as "
    "`RateConverter.stages`: without the readback, passing 0 is an "
    "instruction whose result nobody can see.\n",
    NULL },
  { "num_phases", (getter)MpskReceiver_getprop_num_phases, NULL,
    "Matched-filter bank arms actually in use. Reads back the DERIVED 64 -- "
    "the measured saturation point, against the 1024 that shipped -- when the "
    "constructor was given 0. See `zeta` for why every derived value is "
    "reported.\n",
    NULL },
  { "lock_thresh", (getter)MpskReceiver_getprop_lock_thresh, NULL,
    "Carrier lock-indicator declare threshold actually in use. Reads back the "
    "DERIVED `sigma_H0 * eta(Pfa)` = 0.4999 at `Pfa = 5e-6` when the "
    "constructor was given 0. See `zeta` for why every derived value is "
    "reported.\n",
    NULL },
  { "lock_drop_thresh", (getter)MpskReceiver_getprop_lock_drop_thresh, NULL,
    "Carrier DROP threshold actually in use -- 0.8x `lock_thresh`, the level "
    "hysteresis the declare/drop pair is stated with. Exposed for the same "
    "reason as the declare side: anything reading `lock` against its decision "
    "needs BOTH edges, and computing `0.8 *` at the call site is a second "
    "copy of a rule this object owns. Both carrier detectors are initialised "
    "from this pair, so one number describes them both.\n",
    NULL },
  { "sync_lock_thresh", (getter)MpskReceiver_getprop_sync_lock_thresh, NULL,
    "Timing DECLARE threshold on the `sync.lock` statistic. Not the carrier's "
    "number and not derived the same way: symsync sizes its block length and "
    "threshold together from (rolloff, esno_min, pfa, pd), so this reads back "
    "that geometry's answer. A caller plotting `sync.lock` needs this rather "
    "than `lock_thresh`, which belongs to a different statistic on a "
    "different clock.\n",
    NULL },
  { "sync_lock_drop_thresh",
    (getter)MpskReceiver_getprop_sync_lock_drop_thresh, NULL,
    "Timing DROP threshold on `sync.lock`. Equal to `sync_lock_thresh` when "
    "the timing loop carries no level hysteresis (up = down = threshold, the "
    "symsync default), so the two reading the same is information, not a bug "
    "-- the timing decision's hysteresis is in its verify COUNTS rather than "
    "its levels.\n",
    NULL },
  { "bn_agc_ratio", (getter)MpskReceiver_getprop_bn_agc_ratio, NULL,
    "AGC bandwidth as a fraction of the slowest loop it feeds, actually in "
    "use. Reads back the DERIVED 0.05 when the constructor was given 0. See "
    "`zeta` for why every derived value is reported.\n",
    NULL },
  { "locked", (getter)MpskReceiver_getprop_locked, NULL,
    "Binary carrier-lock flag from the hysteretic (verify-counted) detector "
    "on `lock` -- de-chattered, unlike the raw metric. It declares after 8 "
    "consecutive symbols above `lock_thresh` and withdraws after 32 below "
    "`lock_drop_thresh`, so it answers 'is this receiver locked' rather than "
    "'was the statistic above the line on this symbol'. **It is an INDICATOR "
    "and nothing else**: it steers no loop, gates no output, and the "
    "M-th-power NDA discriminator runs from the first strobe whether or not "
    "this has declared. So a caller uses it to size a measurement window, and "
    "a wrong reading costs them that window and costs the demodulator "
    "nothing. `lock_time` dates its first declaration.\n",
    NULL },
  { "sync_locked", (getter)MpskReceiver_getprop_sync_locked, NULL,
    "Binary timing (sync) lock flag from the hysteretic (verify-counted) "
    "detector on `sync.lock`: the decision `sync_lock_thresh` and "
    "`sync_lock_drop_thresh` describe, beside `locked`, the carrier's. An "
    "INDICATOR only, like `locked`: it steers no loop and gates no output. 0 "
    "after create and reset.\n",
    NULL },
  { "lock_time", (getter)MpskReceiver_getprop_lock_time, NULL,
    "Symbols from reset to the FIRST carrier-lock declaration, or -1 if the "
    "receiver has not locked yet -- the acquisition time as a number, rather "
    "than something a caller has to infer by polling `locked` in a loop. "
    "Dated by the same hysteretic detector `locked` reports, so the two "
    "cannot disagree. In SYMBOLS, not seconds: `bn_carrier` and `bn_timing` "
    "are both normalised to the symbol rate, so a settling budget quoted in "
    "symbols is comparable across every input rate, and a caller holding Rs "
    "divides once. Only the FIRST declaration is dated -- a drop and "
    "re-acquire does not restamp it, because the question this answers is "
    "'how long did this receiver take to lock', not 'when did it last hold'. "
    "`reset()` clears it to -1.\n",
    NULL },
  { "settle_time", (getter)MpskReceiver_getprop_settle_time, NULL,
    "Symbols emitted before both loops have settled: where a steady-state "
    "measurement of the output may start.\n",
    NULL },
  { "timing_rate", (getter)MpskReceiver_getprop_timing_rate, NULL,
    "Smoothed tracked samples per symbol — departs from the nominal `sps` by "
    "exactly the sample-clock offset the timing loop is tracking.\n",
    NULL },
  { "m", (getter)MpskReceiver_getprop_m, NULL,
    "Constellation order M (2, 4 or 8), as constructed.\n", NULL },
  { "sps", (getter)MpskReceiver_getprop_sps, NULL,
    "Nominal samples per symbol at the receiver's input, as constructed; "
    "`timing_rate` is the tracked value.\n",
    NULL },
  { "m_out", (getter)MpskReceiver_getprop_m_out, NULL,
    "Terminal outputs per symbol (the old `n`, now the cascade's).\n", NULL },
  { "clipped", (getter)MpskReceiver_getprop_clipped, NULL,
    "Has the cascade's CIC stage clipped its input since the last reset? A "
    "CIC bounds its input to its full scale (|Re|, |Im| under 4.0 as built) "
    "and clips silently at and past that -- the output stays finite and "
    "plausible, merely distorted, at a cost of ~25 dB of EVM that no lock "
    "metric reveals. Always 0 for a plan with no CIC stage.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
MpskReceiverObj_destroy (MpskReceiverObject *self,
                         PyObject           *Py_UNUSED (ignored))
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
      dp_mpsk_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
MpskReceiverObj_enter (MpskReceiverObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
MpskReceiverObj_exit (MpskReceiverObject *self, PyObject *args)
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
      dp_mpsk_receiver_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef MpskReceiverObj_methods[] = {

  { "configure_hold", (PyCFunction)(void *)MpskReceiverObj_configure_hold,
    METH_VARARGS | METH_KEYWORDS,
    "configure_hold(hold_k) -> None\n"
    "\n"
    "Set the lock hold's threshold on the timing loop: a block whose "
    "decisions have fewer than hold_k sign transitions freezes the lock. Off "
    "by default (0). Sized for BPSK only; a nonzero threshold at M != 2 "
    "raises ValueError. The threshold is state and survives a re-geometry.\n"
    "\n"
    "The hold freezes the timing lock on a block whose decisions have fewer\n"
    "than hold_k transitions. Its sizing is BPSK only: k is derived for B-1\n"
    "sign pairs at transition probability one half. A QPSK count (per rail)\n"
    "and an 8PSK count are different sizings that nobody has derived, so the\n"
    "hold is refused for any M other than 2 rather than counting one rail's\n"
    "sign as if it were the whole symbol. The refusal is the general\n"
    "object's stated next step, not a gap: the per-rail count and its k for\n"
    "M > 2 are #3578.\n"
    "\n"
    "0 turns the hold off and is accepted at every M. The threshold survives\n"
    "a re-geometry, and it is state: it round-trips through get_state and\n"
    "set_state.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "hold_k : int\n"
    "    Transitions a block needs before its look may update the lock; 0 =\n"
    "    off.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``DP_ERR_INVALID``. The exception message is\n"
    "    ``configure_hold: the lock hold is sized for BPSK only (k counts\n"
    "    sign transitions of one symbol at transition probability 1/2). A\n"
    "    nonzero threshold needs M = 2; QPSK per-rail and M > 2 counts are\n"
    "    not derived yet (#3578). 0 turns it off.``.\n"
    "ValueError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``configure_hold failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import MpskReceiver\n"
    ">>> rx = MpskReceiver(m=2, sps=8, m_out=4)\n"
    ">>> rx.configure_hold(19)                    # BPSK: accepted\n"
    ">>> rx.configure_hold(0)                     # off: accepted at any M\n"
    ">>> q = MpskReceiver(m=4, sps=8, m_out=4)\n"
    ">>> try:\n"
    "...     q.configure_hold(19)\n"
    "... except ValueError:\n"
    "...     print(\"refused: BPSK only\")\n"
    "refused: BPSK only\n" },
  { "set_telemetry", (PyCFunction)(void *)MpskReceiverObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context across the receiver.\n"
    "Registers the receiver's own \"<prefix>.lock\" probe (the carrier lock\n"
    "EMA), the carrier loop's \"<prefix>.car.e\" / \".freq\" / \".nco\" /\n"
    "\".locked\", the decided symbol's \"<prefix>.sym.i\" / \".sym.q\", and "
    "the\n"
    "symbol-timing loop's \"<prefix>.sync.e\" / \".ctrl\" / \".rate\" / "
    "\".lock\" /\n"
    "\".locked\" / \".mu\" -- thirteen probes emitted once per recovered "
    "symbol\n"
    "-- then the front end's AGC under \"<prefix>.agc\"\n"
    "(\"<prefix>.agc.gain_db\" and \"<prefix>.agc.level_db\"; see\n"
    "dp_agc_set_telemetry()). Fifteen probes total, all thinned by decim.\n"
    "Passing NULL detaches everything.\n"
    "\n"
    "Instrumenting it matters because it is FIRST in the chain, and a level\n"
    "error is the one kind no downstream loop can correct for itself: a TED\n"
    "normalises by its own construct-time slope, so it reads a level error\n"
    "as a loop-gain error (A^2 Gardner, A DTTL) with no other reference to\n"
    "catch it. This receiver also makes the AGC the slowest of its three\n"
    "loops by construction -- mpsk_rx_agc_bn() derives its bandwidth as a\n"
    "fraction of the slowest loop it feeds, and bn_agc_ratio is validated to\n"
    "(0, 1) -- but that is a choice of THIS composition, and slowest does\n"
    "not by itself mean longest: settling is set by the bandwidth AND by how\n"
    "far the level starts from the reference, which is unknown at\n"
    "construction. Which is exactly why it has to be measured rather than\n"
    "inferred; the zero-referenced \"<prefix>.agc.level_db\" is what makes\n"
    "that possible.\n"
    "\n"
    "With agc = 0 at construction there is no AGC to attach and the two\n"
    "probes are simply absent (fourteen, not sixteen); this still returns\n"
    "DP_OK.\n"
    "\n"
    "Setup path, never hot; the context is borrowed and must outlive the\n"
    "attachment (SPSC rules in dp_tlm/dp_tlm_core.h).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"rx\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th symbol (every decim-th gain update for the two\n"
    "    AGC probes); >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_telemetry failed``, with the return code appended (gh-869).\n"
    "\n"
    "Warnings\n"
    "--------\n"
    "The two AGC probes are NOT at the symbol rate the other thirteen are.\n"
    "That AGC sits pre-terminal in the cascade (RateConverter's tap, ahead\n"
    "of the stage the timing loop steers) and emits once per gain-update\n"
    "event, i.e. every AGC_DECIM_DEFAULT samples of that fixed-rate stream\n"
    "-- so it reports on a grid that depends on the planned cascade, not on\n"
    "recovered symbols, and a run yields a different number of AGC records\n"
    "than carrier records. Compare the two by TIME, never by record index.\n"
    "This is deliberate: the AGC's bandwidth is quoted in the pre-terminal\n"
    "stream's units precisely so it is not coupled to the loop that is\n"
    "stretching the symbol grid (see dp_RateConverter_enable_agc()).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import MpskReceiver\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 14)   # 15 probes x ~512 syms + headroom\n"
    ">>> rx = MpskReceiver(m=4, sps=4, m_out=2)\n"
    ">>> rx.set_telemetry(tlm, \"rx\")\n"
    ">>> len(tlm.probe_names)\n"
    "15\n"
    ">>> rng = np.random.default_rng(7)\n"
    ">>> syms = (1 - 2 * rng.integers(0, 2, 512)).astype(np.complex64)\n"
    ">>> x = np.repeat(syms, 4)\n"
    ">>> _ = rx.steps(x)\n"
    ">>> recs = tlm.read()\n"
    ">>> tlm.dropped        # size the ring, or the counts below diverge\n"
    "0\n"
    ">>> n_sync = len(recs[recs[\"probe\"] == tlm.probe_id(\"rx.sync.e\")])\n"
    ">>> n_car = len(recs[recs[\"probe\"] == tlm.probe_id(\"rx.car.e\")])\n"
    ">>> n_sync > 0 and n_sync == n_car\n"
    "True\n"
    ">>> n_agc = len(recs[recs[\"probe\"] == "
    "tlm.probe_id(\"rx.agc.gain_db\")])\n"
    ">>> n_agc > 0 and n_agc != n_sync   # cascade grid, not symbol grid\n"
    "True\n" },
  { "steps", (PyCFunction)(void *)MpskReceiverObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Demodulate a cf32 block and return the recovered M-PSK symbols (one cf32 "
    "per recovered symbol period, ~ len(x)/sps outputs). Per sample the "
    "receiver pushes x through the matched DDC -- LO mix, decimating cascade, "
    "and a terminal polyphase stage whose bank IS the matched filter and "
    "whose selected arm IS the fractional symbol-timing delay -- then folds "
    "every output that stage produced into two loops: a Gardner symbol-timing "
    "loop steering the cascade's rate_ctrl port, and a carrier loop steering "
    "the LO's freq_ctrl port. The carrier discriminator runs on the on-time "
    "strobe only -- a non-strobe output straddles two symbols, so its M-th "
    "power is intersymbol interference rather than carrier phase -- and it is "
    "the non-data-aided M-th-power error throughout, needing no data and no "
    "symbol timing: there is one discriminator, running from the first symbol "
    "to the last. The loop locks to one of m phases (M-fold ambiguity); "
    "resolve it with bits(differential) or a sync word. Read norm_freq for "
    "the tracked carrier and lock for the carrier lock metric.\n"
    "\n"
    "Runs the per-sample loop (mix + cascade + matched filter, then the\n"
    "carrier and timing loops) over x and writes one cf32 symbol per\n"
    "recovered symbol period — roughly `x_len / sps` outputs. Read norm_freq\n"
    "for the tracked carrier and lock for the carrier lock metric.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input cf32 samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output symbols; caller provides max_out capacity.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of symbols written.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import MpskReceiver\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> idx = rng.integers(0, 4, 3000)                  # QPSK symbols\n"
    ">>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)\n"
    ">>> tx = tx.astype(np.complex64)                    # 8 samples/symbol\n"
    ">>> rx = MpskReceiver(m=4, sps=8, m_out=4, bn_carrier=0.02)\n"
    ">>> sym = rx.steps(tx)                              # blind NDA acquire\n"
    ">>> sym.size                                        # ~ x_len / sps\n"
    "2998\n"
    ">>> rx.lock > 0.8                                   # carrier locked\n"
    "True\n" },
  { "steps_max_out", (PyCFunction)MpskReceiverObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Output-capacity hint for the generated binding's steps().\n"
    "\n"
    "Always returns 0, which the binding reads as \"the input length is a\n"
    "safe bound\": `sps >= m_out >= 2`, so a block never yields more symbols\n"
    "than it has samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0.\n" },
  { "bits", (PyCFunction)(void *)MpskReceiverObj_bits,
    METH_VARARGS | METH_KEYWORDS,
    "bits(x, out) -> ndarray\n"
    "\n"
    "Demodulate a cf32 block and return hard Gray-coded bits (log2(m) bytes "
    "of 0/1 per recovered symbol, LSB-first). Coherent by default; if the "
    "receiver was created with differential=1, each symbol's bits come from "
    "the phase DIFFERENCE between consecutive symbols (rotation-invariant — "
    "resolves the m-fold carrier ambiguity at ~2x the symbol-error rate). "
    "Same per-sample carrier/timing recovery as steps().\n"
    "\n"
    "Like dp_mpsk_receiver_steps(), but each recovered symbol is sliced to\n"
    "its nearest M-PSK point and unpacked to log2(M) hard bits (LSB-first).\n"
    "With the differential option set at create time, the Gray label is\n"
    "taken from the phase *difference* between consecutive symbols\n"
    "(rotation-invariant — it resolves the M-fold carrier ambiguity), else\n"
    "from the absolute (coherent) decision.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input cf32 samples.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Output bytes (0/1); caller provides max_out capacity.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Number of bits written.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import MpskReceiver\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> idx = rng.integers(0, 2, 3000)                  # BPSK payload bits\n"
    ">>> tx = np.repeat(np.exp(1j * np.pi * idx), 8).astype(np.complex64)\n"
    ">>> rx = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)\n"
    ">>> b = rx.bits(tx)                                 # 1 hard bit/symbol\n"
    ">>> b.size\n"
    "2998\n"
    ">>> # settled tail matches the payload, up to the BPSK\n"
    ">>> # inversion ambiguity and the pipeline's one-symbol lead\n"
    ">>> tail = np.mean(b[1001:2001] != idx[1000:2000])\n"
    ">>> round(float(min(tail, 1 - tail)), 3)\n"
    "0.0\n" },
  { "bits_max_out", (PyCFunction)MpskReceiverObj_bits_max_out, METH_VARARGS,
    "bits_max_out(x_len) -> int\n"
    "\n"
    "Output capacity bits() needs for an x_len-sample block.\n"
    "\n"
    "A block yields at most one symbol per input sample, of log2(M) bits\n"
    "each, so `x_len * log2(M)` bits always fit. The bound used to be the\n"
    "input length alone, which 8PSK at an `sps` below 3 outruns; the bits\n"
    "past it were dropped silently (doppler#2643).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Input samples in the block.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `x_len * log2(M)`.\n" },
  { "reset", (PyCFunction)MpskReceiverObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the carrier and symbol-timing loops to their create-time state; "
    "preserve configuration.\n"
    "\n"
    "Clears the cascade's filter memory, the carrier and timing NCOs, the\n"
    "loop-filter integrators and the lock detectors, and returns the carrier\n"
    "estimate to init_norm_freq. The configuration (order, rate, pulse,\n"
    "bandwidths) is untouched, so the same input fed twice around a reset\n"
    "reproduces the same output bit-for-bit.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import MpskReceiver\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> idx = rng.integers(0, 4, 300)\n"
    ">>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)\n"
    ">>> tx = tx.astype(np.complex64)\n"
    ">>> rx = MpskReceiver(m=4, sps=8, m_out=4)\n"
    ">>> first = rx.steps(tx)\n"
    ">>> rx.reset()                                # back to the cold state\n"
    ">>> np.array_equal(first, rx.steps(tx))       # same input, same output\n"
    "True\n" },
  { "state_bytes", (PyCFunction)MpskReceiverObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the MpskReceiver has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)MpskReceiverObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the MpskReceiver has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)MpskReceiverObj_set_state, METH_O,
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
    "``RuntimeError`` if the MpskReceiver has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)MpskReceiverObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)MpskReceiverObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a MpskReceiver be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MpskReceiver\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)MpskReceiverObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the MpskReceiver.\n"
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

static PyTypeObject MpskReceiverObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.track.MpskReceiver",
  .tp_basicsize                           = sizeof (MpskReceiverObject),
  .tp_dealloc = (destructor)MpskReceiverObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an M-PSK receiver.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "m : int, default 4\n"
    "    Constellation order M, 2/4/8 (default 4 = QPSK).\n"
    "sps : float, default 8.0\n"
    "    Samples per symbol. Any double >= `m_out` -- 17.33389 is as valid as "
    "8,\n"
    "    because the front end plans its own cascade and the terminal "
    "stage's\n"
    "    accumulator is a double. That is the real-world case whenever the "
    "ADC\n"
    "    clock is free-running against the symbol clock.\n"
    "m_out : int, default 0\n"
    "    **0 (the default) derives it** -- see docs/design/mpsk.md §8.1; pass "
    "a\n"
    "    value only to pin one. The rule is the largest even count in 2..8 "
    "the\n"
    "    rate allows, so a caller cannot pair an `sps` and an `m_out` that "
    "will\n"
    "    not work together. Terminal outputs per symbol: even, 2..8. The "
    "Gardner\n"
    "    detector takes every m_out-th output as the on-time strobe and the "
    "one\n"
    "    m_out/2 back as the transition gate, so the oversampled\n"
    "    matched-filtered stream falls out for free. **The default is 8 "
    "because\n"
    "    that is where the I&D matched filter reaches the coherent bound.** "
    "The\n"
    "    rectangle is one symbol wide, so its matched filter is an m_out-tap "
    "sum\n"
    "    spanning it, and a smaller m_out samples that same integral more\n"
    "    coarsely. Measured on QPSK at the default sps=8 against the "
    "coherent\n"
    "    bound EVM_dB = -(Es/N0)_dB: at 18 dB Es/N0, m_out=8 is on the bound "
    "to\n"
    "    0.05 dB where m_out=4 is 0.8 dB off it. **Never pair 2 with\n"
    "    pulse=\"iandd\"**: the matched filter degenerates to a two-tap sum, "
    "the\n"
    "    eye barely opens (measured lock statistic -0.34 at 2 against +0.95 "
    "at 4\n"
    "    on the same NRZ stream) and acquisition itself fails about half the\n"
    "    time (4/8 seeds locked at 14 dB Es/N0, against 8/8 at both 4 and "
    "8).\n"
    "    Replaces the old `n` (NDA arm dumps per symbol): the cascade's own\n"
    "    outputs now feed the carrier discriminator, so there is no separate "
    "arm\n"
    "    to size.\n"
    "pulse : Literal[\"iandd\", \"rrc\"], default \"iandd\"\n"
    "    The matched-filter shape.\n"
    "    One of ``\"iandd\"``, ``\"rrc\"``.\n"
    "rrc_beta : float, default 0.35\n"
    "    RRC roll-off in `[0, 1]` (default 0.35; RRC only).\n"
    "rrc_span : int, default 8\n"
    "    RRC one-sided span in symbols (default 8; RRC only).\n"
    "bn_carrier : float, default 0.01\n"
    "    Carrier loop noise bandwidth, **normalised to the symbol rate**\n"
    "    (default 0.01). A carrier loop here closes around the matched "
    "filter,\n"
    "    so its dead time is that filter's group delay — keep it a small\n"
    "    fraction of the symbol rate, as a real receiver does.\n"
    "zeta : float, default 0.0\n"
    "    Damping factor for both loops. **0 (the default) derives it** as\n"
    "    `1/sqrt(2)`, critically damped -- a constant, not a computation, and "
    "a\n"
    "    parameter only because it was once thought to be one\n"
    "    (docs/design/mpsk.md §8.1).\n"
    "bn_timing : float, default 0.01\n"
    "    Symbol-timing loop noise bandwidth, normalised to the symbol rate\n"
    "    (default 0.01).\n"
    "lock_thresh : float, default 0.0\n"
    "    Declare threshold for the carrier lock indicator, on the carrier "
    "lock\n"
    "    EMA. **0 (the default) derives it** as `sigma_H0 * eta(Pfa)` = "
    "0.4999\n"
    "    at `Pfa = 5e-6`; the limited statistic reads ~1.0 at lock for every "
    "M,\n"
    "    so no per-M correction is carried (docs/design/mpsk.md §8.1).\n"
    "init_norm_freq : float, default 0.0\n"
    "    Seed carrier frequency, cycles/sample at the input rate (default "
    "0.0).\n"
    "    This is the centre the LO is tuned to; the loop tracks the residual\n"
    "    around it.\n"
    "differential : int, default 0\n"
    "    bits(): differential (rotation-invariant) demap (default 0 = "
    "coherent).\n"
    "num_phases : int, default 0\n"
    "    Matched-filter bank arms, a power of two; sets the "
    "fractional-timing\n"
    "    resolution to 1/num_phases of an output period. **0 (the default)\n"
    "    derives it** as 64, the measured saturation point -- against the "
    "1024\n"
    "    that shipped, a 16x bank for no measurable gain "
    "(docs/design/mpsk.md\n"
    "    §8.1). Matched-filter bank arms; a power of two. Sets the\n"
    "    fractional-timing resolution to 1/num_phases of an output period. "
    "The\n"
    "    bank is sized by the POST-decimation rate, so this costs the same "
    "at\n"
    "    sps=8 and sps=256.\n"
    "agc : int, default 1\n"
    "    Level the front-end cascade so the timing detector's construct-time\n"
    "    slope means what it says. The TED normalises by its OWN slope and\n"
    "    nothing else, and that slope is computed for a UNIT-amplitude "
    "symbol\n"
    "    stream -- amplitude enters the raw error as A^2 (Gardner) or A^1\n"
    "    (DTTL), so a 4x level error is a 16x loop-gain error. With this on, "
    "an\n"
    "    AGC sits inside the cascade just before the matched filter and "
    "drives\n"
    "    the average power to the level a unit-amplitude symbol stream would\n"
    "    have there, derived from the matched filter's own pulse energy "
    "rather\n"
    "    than configured. On by default because the alternative is a "
    "receiver\n"
    "    whose loop gain depends on how loud the input happened to be. Set 0 "
    "to\n"
    "    reproduce the un-levelled behaviour exactly, which is the handle "
    "for\n"
    "    attributing any measurement that moves. This is the receiver's ONLY "
    "AGC\n"
    "    -- the carrier discriminator normalises by its own |z|^M and needs\n"
    "    none. Read the applied gain back with `agc_gain_db`.\n"
    "bn_agc_ratio : float, default 0.0\n"
    "    **0 (the default) derives it** -- see docs/design/mpsk.md §8.1; pass "
    "a\n"
    "    value only to pin one. The one AGC's noise bandwidth as a fraction "
    "of\n"
    "    the SLOWEST loop it feeds -- min(bn_carrier, bn_timing), not the\n"
    "    carrier's alone, since the AGC feeds the timing loop directly. Must "
    "be\n"
    "    in (0, 1) and construction refuses otherwise, because an AGC at or\n"
    "    above the bandwidth of a loop it feeds corrects the excursions that\n"
    "    loop is itself producing and the two integrate against each other; "
    "the\n"
    "    signal LEVEL is a slow property of the channel, not a disturbance "
    "to\n"
    "    reject at loop speed. Exposed rather than fixed because the right\n"
    "    separation depends on how fast the channel's level moves against "
    "how\n"
    "    fast its phase and timing do, which is a property of the link. The "
    "cold\n"
    "    start is not the loop's job either way -- the AGC seeds its gain "
    "from a\n"
    "    direct measurement -- so slow is cheap here.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``MpskReceiver: "
    "invalid\n"
    "    parameter (need m in {2,4,8}, sps >= m_out -- sps > 2*m_out on the\n"
    "    real-input MpskReceiverR, whose cascade runs behind a 2:1 halfband,\n"
    "    m_out even in [2, 8], 0 <= rrc_beta <= 1, rrc_span >= 1, num_phases "
    "a\n"
    "    power of two >= 2, bn >= 0 and zeta > 0 both finite, whose loop "
    "gains\n"
    "    come out finite, 0 < bn_agc_ratio < 1)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.track import MpskReceiver\n"
    ">>> obj = MpskReceiver()\n",
  .tp_methods = MpskReceiverObj_methods,
  .tp_getset  = MpskReceiver_getset,
  .tp_new     = MpskReceiverObj_new,
  .tp_init    = (initproc)MpskReceiverObj_init,
};
