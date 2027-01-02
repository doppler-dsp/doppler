/* jm:generated track_ext_costas.c */
/*
 * track_ext_costas.c — Costas type for the track module.
 *
 * Included by track_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in track_ext_costas_extra.c.
 * Do NOT compile this file directly — only track_ext.c is compiled.
 */
/* ======================================================== */
/* CostasObject — wraps dp_costas_state_t *       */
/* ======================================================== */

#include "doppler/costas/costas_core.h"

typedef struct
{
  PyObject_HEAD dp_costas_state_t *handle;
  dp_costas_state_t *_jm_parked;          /* gh-2187: freed by tp_dealloc */
  jm_inflight_t      _jm_inflight;        /* gh-2272: GIL-free calls running */
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} CostasObject;

static void
CostasObj_dealloc (CostasObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_costas_destroy (self->handle);
  if (self->_jm_parked)
    dp_costas_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
CostasObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  CostasObject *self = (CostasObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
CostasObj_init (CostasObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "bn", "zeta", "init_norm_freq", "tsamps", "bn_fll", NULL };
  double             bn             = 0.05;
  double             zeta           = 0.707;
  double             init_norm_freq = 0.0;
  PyObject          *tsamps_obj     = NULL;
  unsigned long long tsamps_raw     = 64;
  double             bn_fll         = 0.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dddOd", kwlist, &bn, &zeta,
                                    &init_norm_freq, &tsamps_obj, &bn_fll))
    return -1;
  if (tsamps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (tsamps_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      tsamps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((tsamps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || tsamps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "tsamps: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t tsamps = (size_t)tsamps_raw;
  self->handle  = dp_costas_create (bn, zeta, init_norm_freq, tsamps, bn_fll);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Costas: invalid parameter (need bn >= 0 and zeta > "
                       "0, both finite, whose loop gains come out finite, "
                       "and bn_fll >= 0 and finite)");
      return -1;
    }
  return 0;
}

static PyObject *
CostasObj_steps_max_out (CostasObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_costas_steps_max_out (self->handle));
}

static PyObject *
CostasObj_steps (CostasObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
          return NULL;
        }
      size_t _omax    = dp_costas_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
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
        n_out = dp_costas_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "Costas.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_costas_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Costas.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_costas_steps (_jm_h, x, x_len, _d0, _cap);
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
                    "Costas.steps: wrote %zu elements into a buffer of %zu",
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
CostasObj_set_telemetry (CostasObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  int _rc = dp_costas_set_telemetry (self->handle, tlm, prefix, decim);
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
CostasObj_configure (CostasObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "bn", "zeta", NULL };
  double       bn        = 0.0;
  double       zeta      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &bn, &zeta))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  int _rc = dp_costas_configure (self->handle, bn, zeta);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "configure failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CostasObj_configure_lock (CostasObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  dp_costas_configure_lock (self->handle, up_thresh, down_thresh, n_up,
                            n_down);
  Py_RETURN_NONE;
}

static PyObject *
CostasObj_set_order (CostasObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "order", "bn", NULL };
  int          order     = 0;
  double       bn        = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "id", _kwlist, &order, &bn))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  int _rc = dp_costas_set_order (self->handle, order, bn);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Costas.set_order: order must be 2 or 3, bn >= 0 and "
                    "finite (at most 0.12 at order 3), and bn_fll must be 0 "
                    "for order 3",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CostasObj_reset (CostasObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  dp_costas_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
CostasObj_state_bytes (CostasObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_costas_state_bytes (self->handle));
}

