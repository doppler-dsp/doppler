/* jm:generated track_ext_symsync.c */
/*
 * track_ext_symsync.c — SymbolSync type for the track module.
 *
 * Included by track_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in track_ext_symsync_extra.c.
 * Do NOT compile this file directly — only track_ext.c is compiled.
 */
/* ======================================================== */
/* SymbolSyncObject — wraps dp_symsync_state_t *       */
/* ======================================================== */

#include "doppler/symsync/symsync_core.h"

typedef struct
{
  PyObject_HEAD dp_symsync_state_t *handle;
  dp_symsync_state_t *_jm_parked;         /* gh-2187: freed by tp_dealloc */
  jm_inflight_t       _jm_inflight;       /* gh-2272: GIL-free calls running */
  PyObject *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
} SymbolSyncObject;

static void
SymbolSyncObj_dealloc (SymbolSyncObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_symsync_destroy (self->handle);
  if (self->_jm_parked)
    dp_symsync_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
SymbolSyncObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  SymbolSyncObject *self = (SymbolSyncObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
SymbolSyncObj_init (SymbolSyncObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]  = { "sps", "bn", "zeta", "order", "ted", NULL };
  PyObject          *sps_obj   = NULL;
  unsigned long long sps_raw   = 4;
  double             bn        = 0.01;
  double             zeta      = 0.707;
  const char        *order_str = "cubic";
  const char        *ted_str   = "gardner";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|Oddss", kwlist, &sps_obj,
                                    &bn, &zeta, &order_str, &ted_str))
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
  int    order = 0;
  if (strcmp (order_str, "linear") == 0)
    order = 0;
  else if (strcmp (order_str, "parabolic") == 0)
    order = 1;
  else if (strcmp (order_str, "cubic") == 0)
    order = 2;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "order must be one of \"linear\", \"parabolic\", "
                    "\"cubic\", got '%s'",
                    order_str);
      return -1;
    }
  int ted = 0;
  if (strcmp (ted_str, "gardner") == 0)
    ted = 0;
  else if (strcmp (ted_str, "dttl") == 0)
    ted = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "ted must be one of \"gardner\", \"dttl\", got '%s'",
                    ted_str);
      return -1;
    }
  self->handle = dp_symsync_create (sps, bn, zeta, order, ted);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "SymbolSync: invalid parameter (need bn >= 0 and zeta "
                       "> 0, both finite, whose loop gains come out finite)");
      return -1;
    }
  return 0;
}

static PyObject *
SymbolSyncObj_steps_max_out (SymbolSyncObject *self,
                             PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_symsync_steps_max_out (self->handle));
}

static PyObject *
SymbolSyncObj_steps (SymbolSyncObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
          return NULL;
        }
      size_t _omax    = dp_symsync_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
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
        n_out = dp_symsync_steps (_jm_h, x, x_len, _ng0, _cap);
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
              "SymbolSync.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_symsync_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "SymbolSync.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_symsync_steps (_jm_h, x, x_len, _d0, _cap);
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
          "SymbolSync.steps: wrote %zu elements into a buffer of %zu",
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
SymbolSyncObj_set_telemetry (SymbolSyncObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  int _rc = dp_symsync_set_telemetry (self->handle, tlm, prefix, decim);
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
SymbolSyncObj_configure (SymbolSyncObject *self, PyObject *args,
                         PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "bn", "zeta", NULL };
  double       bn        = 0.0;
  double       zeta      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &bn, &zeta))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  int _rc = dp_symsync_configure (self->handle, bn, zeta);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "configure failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
SymbolSyncObj_configure_lock (SymbolSyncObject *self, PyObject *args,
                              PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "rolloff", "esno_min_db", "pfa", "pd", NULL };
  double       rolloff     = 0.0;
  double       esno_min_db = 0.0;
  double       pfa         = 0.0;
  double       pd          = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddd", _kwlist, &rolloff,
                                    &esno_min_db, &pfa, &pd))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  int _rc = dp_symsync_configure_lock (self->handle, rolloff, esno_min_db, pfa,
                                       pd);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "configure_lock failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
