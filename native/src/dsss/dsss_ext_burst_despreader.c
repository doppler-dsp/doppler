/* jm:generated dsss_ext_burst_despreader.c */
/*
 * dsss_ext_burst_despreader.c — BurstDespreader type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_burst_despreader_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* BurstDespreaderObject — wraps dp_burst_despreader_state_t *       */
/* ======================================================== */

#include "doppler/burst_despreader/burst_despreader_core.h"

typedef struct
{
  PyObject_HEAD dp_burst_despreader_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} BurstDespreaderObject;

static void
BurstDespreaderObj_dealloc (BurstDespreaderObject *self)
{
  if (self->handle)
    dp_burst_despreader_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
BurstDespreaderObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  BurstDespreaderObject *self
      = (BurstDespreaderObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
BurstDespreaderObj_init (BurstDespreaderObject *self, PyObject *args,
                         PyObject *kwds)
{
  static char *kwlist[]
      = { "code",       "sf",      "sps", "init_norm_freq", "init_chip_phase",
          "bn_carrier", "bn_code", NULL };
  PyObject          *code_obj        = NULL;
  PyObject          *sf_obj          = NULL;
  unsigned long long sf_raw          = 1;
  PyObject          *sps_obj         = NULL;
  unsigned long long sps_raw         = 2;
  double             init_norm_freq  = 0.0;
  double             init_chip_phase = 0.0;
  double             bn_carrier      = 0.05;
  double             bn_code         = 0.01;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OOdddd", kwlist, &code_obj,
                                    &sf_obj, &sps_obj, &init_norm_freq,
                                    &init_chip_phase, &bn_carrier, &bn_code))
    return -1;
  if (sf_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (sf_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      sf_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((sf_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || sf_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "sf: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t sf = (size_t)sf_raw;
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
  size_t         sps = (size_t)sps_raw;
  PyArrayObject *code_arr
      = jm_array_arg (code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      return -1;
    }
  size_t code_len = (size_t)PyArray_SIZE (code_arr);
  self->handle    = dp_burst_despreader_create (
      (const uint8_t *)PyArray_DATA (code_arr), code_len, sf, sps,
      init_norm_freq, init_chip_phase, bn_carrier, bn_code);
  Py_DECREF (code_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "BurstDespreader: invalid parameter (need a code of "
                       "at least sf chips, sf >= 1, sps >= 2, a finite "
                       "init_norm_freq and init_chip_phase, and bn_carrier "
                       "and bn_code within the loop filter's domain: each >= "
                       "0, finite, whose loop gains come out finite)");
      return -1;
    }
  return 0;
}

static PyObject *
BurstDespreaderObj_steps_max_out (BurstDespreaderObject *self,
                                  PyObject              *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_burst_despreader_steps_max_out (self->handle));
}

static PyObject *
BurstDespreaderObj_steps (BurstDespreaderObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
          return NULL;
        }
      size_t _omax    = dp_burst_despreader_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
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
        n_out = dp_burst_despreader_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "BurstDespreader.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_burst_despreader_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "BurstDespreader.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_burst_despreader_steps (_jm_h, x, x_len, _d0, _cap);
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
          "BurstDespreader.steps: wrote %zu elements into a buffer of %zu",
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
BurstDespreaderObj_bits_max_out (BurstDespreaderObject *self,
                                 PyObject              *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_burst_despreader_bits_max_out (self->handle));
}

static PyObject *
BurstDespreaderObj_bits (BurstDespreaderObject *self, PyObject *args,
                         PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
          return NULL;
        }
      size_t _omax    = dp_burst_despreader_bits_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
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
        n_out = dp_burst_despreader_bits (_jm_h, x, x_len, _ng0, _cap);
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
              "BurstDespreader.bits: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_burst_despreader_bits_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "BurstDespreader.bits: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_burst_despreader_bits (_jm_h, x, x_len, _d0, _cap);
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
          "BurstDespreader.bits: wrote %zu elements into a buffer of %zu",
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
BurstDespreaderObj_set_acq (BurstDespreaderObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "acq_code", "acq_reps", NULL };
  PyObject          *acq_code_obj = NULL;
  PyObject          *acq_reps_obj = NULL;
  unsigned long long acq_reps_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &acq_code_obj,
                                    &acq_reps_obj))
    return NULL;
  if (acq_reps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (acq_reps_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      acq_reps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((acq_reps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || acq_reps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "acq_reps: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         acq_reps     = (size_t)acq_reps_raw;
  PyArrayObject *acq_code_arr = jm_array_arg (
      acq_code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "acq_code");
  if (!acq_code_arr)
    {
      return NULL;
    }
  const uint8_t *acq_code     = (const uint8_t *)PyArray_DATA (acq_code_arr);
  size_t         acq_code_len = (size_t)PyArray_SIZE (acq_code_arr);
  if (!self->handle)
    {
      Py_DECREF (acq_code_arr);
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  int _rc = dp_burst_despreader_set_acq (self->handle, acq_code, acq_code_len,
                                         acq_reps);
  Py_DECREF (acq_code_arr);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_MemoryError, "%s (rc=%lld)",
                    "set_acq: the acquisition code could not be allocated; "
                    "the previous preamble stands",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
BurstDespreaderObj_reset (BurstDespreaderObject *self,
                          PyObject              *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  dp_burst_despreader_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
BurstDespreaderObj_state_bytes (BurstDespreaderObject *self,
                                PyObject              *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_burst_despreader_state_bytes (self->handle));
}

static PyObject *
BurstDespreaderObj_get_state (BurstDespreaderObject *self,
                              PyObject              *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  size_t    _n = dp_burst_despreader_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_burst_despreader_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
BurstDespreaderObj_set_state (BurstDespreaderObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_burst_despreader_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_burst_despreader_set_state (self->handle, PyBytes_AS_STRING (arg))
      != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
BurstDespreader_getprop_bn_carrier (BurstDespreaderObject *self,
                                    void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_despreader_get_bn_carrier (self->handle));
}
static int
BurstDespreader_setprop_bn_carrier (BurstDespreaderObject *self,
                                    PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return -1;
    }
  int _rc = dp_burst_despreader_set_bn_carrier (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "BurstDespreader: bn_carrier is outside the loop "
                    "filter's domain (need bn_carrier >= 0, finite, whose "
                    "loop gains come out finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
BurstDespreader_getprop_bn_code (BurstDespreaderObject *self,
                                 void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_despreader_get_bn_code (self->handle));
}
static int
BurstDespreader_setprop_bn_code (BurstDespreaderObject *self, PyObject *value,
                                 void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return -1;
    }
  int _rc = dp_burst_despreader_set_bn_code (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "BurstDespreader: bn_code is outside the loop filter's "
                    "domain (need bn_code >= 0, finite, whose loop gains "
                    "come out finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
BurstDespreader_getprop_norm_freq (BurstDespreaderObject *self,
                                   void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_despreader_get_norm_freq (self->handle));
}
static int
BurstDespreader_setprop_norm_freq (BurstDespreaderObject *self,
                                   PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return -1;
    }
  dp_burst_despreader_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
BurstDespreader_getprop_code_phase (BurstDespreaderObject *self,
                                    void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_despreader_get_code_phase (self->handle));
}
static PyObject *
BurstDespreader_getprop_lock_metric (BurstDespreaderObject *self,
                                     void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_despreader_get_lock_metric (self->handle));
}
static PyObject *
BurstDespreader_getprop_snr_est (BurstDespreaderObject *self,
                                 void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_despreader_get_snr_est (self->handle));
}
static PyObject *
BurstDespreader_getprop_lock_stat (BurstDespreaderObject *self,
                                   void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_despreader_get_lock_stat (self->handle));
}
static PyObject *
BurstDespreader_getprop_stat_n (BurstDespreaderObject *self,
                                void                  *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "BurstDespreader is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_despreader_get_stat_n (self->handle));
}

static PyGetSetDef BurstDespreader_getset[] = {
  { "bn_carrier", (getter)BurstDespreader_getprop_bn_carrier,
    (setter)BurstDespreader_setprop_bn_carrier,
    "Carrier (Costas) loop noise bandwidth, normalized to the symbol\n"
    "rate.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_burst_despreader_set_bn_carrier`` refuses\n"
    "    the value by returning non-zero. The exception message is\n"
    "    ``BurstDespreader: bn_carrier is outside the loop filter's domain\n"
    "    (need bn_carrier >= 0, finite, whose loop gains come out finite)``,\n"
    "    with the return code appended.\n",
    NULL },
  { "bn_code", (getter)BurstDespreader_getprop_bn_code,
    (setter)BurstDespreader_setprop_bn_code,
    "Code (DLL) loop noise bandwidth, normalized to the symbol rate.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_burst_despreader_set_bn_code`` refuses the\n"
    "    value by returning non-zero. The exception message is\n"
    "    ``BurstDespreader: bn_code is outside the loop filter's domain\n"
    "    (need bn_code >= 0, finite, whose loop gains come out finite)``,\n"
    "    with the return code appended.\n",
    NULL },
  { "norm_freq", (getter)BurstDespreader_getprop_norm_freq,
    (setter)BurstDespreader_setprop_norm_freq,
    "Current carrier frequency estimate, cycles/sample.\n", NULL },
  { "code_phase", (getter)BurstDespreader_getprop_code_phase, NULL,
    "Current tracked code phase within the symbol, chips.\n", NULL },
  { "lock_metric", (getter)BurstDespreader_getprop_lock_metric, NULL,
    "Lock indicator in [0,1]: the mean of |Re prompt|/|prompt| over every "
    "prompt of the burst (cumulative, not EMA). ~1 when phase-locked; ~2/pi "
    "(0.637) with no carrier.\n",
    NULL },
  { "snr_est", (getter)BurstDespreader_getprop_snr_est, NULL,
    "Post-despread SNR estimate over the burst, accumulate-then-ratio: (sum "
    "Re^2 - sum Im^2)/sum Im^2, clamped >= 0. This is the effective post-loop "
    "SNR (residual tracking jitter included) - the quantity that predicts "
    "demodulation performance; it converges to the AWGN-only A^2/sigma^2 as "
    "the loop bandwidths shrink.\n",
    NULL },
  { "lock_stat", (getter)BurstDespreader_getprop_lock_stat, NULL,
    "Calibrated whole-burst lock statistic R = sqrt(stat_n * sum Re^2 / sum "
    "Im^2) — the one-shot analog of the tracking loops' verify-counted "
    "detectors. Because the noise reference is estimated from as many samples "
    "as the signal sum, the exact H0 law is R^2 = stat_n * F(stat_n, stat_n): "
    "gate with R > sqrt(stat_n * det_threshold_f(pfa, stat_n)) — exact for "
    "every stat_n (a chi-square gate would realize tens of times the priced "
    "pfa). Payload prompts only; reset() re-arms.\n",
    NULL },
  { "stat_n", (getter)BurstDespreader_getprop_stat_n, NULL,
    "Number of prompts folded into the burst statistics so far.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
BurstDespreaderObj_destroy (BurstDespreaderObject *self,
                            PyObject              *Py_UNUSED (ignored))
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
      dp_burst_despreader_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
BurstDespreaderObj_enter (BurstDespreaderObject *self,
                          PyObject              *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
BurstDespreaderObj_exit (BurstDespreaderObject *self, PyObject *args)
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
      dp_burst_despreader_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef BurstDespreaderObj_methods[] = {

  { "steps", (PyCFunction)(void *)BurstDespreaderObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Despread a cf32 block; emit one complex prompt symbol per code period.\n"
    "\n"
    "Streams: a partial symbol is carried in state across calls. Each\n"
    "emitted symbol is the complex prompt integrate-and-dump (carrier-wiped,\n"
    "code-stripped) — its sign is the BPSK decision, its phase/magnitude the\n"
    "soft information. During a `dp_burst_despreader_set_acq` preamble no\n"
    "symbols are emitted (the loops are pulling in); payload symbols follow.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input CF32 samples, length x_len.\n"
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
    ">>> from doppler.dsss import BurstDespreader\n"
    ">>> from doppler.mpsk import mpsk_demap\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)  # length-31 code\n"
    ">>> bits = rng.integers(0, 2, 30).astype(np.uint8)   # payload bits\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1\n"
    ">>> syms = np.where(bits == 1, -1.0, 1.0)             # BPSK symbols\n"
    ">>> tx = np.concatenate(\n"
    "...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = BurstDespreader(code, sf=31, sps=4)\n"
    ">>> sym = d.steps(tx)                        # one prompt/symbol\n"
    ">>> sym.shape\n"
    "(30,)\n"
    ">>> hard = mpsk_demap(sym, m=2)               # BPSK decision\n"
    ">>> float(np.mean(hard != bits))             # payload recovered\n"
    "0.0\n" },
  { "steps_max_out", (PyCFunction)BurstDespreaderObj_steps_max_out,
    METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Upper bound on symbols `dp_burst_despreader_steps` can emit (0; the\n"
    "caller sizes the output buffer to the input length, which always\n"
    "suffices).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0, meaning \"size the output from the input length\" (one\n"
    "    symbol per sf*sps >= 2 input samples, so x_len is ample).\n" },
  { "bits", (PyCFunction)(void *)BurstDespreaderObj_bits,
    METH_VARARGS | METH_KEYWORDS,
    "bits(x, out) -> ndarray\n"
    "\n"
    "Despread a cf32 block; emit one hard BPSK bit per code period, by the "
    "library's one polarity: bit b is sent as 1 - 2b (mpsk_core.h), so a "
    "negative prompt is a 1. With a set_acq preamble the decisions are "
    "absolute (the preamble sets the phase); without one they are relative to "
    "the carrier phase handed in.\n"
    "\n"
    "Same streaming kernel as dp_burst_despreader_steps(), but emits the\n"
    "hard decision instead of the complex symbol.\n"
    "\n"
    "**Polarity is the library's one rule** (mpsk_core.h,\n"
    "dp_mpsk_bpsk_bit()): bit b is sent as `1 - 2b`, so a bit is 1 when\n"
    "Re(prompt) is NEGATIVE and 0 when it is zero or positive -- the inverse\n"
    "of dp_bin_to_nrz(), and the same decision dp_nrz_to_bin() makes. The\n"
    "decisions are absolute relative to the carrier phase the loop locks at.\n"
    "With a dp_burst_despreader_set_acq() preamble -- a known +1 -- that\n"
    "phase is the preamble's, so the payload decodes as sent from any\n"
    "starting phase, seeded or not (#2664). With no preamble the caller's\n"
    "phase is the reference: a burst at phase 0 decodes as sent and one at\n"
    "pi decodes complemented.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input CF32 samples, length x_len.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Output buffer for bits (>= max_out).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Number of hard bits written into out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDespreader\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> bits = rng.integers(0, 2, 30).astype(np.uint8)\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)\n"
    ">>> syms = np.where(bits == 1, -1.0, 1.0)\n"
    ">>> tx = np.concatenate(\n"
    "...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = BurstDespreader(code, sf=31, sps=4)\n"
    ">>> rec = d.bits(tx)                             # hard 0/1 per symbol\n"
    ">>> rec.shape\n"
    "(30,)\n"
    ">>> float(np.mean(rec != bits))          # raw: 1 - 2b at phase 0\n"
    "0.0\n"
    ">>> round(d.lock_metric, 3)\n"
    "1.0\n" },
  { "bits_max_out", (PyCFunction)BurstDespreaderObj_bits_max_out, METH_NOARGS,
    "bits_max_out() -> int\n"
    "\n"
    "Upper bound on bits `dp_burst_despreader_bits` can emit (0; see\n"
    "dp_burst_despreader_steps_max_out).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0, meaning \"size the output from the input length\".\n" },
  { "set_acq", (PyCFunction)(void *)BurstDespreaderObj_set_acq,
    METH_VARARGS | METH_KEYWORDS,
    "set_acq(acq_code, acq_reps) -> None\n"
    "\n"
    "Enable preamble-aided pull-in: track acq_reps periods of the (distinct) "
    "acq_code coherently before despreading the payload with the data code. "
    "The preamble is a known +1, so it also sets the payload's absolute "
    "phase: the payload is handed over at the preamble's phase from any "
    "starting phase, carrier seeded or not. Call before feeding the burst; "
    "clears when the preamble is consumed.\n"
    "\n"
    "Track acq_reps periods of acq_code coherently (the unmodulated,\n"
    "repeated acquisition preamble — a full ±pi phase discriminator, so the\n"
    "loops pull in even a wide residual) before switching to the data code\n"
    "for the payload. Call before feeding the burst; the acq mode clears\n"
    "automatically once the preamble is consumed, and re-arms on\n"
    "dp_burst_despreader_reset(). The tracked carrier frequency carries\n"
    "over: the carrier loop's integrator is rescaled to the symbol period\n"
    "now in force (the acq code's, or the data code's when this disables the\n"
    "preamble). NB: set_acq re-arms the PREAMBLE only — the cumulative burst\n"
    "statistics (lock_metric / snr_est / lock_stat / stat_n) are re-armed by\n"
    "dp_burst_despreader_reset(); call it between bursts.\n"
    "\n"
    "**The preamble sets the payload's absolute phase.** Every preamble\n"
    "symbol is the known +1 (bit 0 under `1 - 2b`), so at the handover the\n"
    "NCO is turned to the last preamble prompt's phase, and the payload\n"
    "starts there -- from any starting phase and with no carrier seed\n"
    "(#2664). Without it, a preamble too short to pull an offset in left the\n"
    "payload's Costas detector, which cannot tell 0 from pi, to lock at pi\n"
    "and complement every bit. Turning the NCO, not flipping bits, corrects\n"
    "the soft symbols and statistics too. The alternative, differential\n"
    "encoding, needs no reference but is not free: about twice the bit error\n"
    "rate, decoded coherently (docs/design/mpsk.md, \"A known reference\n"
    "resolves the ambiguity\"). A link with no preamble or sync word gets it\n"
    "from dp_mpsk_diff_map() / dp_mpsk_diff_demap() (Python: mpsk_diff_map /\n"
    "mpsk_diff_demap).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "acq_code : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Acquisition code (0/1), length acq_code_len; copied.\n"
    "acq_reps : int\n"
    "    Number of acq-code periods in the preamble. A NULL/empty acq_code\n"
    "    or `acq_reps == 0` disables the preamble (payload-only) and frees\n"
    "    any previous acq code.\n"
    "\n"
    "Raises\n"
    "------\n"
    "MemoryError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_acq: the acquisition code could not be allocated; the\n"
    "    previous preamble stands``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDespreader\n"
    ">>> rng = np.random.default_rng(5)\n"
    ">>> acq = rng.integers(0, 2, 128).astype(np.uint8)    # long acq code\n"
    ">>> data_code = rng.integers(0, 2, 32).astype(np.uint8)\n"
    ">>> pbits = rng.integers(0, 2, 40).astype(np.uint8)\n"
    ">>> asig = np.where(acq & 1, -1.0, 1.0)\n"
    ">>> dch = np.where(data_code & 1, -1.0, 1.0)\n"
    ">>> psyms = np.where(pbits == 1, -1.0, 1.0)\n"
    ">>> pre = np.concatenate([np.repeat(asig, 4) for _ in range(4)])\n"
    ">>> pay = np.concatenate([np.repeat(s * dch, 4) for s in psyms])\n"
    ">>> burst = np.concatenate([pre, pay]).astype(np.complex64)\n"
    ">>> t = np.arange(burst.size)\n"
    ">>> rx = (burst * np.exp(1j * (np.pi + 2 * np.pi * 4e-5 * t))\n"
    "...       ).astype(np.complex64)  # phase pi, offset NOT seeded\n"
    ">>> d = BurstDespreader(data_code, sf=32, sps=4)\n"
    ">>> d.set_acq(acq, 4)            # 4 preamble reps, pulls loops in\n"
    ">>> out = d.bits(rx)             # preamble emits nothing\n"
    ">>> out.shape                    # only the payload symbols come out\n"
    "(40,)\n"
    ">>> float(np.mean(out != pbits))  # raw: the preamble sets the phase\n"
    "0.0\n" },
  { "reset", (PyCFunction)BurstDespreaderObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the loops to the create-time phase/frequency; preserve config.\n"
    "\n"
    "Restores the carrier NCO to the seed frequency and the code phase to\n"
    "the seed chip, zeroes the loop accumulators, and clears the cumulative\n"
    "burst read-backs (lock_metric / snr_est / lock_stat / stat_n) — the\n"
    "spreading code and bandwidths are kept. Call it between bursts so each\n"
    "burst's statistics start clean; a prior dp_burst_despreader_set_acq()\n"
    "preamble is also re-armed.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDespreader\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)\n"
    ">>> syms = np.where(rng.integers(0, 2, 30) == 1, -1.0, 1.0)\n"
    ">>> tx = np.concatenate(\n"
    "...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> d = BurstDespreader(code, sf=31, sps=4)\n"
    ">>> first = d.bits(tx)\n"
    ">>> d.reset()                          # re-arm for a new burst\n"
    ">>> np.array_equal(first, d.bits(tx))  # same as a fresh object\n"
    "True\n" },
  { "state_bytes", (PyCFunction)BurstDespreaderObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the BurstDespreader has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)BurstDespreaderObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the BurstDespreader has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)BurstDespreaderObj_set_state, METH_O,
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
    "``RuntimeError`` if the BurstDespreader has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)BurstDespreaderObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)BurstDespreaderObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a BurstDespreader be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "BurstDespreader\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)BurstDespreaderObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the BurstDespreader.\n"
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

static PyTypeObject BurstDespreaderObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.BurstDespreader",
  .tp_basicsize                           = sizeof (BurstDespreaderObject),
  .tp_dealloc = (destructor)BurstDespreaderObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a burst despreader instance.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : NDArray[np.uint8]\n"
    "    Data spreading code (0/1 chips), length code_len; the first sf "
    "chips\n"
    "    are copied (only bit 0 of each byte is read: 0 -> +1, 1 -> -1).\n"
    "sf : int, default 1\n"
    "    Spreading factor: chips integrated per prompt symbol (default: 1).\n"
    "sps : int, default 2\n"
    "    Samples per chip (default: 2).\n"
    "init_norm_freq : float, default 0.0\n"
    "    Seed carrier frequency, cycles/sample — the acquisition estimate;\n"
    "    finite (default: 0.0).\n"
    "init_chip_phase : float, default 0.0\n"
    "    Seed code phase, chips; finite (default: 0.0).\n"
    "bn_carrier : float, default 0.05\n"
    "    Carrier (Costas) loop noise bandwidth, normalized to the symbol "
    "rate\n"
    "    (default: 0.05).\n"
    "bn_code : float, default 0.01\n"
    "    Code (DLL) loop noise bandwidth, normalized to the symbol rate\n"
    "    (default: 0.01).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``BurstDespreader:\n"
    "    invalid parameter (need a code of at least sf chips, sf >= 1, sps >= "
    "2,\n"
    "    a finite init_norm_freq and init_chip_phase, and bn_carrier and "
    "bn_code\n"
    "    within the loop filter's domain: each >= 0, finite, whose loop "
    "gains\n"
    "    come out finite)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import BurstDespreader\n"
    ">>> from doppler.mpsk import mpsk_demap\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> code = rng.integers(0, 2, 31).astype(np.uint8)  # length-31 code\n"
    ">>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1\n"
    ">>> bits = rng.integers(0, 2, 30).astype(np.uint8)    # payload bits\n"
    ">>> syms = np.where(bits == 1, -1.0, 1.0)             # BPSK symbols\n"
    ">>> tx = np.concatenate(\n"
    "...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)\n"
    ">>> b = BurstDespreader(code, sf=31, sps=4)           # 31 chips/symbol\n"
    ">>> sym = b.steps(tx)                        # one prompt/symbol\n"
    ">>> sym.shape\n"
    "(30,)\n"
    ">>> hard = mpsk_demap(sym, m=2)               # BPSK decision\n"
    ">>> float(np.mean(hard != bits))             # payload recovered\n"
    "0.0\n",
  .tp_methods = BurstDespreaderObj_methods,
  .tp_getset  = BurstDespreader_getset,
  .tp_new     = BurstDespreaderObj_new,
  .tp_init    = (initproc)BurstDespreaderObj_init,
};
