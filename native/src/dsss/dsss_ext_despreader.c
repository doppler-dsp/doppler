/* jm:generated dsss_ext_despreader.c */
/*
 * dsss_ext_despreader.c — Despreader type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_despreader_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* DespreaderObject — wraps dp_despreader_state_t *       */
/* ======================================================== */

#include "doppler/despreader/despreader_core.h"

typedef struct
{
  PyObject_HEAD dp_despreader_state_t *handle;
  dp_despreader_state_t *_jm_parked;      /* gh-2187: freed by tp_dealloc */
  jm_inflight_t          _jm_inflight;    /* gh-2272: GIL-free calls running */
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} DespreaderObject;

static void
DespreaderObj_dealloc (DespreaderObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_despreader_destroy (self->handle);
  if (self->_jm_parked)
    dp_despreader_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DespreaderObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DespreaderObject *self = (DespreaderObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DespreaderObj_init (DespreaderObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = {
    "code",    "sps",    "init_norm_freq", "init_chip", "bn_carrier",
    "bn_code", "bn_fll", "zeta",           "spacing",   "periods_per_bit",
    NULL
  };
  PyObject          *code_obj            = NULL;
  PyObject          *sps_obj             = NULL;
  unsigned long long sps_raw             = 4;
  double             init_norm_freq      = 0.0;
  double             init_chip           = 0.0;
  double             bn_carrier          = 0.05;
  double             bn_code             = 0.005;
  double             bn_fll              = 0.0;
  double             zeta                = 0.707;
  double             spacing             = 0.5;
  PyObject          *periods_per_bit_obj = NULL;
  unsigned long long periods_per_bit_raw = 1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OdddddddO", kwlist,
                                    &code_obj, &sps_obj, &init_norm_freq,
                                    &init_chip, &bn_carrier, &bn_code, &bn_fll,
                                    &zeta, &spacing, &periods_per_bit_obj))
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
  size_t sps = (size_t)sps_raw;
  if (periods_per_bit_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (periods_per_bit_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      periods_per_bit_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((periods_per_bit_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || periods_per_bit_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "periods_per_bit: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t         periods_per_bit = (size_t)periods_per_bit_raw;
  PyArrayObject *code_arr
      = jm_array_arg (code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      return -1;
    }
  size_t code_len = (size_t)PyArray_SIZE (code_arr);
  self->handle    = dp_despreader_create (
      (const uint8_t *)PyArray_DATA (code_arr), code_len, sps, init_norm_freq,
      init_chip, bn_carrier, bn_code, bn_fll, zeta, spacing, periods_per_bit);
  Py_DECREF (code_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Despreader: invalid parameter (need a non-empty "
                       "code; for the code loop a finite init_chip, bn_code "
                       ">= 0 and zeta > 0 both finite, whose loop gains come "
                       "out finite, and 0 < spacing < len(code)/2; for the "
                       "carrier loop bn_carrier >= 0, finite, whose loop "
                       "gains come out finite, and bn_fll >= 0 and finite)");
      return -1;
    }
  return 0;
}

static PyObject *
DespreaderObj_steps_max_out (DespreaderObject *self,
                             PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_despreader_steps_max_out (self->handle));
}

static PyObject *
DespreaderObj_steps (DespreaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
          return NULL;
        }
      size_t _omax    = dp_despreader_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
        n_out = dp_despreader_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "Despreader.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_despreader_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Despreader.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_despreader_steps (_jm_h, x, x_len, _d0, _cap);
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
          "Despreader.steps: wrote %zu elements into a buffer of %zu",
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
DespreaderObj_bits_max_out (DespreaderObject *self,
                            PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_despreader_bits_max_out (self->handle));
}

static PyObject *
DespreaderObj_bits (DespreaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
          return NULL;
        }
      size_t _omax    = dp_despreader_bits_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
        n_out = dp_despreader_bits (_jm_h, x, x_len, _ng0, _cap);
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
              "Despreader.bits: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_despreader_bits_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Despreader.bits: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_despreader_bits (_jm_h, x, x_len, _d0, _cap);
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
                    "Despreader.bits: wrote %zu elements into a buffer of %zu",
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
DespreaderObj_set_telemetry (DespreaderObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  int _rc = dp_despreader_set_telemetry (self->handle, tlm, prefix, decim);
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
DespreaderObj_configure_carrier_lock (DespreaderObject *self, PyObject *args,
                                      PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  dp_despreader_configure_carrier_lock (self->handle, up_thresh, down_thresh,
                                        n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
DespreaderObj_configure_code_lock (DespreaderObject *self, PyObject *args,
                                   PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  int _rc = dp_despreader_configure_code_lock (self->handle, pfa, n_looks,
                                               ref_snr_db);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "configure_code_lock failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DespreaderObj_reset (DespreaderObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  dp_despreader_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DespreaderObj_state_bytes (DespreaderObject *self,
                           PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_despreader_state_bytes (self->handle));
}

static PyObject *
DespreaderObj_get_state (DespreaderObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  size_t    _n = dp_despreader_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_despreader_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
DespreaderObj_set_state (DespreaderObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_despreader_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_despreader_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Despreader_getprop_norm_freq (DespreaderObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_despreader_get_norm_freq (self->handle));
}
static int
Despreader_setprop_norm_freq (DespreaderObject *self, PyObject *value,
                              void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return -1;
    }
  dp_despreader_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
Despreader_getprop_code_phase (DespreaderObject *self,
                               void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_despreader_get_code_phase (self->handle));
}
static PyObject *
Despreader_getprop_code_rate (DespreaderObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_despreader_get_code_rate (self->handle));
}
static PyObject *
Despreader_getprop_lock_metric (DespreaderObject *self,
                                void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_despreader_get_lock_metric (self->handle));
}
static PyObject *
Despreader_getprop_carrier_locked (DespreaderObject *self,
                                   void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyBool_FromLong (
      (long)(dp_despreader_get_carrier_locked (self->handle)));
}
static PyObject *
Despreader_getprop_code_locked (DespreaderObject *self,
                                void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyBool_FromLong (
      (long)(dp_despreader_get_code_locked (self->handle)));
}
static PyObject *
Despreader_getprop_bit_phase (DespreaderObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_despreader_get_bit_phase (self->handle));
}
static PyObject *
Despreader_getprop_bn_carrier (DespreaderObject *self,
                               void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_despreader_get_bn_carrier (self->handle));
}
static int
Despreader_setprop_bn_carrier (DespreaderObject *self, PyObject *value,
                               void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return -1;
    }
  int _rc = dp_despreader_set_bn_carrier (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Despreader: bn_carrier is outside the loop filter's "
                    "domain (need bn_carrier >= 0, finite, whose loop gains "
                    "come out finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Despreader_getprop_bn_code (DespreaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_despreader_get_bn_code (self->handle));
}
static int
Despreader_setprop_bn_code (DespreaderObject *self, PyObject *value,
                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return -1;
    }
  int _rc = dp_despreader_set_bn_code (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Despreader: bn_code is outside the loop filter's domain "
                    "(need bn_code >= 0, finite, whose loop gains come out "
                    "finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Despreader_getprop_code_lock (DespreaderObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds Despreader, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->code.lock),
                          "doppler.detection.lockdet", (PyObject *)self);
}
static PyObject *
Despreader_getprop_carrier_lock (DespreaderObject *self,
                                 void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Despreader is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds Despreader, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->car.lock),
                          "doppler.detection.lockdet", (PyObject *)self);
}