SymbolSyncObj_configure_lock_raw (SymbolSyncObject *self, PyObject *args,
                                  PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  dp_symsync_configure_lock_raw (self->handle, avgs, up_thresh, down_thresh,
                                 n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
SymbolSyncObj_reset (SymbolSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  dp_symsync_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
SymbolSyncObj_state_bytes (SymbolSyncObject *self,
                           PyObject         *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_symsync_state_bytes (self->handle));
}

static PyObject *
SymbolSyncObj_get_state (SymbolSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  size_t    _n = dp_symsync_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_symsync_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
SymbolSyncObj_set_state (SymbolSyncObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_symsync_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_symsync_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
SymbolSync_getprop_bn (SymbolSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_symsync_get_bn (self->handle));
}
static int
SymbolSync_setprop_bn (SymbolSyncObject *self, PyObject *value,
                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return -1;
    }
  int _rc = dp_symsync_set_bn (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "SymbolSync: bn is outside the loop filter's domain "
                    "(need bn >= 0, finite, whose loop gains come out "
                    "finite)",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
SymbolSync_getprop_timing_error (SymbolSyncObject *self,
                                 void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_symsync_get_timing_error (self->handle));
}
static PyObject *
SymbolSync_getprop_rate (SymbolSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_symsync_get_rate (self->handle));
}
static PyObject *
SymbolSync_getprop_lock_stat (SymbolSyncObject *self,
                              void             *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_symsync_get_lock_stat (self->handle));
}
static PyObject *
SymbolSync_getprop_locked (SymbolSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_symsync_get_locked (self->handle)));
}
static PyObject *
SymbolSync_getprop__capsule (SymbolSyncObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "SymbolSync is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds SymbolSync, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->lock),
                          "doppler.detection.lockdet", (PyObject *)self);
}