static PyObject *
CostasObj_get_state (CostasObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  size_t    _n = dp_costas_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_costas_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
CostasObj_set_state (CostasObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_costas_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_costas_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Costas_getprop_bn (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_costas_get_bn (self->handle));
}
static int
Costas_setprop_bn (CostasObject *self, PyObject *value,
                   void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  int _rc = dp_costas_set_bn (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Costas: bn is outside the loop filter's domain (need bn "
                    ">= 0, finite, whose loop gains come out finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Costas_getprop_norm_freq (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_costas_get_norm_freq (self->handle));
}
static int
Costas_setprop_norm_freq (CostasObject *self, PyObject *value,
                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  dp_costas_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
Costas_getprop_lock_metric (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_costas_get_lock_metric (self->handle));
}
static PyObject *
Costas_getprop_locked (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_costas_get_locked (self->handle)));
}
static PyObject *
Costas_getprop_last_error (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_costas_get_last_error (self->handle));
}
static PyObject *
Costas_getprop_bn_fll (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_costas_get_bn_fll (self->handle));
}
static int
Costas_setprop_bn_fll (CostasObject *self, PyObject *value,
                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  int _rc = dp_costas_set_bn_fll (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Costas: bn_fll must be >= 0 and finite (0 = pure PLL), "
                    "and 0 at order 3",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Costas_getprop_order (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_costas_get_order (self->handle));
}
static PyObject *
Costas_getprop_norm_rate (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_costas_get_norm_rate (self->handle));
}
static int
Costas_setprop_norm_rate (CostasObject *self, PyObject *value,
                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return -1;
    }
  int _rc = dp_costas_set_norm_rate (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "Costas: norm_rate is held only at order 3 (set_order(3, "
                    "bn) first)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Costas_getprop__capsule (CostasObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Costas is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds Costas, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->lock),
                          "doppler.detection.lockdet", (PyObject *)self);
}