static PyGetSetDef Despreader_getset[] = {
  { "norm_freq", (getter)Despreader_getprop_norm_freq,
    (setter)Despreader_setprop_norm_freq,
    "The carrier loop's tracked frequency, cycles/sample.\n", NULL },
  { "code_phase", (getter)Despreader_getprop_code_phase, NULL,
    "The code loop's current prompt code phase, chips.\n", NULL },
  { "code_rate", (getter)Despreader_getprop_code_rate, NULL,
    "Chips the embedded DLL advances per nominal chip: ~1.0, and its "
    "departure from 1 is the code-rate (clock) offset being tracked.\n",
    NULL },
  { "lock_metric", (getter)Despreader_getprop_lock_metric, NULL,
    "The embedded Costas loop's lock statistic: the EMA of |Re P|/|P| over "
    "the prompt correlations, 1 when locked. `carrier_locked` is the "
    "de-chattered decision made on it.\n",
    NULL },
  { "carrier_locked", (getter)Despreader_getprop_carrier_locked, NULL,
    "Carrier lock decision: the embedded Costas loop's verify-counted "
    "detector on its lock-metric EMA (True = locked; see "
    "Costas.configure_lock).\n",
    NULL },
  { "code_locked", (getter)Despreader_getprop_code_locked, NULL,
    "Code lock decision: the embedded DLL's verify-counted CFAR detector "
    "(True = locked; see Dll.configure_lock). Live in composition — the "
    "despreader runs the same always-on detector Dll.steps does.\n",
    NULL },
  { "bit_phase", (getter)Despreader_getprop_bit_phase, NULL,
    "The detected data-bit boundary, in code periods.\n", NULL },
  { "bn_carrier", (getter)Despreader_getprop_bn_carrier,
    (setter)Despreader_setprop_bn_carrier,
    "Carrier loop noise bandwidth, normalized to the code-period (symbol)\n"
    "rate.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_despreader_set_bn_carrier`` refuses the\n"
    "    value by returning non-zero. The exception message is ``Despreader:\n"
    "    bn_carrier is outside the loop filter's domain (need bn_carrier >=\n"
    "    0, finite, whose loop gains come out finite)``, with the return\n"
    "    code appended.\n",
    NULL },
  { "bn_code", (getter)Despreader_getprop_bn_code,
    (setter)Despreader_setprop_bn_code,
    "Code loop noise bandwidth, normalized to the code-period rate.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_despreader_set_bn_code`` refuses the value\n"
    "    by returning non-zero. The exception message is ``Despreader:\n"
    "    bn_code is outside the loop filter's domain (need bn_code >= 0,\n"
    "    finite, whose loop gains come out finite)``, with the return code\n"
    "    appended.\n",
    NULL },
  { "code_lock", (getter)Despreader_getprop_code_lock, NULL,
    "The code loop's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { "carrier_lock", (getter)Despreader_getprop_carrier_lock, NULL,
    "The carrier loop's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
DespreaderObj_destroy (DespreaderObject *self, PyObject *Py_UNUSED (ignored))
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
DespreaderObj_enter (DespreaderObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DespreaderObj_exit (DespreaderObject *self, PyObject *args)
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

static PyMethodDef DespreaderObj_methods[] = {

  { "steps", (PyCFunction)(void *)DespreaderObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Track carrier + code and despread a cf32 block: wipe the carrier "
    "(Costas) a run at a time, correlate early/prompt/late against the code "
    "(DLL), update both loops each code period, and emit one complex prompt "
    "symbol per period. Where a stream is split into calls moves the last "
    "bits of the prompts.\n"
    "\n"
    "The continuous kernel: per input sample it wipes the carrier (Costas\n"
    "NCO) and correlates the de-rotated sample against the early/prompt/late\n"
    "code taps (DLL); per code period it dumps the prompt\n"
    "integrate-and-dump, updates the code loop on the early/late envelopes\n"
    "and the carrier loop on the same prompt, and emits that prompt. A\n"
    "partial period is carried in state across calls, so a long stream can\n"
    "be fed in blocks; where it is split moves the last bits of the prompts.\n"
    "Each emitted symbol's sign is the BPSK decision; its phase and\n"
    "magnitude are the soft information.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input CF32 samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer for prompt symbols (>= max_out).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of prompt symbols written into out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Despreader\n"
    ">>> from doppler.mpsk import mpsk_demap\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)  # one code period\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)            # 0 -> +1, 1 -> -1\n"
    ">>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit / period\n"
    ">>> syms = np.where(bits == 1, -1.0, 1.0)\n"
    ">>> rx = np.concatenate(\n"
    "...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = Despreader(code=code, sps=4)\n"
    ">>> prompt = d.steps(rx)                 # one prompt per code period\n"
    ">>> hard = mpsk_demap(prompt, m=2)          # negative is a 1\n"
    ">>> float(np.mean(hard != bits[:hard.size]))   # payload recovered\n"
    "0.0\n" },
  { "steps_max_out", (PyCFunction)DespreaderObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "No fixed cap on steps() output (one prompt per code period, so never\n"
    "more prompts than input samples).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0, meaning \"no fixed capacity\": size the output to the "
    "input\n"
    "    length.\n" },
  { "bits", (PyCFunction)(void *)DespreaderObj_bits,
    METH_VARARGS | METH_KEYWORDS,
    "bits(x, out) -> ndarray\n"
    "\n"
    "Same tracking kernel as steps(), but bit-sync the per-period prompts "
    "into hard data bits: periods_per_bit prompts are coherently summed "
    "across each detected bit boundary and one 0/1 bit is emitted per data "
    "bit, by the library's one polarity: bit b is sent as 1 - 2b "
    "(mpsk_core.h), so a negative summed prompt is a 1.\n"
    "\n"
    "The same tracking kernel as dp_despreader_steps(), followed by bit\n"
    "synchronisation: the per-period prompts are coherently summed across\n"
    "each detected bit boundary (a data bit spans periods_per_bit code\n"
    "periods) and one hard 0/1 bit is emitted per data bit. The bit boundary\n"
    "is estimated on-line from the prompt sign-flip histogram. The first\n"
    "(partial) bit after create or reset is not emitted; with\n"
    "periods_per_bit == 1 every prompt yields one bit.\n"
    "\n"
    "**Polarity is the library's one rule** (mpsk_core.h,\n"
    "dp_mpsk_bpsk_bit()): bit b is sent as `1 - 2b`, so a bit is 1 when its\n"
    "summed Re(prompt) is NEGATIVE and 0 when it is zero or positive -- the\n"
    "inverse of dp_bin_to_nrz(), and the same decision dp_nrz_to_bin()\n"
    "makes. The carrier loop is a Costas loop, so the decisions are absolute\n"
    "relative to the phase it locks at: a carrier that arrives at phase 0\n"
    "decodes as sent, one at pi decodes complemented, and a loop pulling in\n"
    "from an unseeded offset may land on either. Resolving that is a sync\n"
    "word's job (see doppler.detection.SyncFinder's `inverted`), not this\n"
    "object's.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input CF32 samples.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Output buffer for hard bits, 0/1 (>= max_out).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Number of data bits written into out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Despreader\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)\n"
    ">>> bits = rng.integers(0, 2, 40).astype(np.uint8)\n"
    ">>> syms = np.where(bits == 1, -1.0, 1.0)\n"
    ">>> rx = np.concatenate(\n"
    "...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = Despreader(code=code, sps=4)\n"
    ">>> data = d.bits(rx)                       # hard data bits\n"
    ">>> float(np.mean(data != bits[:data.size]))  # raw: 1 - 2b at phase 0\n"
    "0.0\n"
    ">>> d.reset()\n"
    ">>> flipped = d.bits(-rx)                   # the same carrier at pi\n"
    ">>> bool(np.all(flipped == 1 - bits[:flipped.size]))   # complemented\n"
    "True\n" },
  { "bits_max_out", (PyCFunction)DespreaderObj_bits_max_out, METH_NOARGS,
    "bits_max_out() -> int\n"
    "\n"
    "No fixed cap on bits() output (at most one bit per code period, so\n"
    "never more bits than input samples).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0, meaning \"no fixed capacity\": size the output to the "
    "input\n"
    "    length.\n" },
  { "set_telemetry", (PyCFunction)(void *)DespreaderObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context across the despreader. Pure\n"
    "forwarder — the despreader registers no probes of its own: the carrier\n"
    "loop registers \"<prefix>.car.lock\" / \".e\" / \".freq\" / \".locked\" "
    "/\n"
    "\".nco\" / \".freq_rate\" / \".order\" and the code loop registers\n"
    "\"<prefix>.code.e\" / \".rate\" / \".lock\" / \".locked\" / \".nco\" /\n"
    "\".prompt_amp\" / \".offset_pwr\" / \".early\" / \".late\" (the "
    "\".locked\" pair\n"
    "are the loops' verify-counted lockdet decisions, 0/1; \".freq\" / "
    "\".rate\"\n"
    "the filters' integrators and \".nco\" their complete commands, see\n"
    "dp_costas_set_telemetry() and dp_dll_set_telemetry()) — sixteen probes,\n"
    "all thinned by decim and emitted once per code period (the despreader\n"
    "flushes both loops at its per-period update). A record's `n` is the\n"
    "input sample whose arrival completed the period, whatever blocks the\n"
    "input came in: both loops' probes are on the enable \"<prefix>.epoch\",\n"
    "numbered from the attach, and from a reset or a restored state on. The\n"
    "two \".locked\" flags are recorded when they change, not at every "
    "period\n"
    "(dp_tlm_probe_state()). Passing NULL detaches both loops. Setup path,\n"
    "never hot; the context is borrowed and must outlive the attachment\n"
    "(SPSC rules in dp_tlm/dp_tlm_core.h).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"ch0\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th code period; >= 1.\n"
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
    ">>> from doppler.dsss import Despreader\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> code = (np.arange(31) % 2).astype(np.uint8)\n"
    ">>> ch = Despreader(code=code, sps=4)\n"
    ">>> ch.set_telemetry(tlm, \"ch0\")\n"
    ">>> names = sorted(tlm.probe_names)\n"
    ">>> names[:7]\n"
    "['ch0.car.e', 'ch0.car.freq', 'ch0.car.freq_rate', 'ch0.car.lock', "
    "'ch0.car.locked', 'ch0.car.nco', 'ch0.car.order']\n"
    ">>> names[7:]\n"
    "['ch0.code.e', 'ch0.code.early', 'ch0.code.late', 'ch0.code.lock', "
    "'ch0.code.locked', 'ch0.code.nco', 'ch0.code.offset_pwr', "
    "'ch0.code.prompt_amp', 'ch0.code.rate']\n"
    ">>> chips = 1.0 - 2.0 * (np.arange(31) % 2)\n"
    ">>> x = np.tile(np.repeat(chips, 4), 40).astype(np.complex64)\n"
    ">>> _ = ch.steps(x)\n"
    ">>> recs = tlm.read_dict()   # of a value, one per code period\n"
    ">>> len(recs[\"ch0.car.e\"]), len(recs[\"ch0.code.e\"])\n"
    "(39, 39)\n"
    ">>> len(recs[\"ch0.code.locked\"])   # of a flag, its first and each "
    "change\n"
    "1\n" },
  { "configure_carrier_lock",
    (PyCFunction)(void *)DespreaderObj_configure_carrier_lock,
    METH_VARARGS | METH_KEYWORDS,
    "configure_carrier_lock(up_thresh, down_thresh, n_up, n_down) -> None\n"
    "\n"
    "Re-tune the embedded carrier loop's lock detector directly: forwards to "
    "the Costas loop's configure_lock (locked flips up after n_up consecutive "
    "symbols with the lock-metric EMA above up_thresh, and drops after n_down "
    "consecutive symbols below down_thresh; see Costas.configure_lock). "
    "Symmetric with the carrier_locked state property: state is readable, so "
    "config should be writable too, rather than forcing a caller who needs "
    "this control to drop to raw Dll+Costas composition.\n"
    "\n"
    "Thin forwarder to dp_costas_configure_lock() on the embedded Costas\n"
    "loop — symmetric with dp_despreader_get_carrier_locked() exposing its\n"
    "state: state is readable, so config should be writable too, rather than\n"
    "forcing a caller who needs this control to drop to raw Dll+Costas\n"
    "composition instead of Despreader. See dp_costas_configure_lock() for\n"
    "the parameter semantics.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "up_thresh : float\n"
    "    Declare threshold on the lock-metric EMA.\n"
    "down_thresh : float\n"
    "    Drop threshold (<= up_thresh for level hysteresis).\n"
    "n_up : int\n"
    "    Consecutive above-threshold symbols to declare.\n"
    "n_down : int\n"
    "    Consecutive below-threshold symbols to drop.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Despreader\n"
    ">>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)\n"
    ">>> d.configure_carrier_lock(0.9, 0.8, 4, 16)  # tighter "
    "declare/drop\n" },
  { "configure_code_lock",
    (PyCFunction)(void *)DespreaderObj_configure_code_lock,
    METH_VARARGS | METH_KEYWORDS,
    "configure_code_lock(pfa, n_looks, ref_snr_db) -> None\n"
    "\n"
    "Re-tune the embedded code loop's lock detector: forwards to the DLL's "
    "configure_lock (see Dll.configure_lock) -- the derived (pfa-style) entry "
    "point, matching Despreader's role as the easy composed API (Dll's raw "
    "escape hatch, configure_lock_raw, stays a Dll-only control for a caller "
    "that composes Dll+Costas directly). Raises ValueError for pfa outside "
    "(0, 1).\n"
    "\n"
    "Thin forwarder to dp_dll_configure_lock() on the embedded DLL — the\n"
    "derived (pfa-style) entry point, matching Despreader's role as the\n"
    "\"easy\" composed API (Dll's raw escape hatch,\n"
    "dp_dll_configure_lock_raw(), stays a Dll-only control for a caller that\n"
    "composes Dll+Costas directly). See dp_dll_configure_lock() for the\n"
    "parameter semantics.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pfa : float\n"
    "    Per-decision false-alarm probability, in (0, 1).\n"
    "n_looks : int\n"
    "    Non-coherent integration depth N (looks); clamped >= 1.\n"
    "ref_snr_db : float, default 0.0\n"
    "    Noise-reference estimator SNR in dB (> 0), or 0 to derive from\n"
    "    n_looks (see dp_dll_configure_lock()).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``configure_code_lock failed``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Despreader\n"
    ">>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)\n"
    ">>> d.configure_code_lock(1e-3, 20)\n"
    ">>> d.code_locked\n"
    "False\n"
    ">>> d.configure_code_lock(2.0, 20)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: configure_code_lock failed (rc=-4)\n" },
  { "reset", (PyCFunction)DespreaderObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed both loops to the create-time frequency/phase; preserve config.\n"
    "\n"
    "Restores the carrier NCO to init_norm_freq and the code phase to\n"
    "init_chip, zeroes the loop-filter accumulators and the bit-sync\n"
    "histogram, and clears the lock detectors — the spreading code and every\n"
    "configured bandwidth are preserved. Use it to re-run the same\n"
    "despreader over an independent stream and get a fresh instance's\n"
    "result.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Despreader\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)\n"
    ">>> syms = np.where(rng.integers(0, 2, 40) == 1, -1.0, 1.0)\n"
    ">>> rx = np.concatenate(\n"
    "...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = Despreader(code=code, sps=4)\n"
    ">>> first = d.bits(rx)\n"
    ">>> d.reset()                          # re-seed to acquisition\n"
    ">>> np.array_equal(first, d.bits(rx))  # same result as a fresh object\n"
    "True\n" },
  { "state_bytes", (PyCFunction)DespreaderObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Despreader has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)DespreaderObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the Despreader has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)DespreaderObj_set_state, METH_O,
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
    "``RuntimeError`` if the Despreader has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)DespreaderObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)DespreaderObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Despreader be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Despreader\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DespreaderObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Despreader.\n"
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

static PyTypeObject DespreaderObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.Despreader",
  .tp_basicsize                           = sizeof (DespreaderObject),
  .tp_dealloc                             = (destructor)DespreaderObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a continuous DSSS despreader (COPIES code).\n"
    "\n"
    "A complete tracking despreader for a continuous DSSS-BPSK stream: it\n"
    "composes a Costas carrier loop and an early/prompt/late DLL code loop "
    "over\n"
    "a single shared per-sample integrate-and-dump. Seed it from acquisition\n"
    "(the coarse carrier frequency and code phase) and the loops track the\n"
    "residual; steps() emits one prompt symbol per code period, and bits()\n"
    "bit-syncs those prompts into hard data bits (a data bit spans\n"
    "periods_per_bit code periods).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : NDArray[np.uint8]\n"
    "    Spreading code (0/1 chips), one period; copied.\n"
    "sps : int, default 4\n"
    "    Samples per chip.\n"
    "init_norm_freq : float, default 0.0\n"
    "    Seed carrier frequency, cycles/sample (the acquisition estimate).\n"
    "init_chip : float, default 0.0\n"
    "    Seed code phase, chips (the acquisition estimate).\n"
    "bn_carrier : float, default 0.05\n"
    "    Carrier loop noise bandwidth, normalized to the code-period "
    "(symbol)\n"
    "    rate.\n"
    "bn_code : float, default 0.005\n"
    "    Code loop noise bandwidth, normalized to the code-period rate. A "
    "code\n"
    "    Doppler is tracked with zero steady-state error whatever its size "
    "(the\n"
    "    integrator holds the rate); only the acquisition transient of an\n"
    "    unseeded step is bounded: its phase peak near (rate step) / wn, wn = "
    "8\n"
    "    zeta bn_code / (4 zeta^2 + 1), must stay inside the correlation\n"
    "    triangle, since the discriminator is not periodic. Measured at the\n"
    "    default 0.005 (wn 0.0094): held to twice wn, lost from 2.8, where\n"
    "    `delta * code_len` chips per period is 7e-5 at 127 chips and 9e-6 "
    "at\n"
    "    1023. Past that, seed the rate or widen `bn_code` (see\n"
    "    dp_dll_create()).\n"
    "bn_fll : float, default 0.0\n"
    "    Carrier FLL-assist bandwidth (0 = pure PLL); set > 0 for "
    "FLL-assisted\n"
    "    carrier pull-in.\n"
    "zeta : float, default 0.707\n"
    "    Damping factor shared by both second-order loops.\n"
    "spacing : float, default 0.5\n"
    "    DLL early/late correlator tap offset, chips.\n"
    "periods_per_bit : int, default 1\n"
    "    Code periods per data bit (1 = one bit per period).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Despreader: "
    "invalid\n"
    "    parameter (need a non-empty code; for the code loop a finite "
    "init_chip,\n"
    "    bn_code >= 0 and zeta > 0 both finite, whose loop gains come out\n"
    "    finite, and 0 < spacing < len(code)/2; for the carrier loop "
    "bn_carrier\n"
    "    >= 0, finite, whose loop gains come out finite, and bn_fll >= 0 and\n"
    "    finite)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Despreader\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)   # one code period\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1\n"
    ">>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit/period\n"
    ">>> syms = np.where(bits == 1, -1.0, 1.0)\n"
    ">>> rx = np.concatenate(\n"
    "...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = Despreader(code, sps=4)          # seed a fresh tracking loop\n"
    ">>> data = d.bits(rx)                        # hard data bits, 1/period\n"
    ">>> float(np.mean(data != bits[:data.size]))  # raw: phase 0 is known\n"
    "0.0\n",
  .tp_methods = DespreaderObj_methods,
  .tp_getset  = Despreader_getset,
  .tp_new     = DespreaderObj_new,
  .tp_init    = (initproc)DespreaderObj_init,
};