static PyGetSetDef SymbolSync_getset[] = {
  { "bn", (getter)SymbolSync_getprop_bn, (setter)SymbolSync_setprop_bn,
    "Loop noise bandwidth the timing loop is running.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_symsync_set_bn`` refuses the value by\n"
    "    returning non-zero. The exception message is ``SymbolSync: bn is\n"
    "    outside the loop filter's domain (need bn >= 0, finite, whose loop\n"
    "    gains come out finite)``, with the return code appended.\n",
    NULL },
  { "timing_error", (getter)SymbolSync_getprop_timing_error, NULL,
    "Most recent timing-detector output.\n", NULL },
  { "rate", (getter)SymbolSync_getprop_rate, NULL,
    "Samples per symbol the loop is currently tracking.\n", NULL },
  { "lock_stat", (getter)SymbolSync_getprop_lock_stat, NULL,
    "Last block-averaged lock statistic: "
    "mean(2*(|on-time|^2-|mid-symbol|^2)/(|on-time|^2+|mid-symbol|^2)) over "
    "the configured avgs looks; compare against the configured threshold (see "
    "configure_lock).\n",
    NULL },
  { "locked", (getter)SymbolSync_getprop_locked, NULL,
    "Current timing-lock decision: True after the verify count of consecutive "
    "above-threshold decisions, False again after the drop count of "
    "consecutive below-threshold ones (see configure_lock).\n",
    NULL },
  { "_capsule", (getter)SymbolSync_getprop__capsule, NULL,
    "This object's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
SymbolSyncObj_destroy (SymbolSyncObject *self, PyObject *Py_UNUSED (ignored))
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
SymbolSyncObj_enter (SymbolSyncObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
SymbolSyncObj_exit (SymbolSyncObject *self, PyObject *args)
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

static PyMethodDef SymbolSyncObj_methods[] = {

  { "steps", (PyCFunction)(void *)SymbolSyncObj_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x, out) -> ndarray\n"
    "\n"
    "Recover symbol timing from an oversampled cf32 baseband block: a "
    "timing-error detector (Gardner or DTTL, see the `ted` param) drives an "
    "integer timing NCO whose post-wrap value gives the interpolation "
    "fraction for free, and a Farrow interpolator emits one symbol-rate "
    "sample per recovered symbol instant.\n"
    "\n"
    "dp_symsync_step() in a loop, with the TED specialised per detector.\n"
    "Each input sample feeds the Farrow interpolator and advances the\n"
    "integer timing NCO; on a mid-symbol crossing the transition-gate\n"
    "interpolant is stored, and on a wrap the on-time interpolant is formed,\n"
    "the selected TED (Gardner or DTTL) measures the timing error, the PI\n"
    "loop steers the NCO rate, and one symbol-rate sample is emitted at the\n"
    "recovered instant. State carries across calls, so contiguous blocks\n"
    "give the same symbols as one large block.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Oversampled input samples (~sps samples per symbol).\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Recovered symbol-rate samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of recovered symbols written to out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import SymbolSync\n"
    ">>> ss = SymbolSync(sps=4, bn=0.02, zeta=0.707)\n"
    ">>> x = np.repeat([1.0, -1.0, 1.0, -1.0], 4 * 32).astype(np.complex64)\n"
    ">>> y = ss.steps(x)             # oversampled -> one sample/symbol\n"
    ">>> y.shape[0]\n"
    "127\n"
    ">>> sorted(set(np.where(y.real >= 0, 1, -1).tolist()))  # got +/-1\n"
    "[-1, 1]\n"
    ">>> round(ss.rate, 1)              # tracked samples/symbol\n"
    "4.0\n" },
  { "steps_max_out", (PyCFunction)SymbolSyncObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Minimum output capacity dp_symsync_steps() asks for beyond the input\n"
    "length.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0: at least one input sample per recovered symbol, so an out\n"
    "    as long as the input always suffices.\n" },
  { "set_telemetry", (PyCFunction)(void *)SymbolSyncObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context and register the timing\n"
    "loop's probes on it. Registers five probes, emitted once per recovered\n"
    "symbol and further thinned by decim: \"<prefix>.e\" (the normalised TED\n"
    "error — the loop stress), \"<prefix>.freq\" (the loop-filter control\n"
    "steering the timing NCO, fractional rate offset), \"<prefix>.rate\" "
    "(the\n"
    "smoothed tracked samples/symbol), \"<prefix>.lock\" (the last\n"
    "block-averaged lock_signal, held between avgs-look updates) and\n"
    "\"<prefix>.locked\" (the verify-counted lockdet decision, 0/1). Passing\n"
    "NULL detaches.\n"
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
    "    Probe-name prefix, e.g. \"sync\" or \"rx.sync\".\n"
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
    ">>> from doppler.track import SymbolSync\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)\n"
    ">>> ss.set_telemetry(tlm, \"sync\")\n"
    ">>> sorted(tlm.probe_names)\n"
    "['sync.e', 'sync.freq', 'sync.lock', 'sync.locked', 'sync.rate']\n"
    ">>> x = np.repeat([1 + 1j, -1 - 1j], 4 * 64).astype(np.complex64)\n"
    ">>> _ = ss.steps(x)\n"
    ">>> recs = tlm.read_dict()   # of a value, one per recovered symbol\n"
    ">>> len(recs[\"sync.e\"]), len(recs[\"sync.lock\"])\n"
    "(127, 127)\n"
    ">>> len(recs[\"sync.locked\"])   # of a flag, its first and each change\n"
    "1\n" },
  { "configure", (PyCFunction)(void *)SymbolSyncObj_configure,
    METH_VARARGS | METH_KEYWORDS,
    "configure(bn, zeta) -> None\n"
    "\n"
    "Recompute the loop gains for a new (bn, zeta); preserve the timing "
    "estimate. Raises ValueError, changing nothing, when (bn, zeta) is "
    "outside the loop filter's domain: bn >= 0 and zeta > 0, both finite, "
    "with finite gains.\n"
    "\n"
    "Retunes the PI timing loop in place: the proportional/integral gains\n"
    "are recomputed from the new noise bandwidth and damping, while the NCO\n"
    "phase, tracked rate and loop-filter integrator carry over — so a locked\n"
    "loop is re-bandwidthed (e.g. narrowed after acquisition) without losing\n"
    "lock.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bn : float\n"
    "    Loop noise bandwidth, normalised to the symbol rate (>= 0).\n"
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
    ">>> from doppler.track import SymbolSync\n"
    ">>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)\n"
    ">>> ss.configure(bn=0.05, zeta=1.0)   # widen + over-damp, to acquire\n"
    ">>> round(ss.bn, 3)\n"
    "0.05\n" },
  { "configure_lock", (PyCFunction)(void *)SymbolSyncObj_configure_lock,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock(rolloff, esno_min_db, pfa, pd) -> None\n"
    "\n"
    "Tune the always-on timing-lock detector to a target (pfa, pd) at a given "
    "link operating point. The statistic is a Gardner-style eye-opening "
    "ratio, lock_signal = "
    "2*(|on-time|^2-|mid-symbol|^2)/(|on-time|^2+|mid-symbol|^2), "
    "non-coherently block-averaged over avgs looks before each decision "
    "(mirroring Dll's tumbling-window CFAR pattern). avgs and the declare "
    "threshold are sized from a Gaussian approximation: a per-look mean is "
    "estimated from rolloff and esno_min_db, then the classic N = "
    "variance*((Q^-1(pfa)-Q^-1(pd))/mean)^2 / threshold = "
    "Q^-1(pfa)*mean/(Q^-1(pfa)-Q^-1(pd)) derivation gives (avgs, threshold). "
    "No level hysteresis by default (up=down=threshold, matching "
    "Dll.configure_lock's shape). The verify counts derive from the same "
    "(pfa, pd) and a per-decision false-transition budget of 1e-6: n_up = "
    "det_verify_count(pfa, 1e-6) and n_down = det_verify_count(1 - pd, 1e-6), "
    "2 and 6 at pfa=1e-3, pd=0.9. Raises ValueError if pfa/pd are outside (0, "
    "1) or pd does not exceed pfa. Read the result from the locked / "
    "lock_stat properties.\n"
    "\n"
    "Sizes the non-coherent block size (avgs) and declare threshold from a\n"
    "Gaussian sizing of the eye-opening statistic lock_signal =\n"
    "2*(|on-time|^2-|mid|^2)/(|on-time|^2+|mid|^2): a per-look mean\n"
    "(mean_lock_detect, from rolloff and the minimum operating Es/N0) drives\n"
    "the classic N = variance*((Q^-1(pfa)-Q^-1(pd))/mean)^2 / threshold =\n"
    "Q^-1(pfa)*mean/(Q^-1(pfa)-Q^-1(pd)) derivation, computed by the\n"
    "detection module (dp_det_dwell_gauss() for avgs,\n"
    "dp_det_threshold_gauss() for the threshold) from a formula supplied by\n"
    "a doppler user (not re-derived against a primary source), with\n"
    "\"variance\" set from a direct measurement of lock_signal's real "
    "per-look\n"
    "variance under noise (~1.343, 5,000,000-sample Monte Carlo) rather than\n"
    "the placeholder \"8\" this API originally shipped with -- see\n"
    "symsync_core.c's SYMSYNC_LOCK_STAT_VARIANCE comment for the full\n"
    "derivation (a factor-of-2 correction for the erfcinv-vs-Q^-1 convention\n"
    "applies on top of the measured variance; the two hypotheses were\n"
    "empirically compared before picking one). Empirically validated at the\n"
    "default operating point (avgs=133, threshold=0.311): 429 false declares\n"
    "over 500,000 independent noise-only blocks against a nominal pfa=1e-3\n"
    "(8.58e-4, correctly sized with safe margin, not accidentally\n"
    "oversized); 2000/2000 true declares at the esno_min design SNR against\n"
    "a nominal pd=0.9 -- see native/validation/symsync_lock.c for the\n"
    "harness. No level hysteresis by default (up = down = threshold,\n"
    "matching dp_dll_configure_lock's shape); the raw escape hatch\n"
    "(dp_symsync_configure_lock_raw) exposes split thresholds, an explicit\n"
    "avgs, and independent n_up/n_down.\n"
    "\n"
    "It also states the detector's rates (dp_lockdet_set_rates()): one check\n"
    "every avgs x sps samples, missed with chance 1 - pd at esno_min_db and\n"
    "passed with chance pfa on noise. They are this sizing's targets, which\n"
    "holds no term for the loop's own bandwidth. The raw call clears them.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rolloff : float\n"
    "    Matched-filter excess bandwidth (e.g. 0.35 for a typical RRC\n"
    "    system).\n"
    "esno_min_db : float\n"
    "    Minimum operating Es/N0, dB -- the worst-case link point the\n"
    "    detector must still declare lock at.\n"
    "pfa : float\n"
    "    Target false-alarm probability per decision, in (0, 1).\n"
    "pd : float\n"
    "    Target detection probability per decision, in (0, 1); must exceed\n"
    "    pfa.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``configure_lock failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import SymbolSync\n"
    ">>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)\n"
    ">>> ss.configure_lock(rolloff=0.35, esno_min_db=10.0, pfa=1e-3, pd=0.9)\n"
    ">>> ss.locked\n"
    "False\n"
    ">>> ss.configure_lock(rolloff=0.35, esno_min_db=10.0, pfa=0.9, pd=0.9)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: configure_lock failed (rc=-4)\n" },
  { "configure_lock_raw",
    (PyCFunction)(void *)SymbolSyncObj_configure_lock_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_lock_raw(avgs, up_thresh, down_thresh, n_up, n_down) -> None\n"
    "\n"
    "Escape hatch under configure_lock() for direct control of the lock "
    "detector's geometry: an explicit non-coherent block size (avgs), a split "
    "declare/drop threshold pair on lock_stat (level hysteresis), and both "
    "verify counts (time hysteresis) independently. Re-tuning clears the "
    "in-flight block sum and drops the lock so the next decision uses only "
    "looks gathered under the new config.\n"
    "\n"
    "The escape hatch under dp_symsync_configure_lock() for a caller that\n"
    "derives its own averaging/threshold geometry: the block size (avgs), a\n"
    "split declare/drop threshold pair on lock_stat (level hysteresis), and\n"
    "both verify counts (time hysteresis). Re-tuning clears the in-flight\n"
    "block sum and drops the lock so the next decision uses only looks\n"
    "gathered under the new config.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "avgs : int\n"
    "    Non-coherent block size (looks/decision); clamped >= 1.\n"
    "up_thresh : float\n"
    "    Declare threshold on lock_stat.\n"
    "down_thresh : float\n"
    "    Drop threshold; choose <= up_thresh for level hysteresis.\n"
    "n_up : int\n"
    "    Consecutive above-threshold decisions to declare; clamped >= 1.\n"
    "n_down : int\n"
    "    Consecutive below-threshold decisions to drop; clamped >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.track import SymbolSync\n"
    ">>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)\n"
    ">>> ss.configure_lock_raw(64, 0.3, 0.3, 1, 8)   # 64-look block, 8-drop\n"
    ">>> ss.locked\n"
    "False\n"
    ">>> round(ss.lock_stat, 3)\n"
    "0.0\n" },
  { "reset", (PyCFunction)SymbolSyncObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Re-seed the timing loop to its nominal rate and zero phase.\n"
    "\n"
    "Restores the object to its post-create state: the timing NCO is zeroed\n"
    "to the nominal one-wrap-per-symbol rate, the Farrow history and TED\n"
    "state are cleared, the loop-filter integrator is emptied and the lock\n"
    "detector is dropped. The configured (bn, zeta), TED selection and any\n"
    "lock geometry are preserved, so the same object can be re-run on a\n"
    "fresh stream.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.track import SymbolSync\n"
    ">>> ss = SymbolSync(sps=4, bn=0.02, zeta=0.707)\n"
    ">>> _ = ss.steps(np.repeat([1.0, -1.0], 4 * 40).astype(np.complex64))\n"
    ">>> ss.reset()\n"
    ">>> round(ss.rate, 1)              # back to the nominal sps\n"
    "4.0\n"
    ">>> round(ss.timing_error, 3)      # loop stress cleared\n"
    "0.0\n" },
  { "state_bytes", (PyCFunction)SymbolSyncObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the SymbolSync has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)SymbolSyncObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the SymbolSync has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)SymbolSyncObj_set_state, METH_O,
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
    "``RuntimeError`` if the SymbolSync has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)SymbolSyncObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)SymbolSyncObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a SymbolSync be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "SymbolSync\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)SymbolSyncObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the SymbolSync.\n"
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

static PyTypeObject SymbolSyncObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.track.SymbolSync",
  .tp_basicsize                           = sizeof (SymbolSyncObject),
  .tp_dealloc                             = (destructor)SymbolSyncObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a symbol-timing recovery loop on the heap.\n"
    "\n"
    "Validates (bn, zeta), allocates, then runs dp_symsync_init().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "sps : int, default 4\n"
    "    Nominal input samples per symbol (default: 4).\n"
    "bn : float, default 0.01\n"
    "    Loop noise bandwidth, normalized to the symbol rate (default: 0.01), "
    "of\n"
    "    the closed loop given a unit-slope detector (see LoopFilter). The\n"
    "    detector is divided by a running power average, not by its own "
    "slope,\n"
    "    so the delivered bandwidth is 0.54 times `bn` at roll-off 0.1 and "
    "1.99\n"
    "    times at 0.9 for Gardner (doppler#3238), and DTTL's slope goes as "
    "the\n"
    "    inverse of the amplitude.\n"
    "zeta : float, default 0.707\n"
    "    Loop damping factor (default: 0.707).\n"
    "order : Literal[\"linear\", \"parabolic\", \"cubic\"], default "
    "\"cubic\"\n"
    "    The polynomial order of the Farrow interpolator.\n"
    "    One of ``\"linear\"``, ``\"parabolic\"``, ``\"cubic\"``.\n"
    "ted : Literal[\"gardner\", \"dttl\"], default \"gardner\"\n"
    "    Timing-error detector: \"gardner\" (blind, works for any "
    "constellation)\n"
    "    or \"dttl\" (decision-directed sign-sign Data Transition Tracking "
    "Loop;\n"
    "    lower self-noise near lock but degrades faster at low SNR. "
    "BPSK/QPSK\n"
    "    only -- invalid for 8PSK/QAM).\n"
    "    One of ``\"gardner\"``, ``\"dttl\"``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``SymbolSync: "
    "invalid\n"
    "    parameter (need bn >= 0 and zeta > 0, both finite, whose loop gains\n"
    "    come out finite)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.track import SymbolSync\n"
    ">>> obj = SymbolSync()\n",
  .tp_methods = SymbolSyncObj_methods,
  .tp_getset  = SymbolSync_getset,
  .tp_new     = SymbolSyncObj_new,
  .tp_init    = (initproc)SymbolSyncObj_init,
};