static PyGetSetDef Costas_getset[] = {
  { "bn", (getter)Costas_getprop_bn, (setter)Costas_setprop_bn,
    "PLL loop noise bandwidth currently in use.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_costas_set_bn`` refuses the value by\n"
    "    returning non-zero. The exception message is ``Costas: bn is\n"
    "    outside the loop filter's domain (need bn >= 0, finite, whose loop\n"
    "    gains come out finite)``, with the return code appended.\n",
    NULL },
  { "norm_freq", (getter)Costas_getprop_norm_freq,
    (setter)Costas_setprop_norm_freq,
    "Tracked carrier frequency: the NCO frequency register.\n", NULL },
  { "lock_metric", (getter)Costas_getprop_lock_metric, NULL,
    "Lock-metric EMA: |Re P|/|P| smoothed by DP_COSTAS_LOCK_ALPHA.\n", NULL },
  { "locked", (getter)Costas_getprop_locked, NULL,
    "Current carrier lock decision: True after the verify count of "
    "consecutive above-threshold symbols, False again after the drop count of "
    "consecutive below-threshold ones (see configure_lock).\n",
    NULL },
  { "last_error", (getter)Costas_getprop_last_error, NULL,
    "Last PLL discriminator output, the loop stress.\n", NULL },
  { "bn_fll", (getter)Costas_getprop_bn_fll, (setter)Costas_setprop_bn_fll,
    "FLL-assist bandwidth.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_costas_set_bn_fll`` refuses the value by\n"
    "    returning non-zero. The exception message is ``Costas: bn_fll must\n"
    "    be >= 0 and finite (0 = pure PLL), and 0 at order 3``, with the\n"
    "    return code appended.\n",
    NULL },
  { "order", (getter)Costas_getprop_order, NULL,
    "The active loop filter's order: 2 (the PI loop) or 3 (StateFilter); set "
    "with set_order().\n",
    NULL },
  { "norm_rate", (getter)Costas_getprop_norm_rate,
    (setter)Costas_setprop_norm_rate,
    "The carrier's rate the third-order filter holds, in cycles per sample "
    "per sample (R / fs**2 for R Hz/s at sample rate fs); 0 at order 2. "
    "Writable at order 3 only: it seeds the rate, as norm_freq seeds the "
    "frequency.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_costas_set_norm_rate`` refuses the value by\n"
    "    returning non-zero. The exception message is ``Costas: norm_rate is\n"
    "    held only at order 3 (set_order(3, bn) first)``, with the return\n"
    "    code appended.\n",
    NULL },
  { "_capsule", (getter)Costas_getprop__capsule, NULL,
    "This object's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
CostasObj_destroy (CostasObject *self, PyObject *Py_UNUSED (ignored))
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
CostasObj_enter (CostasObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
CostasObj_exit (CostasObject *self, PyObject *args)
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

static PyMethodDef CostasObj_methods[] = {

  { "steps", (PyCFunction)(void *)CostasObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "De-rotate a cf32 block with the integer-NCO carrier, coherently "
    "integrate over each tsamps-sample symbol, run the decision-directed "
    "Costas discriminator, and emit one complex prompt symbol per symbol.\n"
    "\n"
    "The streaming Python face of the loop. For every input sample it wipes\n"
    "the (tracked) carrier off x with the integer-phase NCO, sums the result\n"
    "into the coherent integrate-and-dump accumulator, and on each symbol\n"
    "boundary (one every tsamps samples) dumps the accumulator as the\n"
    "prompt, runs the BPSK Costas discriminator to steer the NCO frequency\n"
    "and phase, and appends the mean-scaled prompt to the output. Loop state\n"
    "carries across calls, so a long capture can be fed block by block;\n"
    "exactly one prompt symbol comes out per tsamps input samples.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples, one complex baseband sample each.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Prompt-symbol output buffer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of prompt symbols written to out (one per tsamps input\n"
    "    samples). On the Python face this is the recovered-symbol array.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Costas\n"
    ">>> tsamps = 16\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> bits = rng.integers(0, 2, 4000) * 2 - 1\n"
    ">>> sig = np.repeat(bits.astype(np.complex64), tsamps)\n"
    ">>> k = np.arange(len(sig))\n"
    ">>> rx = (sig * np.exp(2j * np.pi * 0.003 * k)).astype(np.complex64)\n"
    ">>> c = Costas(bn=0.05, zeta=0.707, tsamps=tsamps)\n"
    ">>> sym = c.steps(rx)             # one prompt per tsamps samples\n"
    ">>> sym.shape\n"
    "(4000,)\n"
    ">>> round(c.norm_freq, 4)         # pulled onto the 0.003 residual\n"
    "0.003\n"
    ">>> c.lock_metric > 0.9\n"
    "True\n" },
  { "steps_max_out", (PyCFunction)CostasObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Output capacity hint for dp_costas_steps(): always 0.\n"
    "\n"
    "The output is one prompt per tsamps inputs, so it never exceeds the\n"
    "input length; size out to the input length. A partial symbol carries\n"
    "across calls, so a block of `n` samples emits `(acc_n + n) / tsamps`\n"
    "prompts (integer division), up to one more than `n / tsamps`; a prompt\n"
    "past max_out still steers the loop but is dropped.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0 (no state-derived bound).\n" },
  { "set_telemetry", (PyCFunction)(void *)CostasObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the carrier\n"
    "loop's probes on it. Registers seven probes, emitted once per dumped\n"
    "symbol and further thinned by decim: \"<prefix>.lock\" (the |Re P|/|P|\n"
    "lock-metric EMA, 1 = phase-locked), \"<prefix>.e\" (the PLL "
    "discriminator\n"
    "output — the loop stress), \"<prefix>.freq\" (the NCO's frequency\n"
    "register, which holds the loop filter's integrator: the loop's\n"
    "frequency memory, cycles/sample), \"<prefix>.locked\" (the "
    "verify-counted\n"
    "lock decision, 0/1 — see dp_costas_configure_lock) and \"<prefix>.nco\"\n"
    "(the complete loop-filter output, the integrator plus the proportional\n"
    "term, cycles/sample — dp_costas_get_nco_freq(); its mean rides a\n"
    "frequency ramp with no lag, where \".freq\" lags by the loop's ramp\n"
    "error), \"<prefix>.freq_rate\" (the norm_rate property: the third-order\n"
    "filter's rate, cycles/sample^2 — dp_costas_get_norm_rate(); a loop's\n"
    "complete output includes every integrator) and \"<prefix>.order\" (the\n"
    "order property, 2 or 3, so a capture shows when a switch happened).\n"
    "Both are registered and emitted at either order, \".freq_rate\" reading\n"
    "exactly 0 at order 2, which holds no rate: the order can change on a\n"
    "live, attached loop (dp_costas_set_order()), so a probe present only at\n"
    "order 3 would make the probe table depend on when the attach happened.\n"
    "Passing NULL detaches.\n"
    "\n"
    "A record's `n` is the input sample whose arrival completed the symbol,\n"
    "whatever blocks the input came in: the probes are on the enable\n"
    "\"<prefix>.symbol\", numbered from the attach, and from a reset or a\n"
    "restored state on. \"<prefix>.locked\" is a flag and is recorded when "
    "it\n"
    "changes, not at every symbol (dp_tlm_probe_state()). Setup path, never\n"
    "hot: call before the producer thread starts stepping; the context is\n"
    "borrowed and must outlive the attachment (SPSC rules in\n"
    "dp_tlm/dp_tlm_core.h).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Telemetry context to attach, or NULL to detach.\n"
    "prefix : str\n"
    "    Probe-name prefix, e.g. \"car\" or \"ch0.car\"; at most 21 "
    "characters,\n"
    "    since \"<prefix>.freq_rate\" must fit the 31-character probe name.\n"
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
    ">>> import numpy as np\n"
    ">>> from doppler.track import Costas\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> c = Costas(bn=0.05, zeta=0.707, tsamps=64)\n"
    ">>> c.set_telemetry(tlm, \"car\")\n"
    ">>> sorted(tlm.probe_names)\n"
    "['car.e', 'car.freq', 'car.freq_rate', 'car.lock', 'car.locked', "
    "'car.nco', 'car.order']\n"
    ">>> x = np.ones(64 * 100, dtype=np.complex64)\n"
    ">>> _ = c.steps(x)\n"
    ">>> recs = tlm.read_dict()   # of a value, one per dumped symbol\n"
    ">>> len(recs[\"car.e\"]), len(recs[\"car.order\"])\n"
    "(100, 100)\n"
    ">>> len(recs[\"car.locked\"])   # of a flag, its first and each change\n"
    "2\n" },
  { "configure", (PyCFunction)(void *)CostasObj_configure,
    METH_VARARGS | METH_KEYWORDS,
    "configure(bn, zeta) -> None\n"
    "\n"
    "Recompute the loop gains for a new (bn, zeta); preserves the "
    "frequency/phase estimate. Raises ValueError, changing nothing, when (bn, "
    "zeta) is outside the loop filter's domain: bn >= 0 and zeta > 0, both "
    "finite, with finite gains.\n"
    "\n"
    "Re-derives the PI coefficients from the loop bandwidth and damping and\n"
    "installs them live. The NCO frequency, phase and loop integrator are\n"
    "left untouched, so a converged loop keeps tracking straight through the\n"
    "re-tune — narrow the bandwidth once pulled in for lower phase jitter,\n"
    "or widen it to chase a faster-moving residual.\n"
    "\n"
    "At order 3 both filters are retuned and both keep their estimates\n"
    "(frequency, and the third-order filter's rate); zeta reaches only the\n"
    "second-order filter, which has the damping argument.\n"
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
    "    ``configure failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import Costas\n"
    ">>> c = Costas(bn=0.05, zeta=0.707, init_norm_freq=0.01, tsamps=16)\n"
    ">>> c.configure(0.02, 1.0)              # narrow the loop, over-damp\n"
    ">>> (round(c.bn, 3), round(c.norm_freq, 3))  # new gains, est kept\n"
    "(0.02, 0.01)\n" },
  { "configure_lock", (PyCFunction)(void *)CostasObj_configure_lock,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock(up_thresh, down_thresh, n_up, n_down) -> None\n"
    "\n"
    "Re-tune the carrier lock detector: locked flips up after n_up "
    "consecutive dumped symbols with the lock-metric EMA above up_thresh, and "
    "drops after n_down consecutive symbols below down_thresh (level + time "
    "hysteresis; see detection.LockDet). The defaults (0.85/0.78, 8 up / 32 "
    "down) derive from the metric's no-carrier statistics: |Re P|/|P| "
    "averages 2/pi (~0.64) under H0 with an EMA-smoothed std of ~0.07, so the "
    "declare threshold sits ~3 sigma above the no-carrier mean. A live lock "
    "survives the re-tune; the in-flight verify run restarts.\n"
    "\n"
    "The always-on lock decision steps a verify-counted detector\n"
    "(lockdet_core.h) on the |Re P|/|P| lock-metric EMA once per dumped\n"
    "symbol: `locked` flips up after n_up consecutive symbols with the\n"
    "metric above up_thresh and drops after n_down consecutive symbols below\n"
    "down_thresh. The defaults derive from the metric's own H0 statistics —\n"
    "with no carrier, |Re P|/|P| = |cos(theta)| for a uniform theta, whose\n"
    "mean is 2/pi (~0.637) and per-symbol std ~0.31; the\n"
    "DP_COSTAS_LOCK_ALPHA = 0.1 EMA reduces that to ~0.071, so the default\n"
    "declare threshold 0.85 sits ~3 sigma above the no-carrier mean, with\n"
    "the drop threshold at 0.78 for level hysteresis and 8-up/32-down verify\n"
    "counts for time hysteresis (declare fast, drop reluctantly — the EMA\n"
    "already correlates adjacent looks, so the counts guard against\n"
    "band-edge dwell rather than compounding i.i.d. probabilities). A live\n"
    "lock survives the re-tune; the in-flight verify run restarts.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "up_thresh : float\n"
    "    Declare threshold on the lock-metric EMA.\n"
    "down_thresh : float\n"
    "    Drop threshold (<= up_thresh for level hysteresis).\n"
    "n_up : int\n"
    "    Consecutive above-threshold symbols to declare; clamped to >= 1.\n"
    "n_down : int\n"
    "    Consecutive below-threshold symbols to drop; clamped to >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import Costas\n"
    ">>> c = Costas(bn=0.05, zeta=0.707, tsamps=64)\n"
    ">>> c.locked\n"
    "False\n"
    ">>> c.configure_lock(0.9, 0.8, 4, 16)   # tighter declare, faster "
    "drop\n" },
  { "set_order", (PyCFunction)(void *)CostasObj_set_order,
    METH_VARARGS | METH_KEYWORDS,
    "set_order(order, bn) -> None\n"
    "\n"
    "Select the active loop filter on a live loop: order 2 (the PI loop every "
    "Costas starts on) or order 3 (StateFilter, which also tracks the "
    "carrier's rate), at loop bandwidth bn. The frequency estimate carries "
    "across; a new order-3 rate starts at 0 (norm_rate seeds one). Raises "
    "ValueError, changing nothing, for an order other than 2 or 3, a bn "
    "outside the loop's domain (bn >= 0 and finite at either order, and at "
    "most 0.12 at order 3), or order 3 while bn_fll > 0.\n"
    "\n"
    "What carries across (docs/design/costas.md section 3.2):\n"
    "\n"
    "- 2 to 3: the third-order filter is initialised at bn and takes the\n"
    "  frequency estimate `lf.integ`; its rate starts at 0\n"
    "  (dp_costas_set_norm_rate() seeds one).\n"
    "- 3 to 2: the PI loop takes the third-order filter's frequency\n"
    "  estimate; the rate is dropped.\n"
    "- Either way, and to the same order: `lf` is retuned to (bn, the\n"
    "  retained zeta), keeping its estimate; the NCO's phase and frequency,\n"
    "  the lock metric and decision, the FLL's previous prompt and the\n"
    "  integrate-and-dump are untouched, so the NCO frequency is continuous.\n"
    "\n"
    "Costas never chooses the order; the embedder does.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "order : int\n"
    "    2 or 3.\n"
    "bn : float\n"
    "    Loop noise bandwidth per update: in dp_loop_filter_params_ok() at\n"
    "    the retained zeta, and at order 3 also in\n"
    "    dp_state_filter_params_ok() at `t = 1`, which bounds it at 0.12.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``Costas.set_order: order must be 2 or 3, bn >= 0 and finite (at\n"
    "    most 0.12 at order 3), and bn_fll must be 0 for order 3``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import Costas\n"
    ">>> c = Costas(bn=0.05, zeta=0.707, init_norm_freq=0.01, tsamps=16)\n"
    ">>> c.set_order(3, 0.02)\n"
    ">>> c.order, round(c.norm_freq, 6), c.bn  # the estimate carries across\n"
    "(3, 0.01, 0.02)\n"
    ">>> c.norm_rate = 1e-9                    # seed the carrier's rate\n"
    ">>> round(c.norm_rate * 1e9, 9)\n"
    "1.0\n"
    ">>> c.set_order(2, 0.05)                  # back to the PI loop\n"
    ">>> c.order, c.norm_rate                  # the rate is dropped\n"
    "(2, 0.0)\n" },
  { "reset", (PyCFunction)CostasObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the loop to the create-time frequency/phase, keeping the "
    "configuration and the loop order; at order 3 the rate is zeroed.\n"
    "\n"
    "Drops the lock and rewinds the NCO, loop integrator and\n"
    "integrate-and-dump accumulators to the create-time seed frequency,\n"
    "while retaining the configured loop bandwidth, damping, lock-detector\n"
    "thresholds and loop order. At order 3 the rate is zeroed as well.\n"
    "Reprocess the same input after a reset and the output is bit-identical.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import Costas\n"
    ">>> tsamps = 16\n"
    ">>> rng = np.random.default_rng(3)\n"
    ">>> bits = rng.integers(0, 2, 1500) * 2 - 1\n"
    ">>> sig = np.repeat(bits.astype(np.complex64), tsamps)\n"
    ">>> k = np.arange(len(sig))\n"
    ">>> rx = (sig * np.exp(2j * np.pi * 0.002 * k)).astype(np.complex64)\n"
    ">>> c = Costas(bn=0.05, zeta=0.707, tsamps=tsamps)\n"
    ">>> _ = c.steps(rx)\n"
    ">>> round(c.norm_freq, 4) != 0.0     # loop pulled onto the residual\n"
    "True\n"
    ">>> c.reset()\n"
    ">>> c.norm_freq                       # back to the create-time seed\n"
    "0.0\n"
    ">>> c.lock_metric\n"
    "0.0\n" },
  { "state_bytes", (PyCFunction)CostasObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Costas has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)CostasObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the Costas has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)CostasObj_set_state, METH_O,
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
    "``RuntimeError`` if the Costas has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)CostasObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)CostasObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Costas be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Costas\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)CostasObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Costas.\n"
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

static PyTypeObject CostasObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.track.Costas",
  .tp_basicsize                           = sizeof (CostasObject),
  .tp_dealloc                             = (destructor)CostasObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Costas component.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bn : float, default 0.05\n"
    "    Loop noise bandwidth, of the closed loop given a unit-slope "
    "detector\n"
    "    (see LoopFilter). The detector's slope is 1 per radian at every "
    "signal\n"
    "    level and falls below 1 as the SNR per symbol falls (about 0.6 at 0 "
    "dB\n"
    "    for BPSK), so the delivered loop is narrower at low SNR.\n"
    "zeta : float, default 0.707\n"
    "    zeta constructor parameter.\n"
    "init_norm_freq : float, default 0.0\n"
    "    init_norm_freq constructor parameter.\n"
    "tsamps : int, default 64\n"
    "    tsamps constructor parameter.\n"
    "bn_fll : float, default 0.0\n"
    "    bn_fll constructor parameter.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Costas: invalid\n"
    "    parameter (need bn >= 0 and zeta > 0, both finite, whose loop gains\n"
    "    come out finite, and bn_fll >= 0 and finite)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.track import Costas\n"
    ">>> obj = Costas()\n",
  .tp_methods = CostasObj_methods,
  .tp_getset  = Costas_getset,
  .tp_new     = CostasObj_new,
  .tp_init    = (initproc)CostasObj_init,
};
