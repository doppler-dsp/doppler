/* jm:generated telemetry_ext_dp_tlm.c */
/*
 * telemetry_ext_dp_tlm.c — Telemetry type for the telemetry module.
 *
 * Included by telemetry_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in telemetry_ext_dp_tlm_extra.c.
 * Do NOT compile this file directly — only telemetry_ext.c is compiled.
 */
/* ======================================================== */
/* TelemetryObject — wraps dp_tlm_state_t *       */
/* ======================================================== */

#include "doppler/dp_tlm/dp_tlm_core.h"

typedef struct
{
  PyObject_HEAD dp_tlm_state_t *handle;
  dp_tlm_state_t               *_jm_parked; /* gh-2187: freed by tp_dealloc */
} TelemetryObject;

static void
TelemetryObj_dealloc (TelemetryObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_tlm_destroy (self->handle);
  if (self->_jm_parked)
    dp_tlm_destroy (self->_jm_parked);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
TelemetryObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  TelemetryObject *self = (TelemetryObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
TelemetryObj_init (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]         = { "ring_records", NULL };
  PyObject          *ring_records_obj = NULL;
  unsigned long long ring_records_raw = 16384;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|O", kwlist,
                                    &ring_records_obj))
    return -1;
  if (ring_records_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (ring_records_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      ring_records_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((ring_records_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || ring_records_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "ring_records: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t ring_records = (size_t)ring_records_raw;
  self->handle        = dp_tlm_create (ring_records);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "ring_records must be at least 1, and small enough to "
                       "map");
      return -1;
    }
  return 0;
}

static PyObject *
TelemetryObj_read_max_out (TelemetryObject *self,
                           PyObject        *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_tlm_read_max_out (self->handle));
}

static PyArray_Descr *TelemetryObj_read_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
TelemetryObj_read_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (TelemetryObj_read_dtype)
    {
      Py_INCREF (TelemetryObj_read_dtype);
      return TelemetryObj_read_dtype;
    }
  names = Py_BuildValue ("[ssss]", "n", "value", "probe", "flags");
  if (!names)
    goto done;
  formats = PyList_New (4);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_FLOAT));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_UINT16));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_UINT16));
  offsets = Py_BuildValue ("[nnnn]", (Py_ssize_t)offsetof (dp_tlm_rec_t, n),
                           (Py_ssize_t)offsetof (dp_tlm_rec_t, value),
                           (Py_ssize_t)offsetof (dp_tlm_rec_t, probe),
                           (Py_ssize_t)offsetof (dp_tlm_rec_t, flags));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_tlm_rec_t));
  if (!spec)
    goto done;
  /* numpy.record as the row type: rows[0].name reads a field as
     rows[0]["name"] does. The layout is unchanged. */
  numpy = PyImport_ImportModule ("numpy");
  if (!numpy)
    goto done;
  record = PyObject_GetAttrString (numpy, "record");
  if (!record)
    goto done;
  pair = PyTuple_Pack (2, record, spec);
  if (!pair)
    goto done;
  if (!PyArray_DescrConverter (pair, &out))
    out = NULL;
done:
  Py_XDECREF (pair);
  Py_XDECREF (record);
  Py_XDECREF (numpy);
  Py_XDECREF (names);
  Py_XDECREF (formats);
  Py_XDECREF (offsets);
  Py_XDECREF (spec);
  if (out)
    {
      TelemetryObj_read_dtype = out;
      Py_INCREF (TelemetryObj_read_dtype);
    }
  return out;
}

static PyObject *
TelemetryObj_read (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "n", "out", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0;
  PyObject          *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OO", _kwlist, &n_obj,
                                    &out_obj))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n = (size_t)n_raw;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact record dtype AND C-contiguity. Compared with
       * EquivTypes against the generated descr: a structured array's type
       * num is NPY_VOID, so a scalar enum cannot say what layout is
       * wanted, and coercing to one would silently reinterpret the
       * caller's buffer. */
      {
        PyArray_Descr *_want = TelemetryObj_read_get_dtype ();
        if (!_want)
          {
            return NULL;
          }
        if (!PyArray_Check (out_obj)
            || !PyArray_EquivTypes (PyArray_DESCR ((PyArrayObject *)out_obj),
                                    _want)
            || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
            || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
          {
            PyErr_Format (
                PyExc_TypeError,
                "out must be a writable, C-contiguous ndarray of"
                " dtype %R, not %R",
                _want,
                PyArray_Check (out_obj)
                    ? (PyObject *)PyArray_DESCR ((PyArrayObject *)out_obj)
                    : Py_None);
            Py_DECREF (_want);
            return NULL;
          }
        Py_DECREF (_want);
      }
      PyArrayObject *out_arr = (PyArrayObject *)out_obj;
      Py_INCREF (out_arr);
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
          return NULL;
        }
      size_t _omax    = dp_tlm_read_max_out (self->handle);
      size_t _min_cap = _omax > dp_tlm_read_max_out (self->handle)
                            ? _omax
                            : (dp_tlm_read_max_out (self->handle));
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
          return NULL;
        }
      size_t n_out = dp_tlm_read (
          self->handle, n, (dp_tlm_rec_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Telemetry.read: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = TelemetryObj_read_get_dtype ();
      if (!_vdescr)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      PyObject *_oview
          = PyArray_NewFromDescr (&PyArray_Type, _vdescr, 1, &_odim, NULL,
                                  PyArray_DATA (out_arr), 0, NULL);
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
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  size_t _need = dp_tlm_read_max_out (self->handle);
  size_t _cap  = dp_tlm_read_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Telemetry.read: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = TelemetryObj_read_get_dtype ();
  if (!_descr)
    {
      return NULL;
    }
  PyObject *arr0 = PyArray_NewFromDescr (&PyArray_Type, _descr, 1, &_adim,
                                         NULL, NULL, 0, NULL);
  if (!arr0)
    {
      return NULL;
    }
  dp_tlm_rec_t *_d0 = (dp_tlm_rec_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  size_t n_out = dp_tlm_read (self->handle, n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Telemetry.read: wrote %zu elements into a buffer of %zu",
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
TelemetryObj_probe (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", "decim", NULL };
  const char  *name      = NULL;
  long long    decim_raw = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s|L", _kwlist, &name,
                                    &decim_raw))
    return NULL;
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
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_probe (self->handle, name, decim);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "probe: name is NULL or too long, decim is 0, or the "
                    "table is full",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
TelemetryObj_probe_id (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", NULL };
  const char  *name      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", _kwlist, &name))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_probe_id (self->handle, name);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_KeyError, "%s (rc=%lld)", "no probe by that name",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
TelemetryObj_set_decim (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", "decim", NULL };
  const char  *name      = NULL;
  long long    decim_raw = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sL", _kwlist, &name,
                                    &decim_raw))
    return NULL;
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
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_set_decim (self->handle, name, decim);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_decim failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
TelemetryObj_set_cadence (TelemetryObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char       *_kwlist[]   = { "name", "samples", "sampler", NULL };
  const char        *name        = NULL;
  PyObject          *samples_obj = NULL;
  unsigned long long samples_raw = 0ULL;
  const char        *sampler     = "last";
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sO|s", _kwlist, &name,
                                    &samples_obj, &sampler))
    return NULL;
  if (samples_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (samples_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      samples_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((samples_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || samples_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "samples: %S is out of range for uint64_t [0, %llu]",
                        _ix, (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  uint64_t samples = (uint64_t)samples_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_set_cadence (self->handle, name, samples, sampler);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "set_cadence failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
TelemetryObj_flush (TelemetryObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  dp_tlm_flush (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
TelemetryObj_emit (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "id", "v", NULL };
  long long    id_raw    = 0LL;
  double       v         = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Ld", _kwlist, &id_raw, &v))
    return NULL;
  if (id_raw < (long long)INT32_MIN || id_raw > (long long)INT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "id: %lld is out of range for int32_t [%lld, %lld]",
                    (long long)id_raw, (long long)INT32_MIN,
                    (long long)INT32_MAX);
      return NULL;
    }
  int32_t id = (int32_t)id_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_emit_checked (self->handle, id, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "emit failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
TelemetryObj_set_now (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "n", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &n_obj))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  uint64_t n = (uint64_t)n_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  dp_tlm_set_now (self->handle, n);
  Py_RETURN_NONE;
}

static PyObject *
TelemetryObj_emitted (TelemetryObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "id", NULL };
  int          id        = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &id))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  uint64_t y = dp_tlm_emitted (self->handle, id);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyStructSequence_Field TelemetryObj_stats_fields[] = {
  { "dropped",
    "Records lost to ring overrun, monotonic over the context's lifetime." },
  { "emitted", "Records written, summed over every probe." },
  { "capacity", "Ring capacity in records." },
  { "probes", "Registered probes." },
  { NULL, NULL },
};
static PyStructSequence_Desc TelemetryObj_stats_desc
    = { "doppler.telemetry.TelemetryStats",
        "Context-wide telemetry counters, snapshotted together. Per-probe "
        "detail is probe_names + emitted(), which stay the SSOT for it.",
        TelemetryObj_stats_fields, 4 };
static PyTypeObject *TelemetryObj_stats_type = NULL;

static PyObject *
TelemetryObj_stats (TelemetryObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  if (!TelemetryObj_stats_type)
    {
      TelemetryObj_stats_type
          = PyStructSequence_NewType (&TelemetryObj_stats_desc);
      if (!TelemetryObj_stats_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  dp_tlm_stats_t _r = dp_tlm_stats (self->handle);
  PyObject      *_o = PyStructSequence_New (TelemetryObj_stats_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (
      _o, 0, PyLong_FromUnsignedLongLong ((unsigned long long)_r.dropped));
  PyStructSequence_SET_ITEM (
      _o, 1, PyLong_FromUnsignedLongLong ((unsigned long long)_r.emitted));
  PyStructSequence_SET_ITEM (
      _o, 2, PyLong_FromUnsignedLongLong ((unsigned long long)_r.capacity));
  PyStructSequence_SET_ITEM (
      _o, 3, PyLong_FromUnsignedLongLong ((unsigned long long)_r.probes));
  return _o;
}
static PyObject *
Telemetry_getprop_probe_names (TelemetryObject *self,
                               void            *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  size_t    _n = dp_tlm_probe_count (self->handle);
  PyObject *_c = PyDict_New ();
  if (!_c)
    return NULL;
  for (size_t _i = 0; _i < _n; _i++)
    {
      const char *_k = dp_tlm_probe_name (self->handle, _i);
      if (!_k)
        {
          PyErr_Format (
              PyExc_RuntimeError,
              "probe_names: dp_tlm_probe_name returned NULL at index %zu", _i);
          Py_DECREF (_c);
          return NULL;
        }
      PyObject *_v
          = PyLong_FromLong ((long)dp_tlm_probe_id_at (self->handle, _i));
      if (!_v)
        {
          Py_DECREF (_c);
          return NULL;
        }
      if (PyDict_SetItemString (_c, _k, _v) != 0)
        {
          Py_DECREF (_v);
          Py_DECREF (_c);
          return NULL;
        }
      Py_DECREF (_v);
    }
  return _c;
}
static PyObject *
Telemetry_getprop_capacity (TelemetryObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_capacity (self->handle)));
}
static PyObject *
Telemetry_getprop_dropped (TelemetryObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_dropped (self->handle)));
}
static PyObject *
Telemetry_getprop_probe_count (TelemetryObject *self,
                               void            *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_probe_count (self->handle)));
}
static PyObject *
Telemetry_getprop_avail (TelemetryObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_avail (self->handle)));
}
static PyObject *
Telemetry_getprop__capsule (TelemetryObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Telemetry is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds Telemetry, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(self->handle), "doppler.telemetry.dp_tlm",
                          (PyObject *)self);
}

static PyGetSetDef Telemetry_getset[]
    = { { "probe_names", (getter)Telemetry_getprop_probe_names, NULL,
          "Registered probes as `{name: id}`, in registration order. The "
          "inverse of `probe_id()`, and what a consumer needs to resolve a "
          "record's `probe` field back to a name.\n",
          NULL },
        { "capacity", (getter)Telemetry_getprop_capacity, NULL,
          "Ring capacity in records: exactly the number passed to the "
          "constructor, on every machine.\n",
          NULL },
        { "dropped", (getter)Telemetry_getprop_dropped, NULL,
          "Records lost to ring overrun over this context's lifetime, "
          "monotonic. Non-zero means a hole; prefer a `Capture`, which makes "
          "overrun arithmetically impossible rather than merely countable.\n",
          NULL },
        { "probe_count", (getter)Telemetry_getprop_probe_count, NULL,
          "Number of registered probes.\n", NULL },
        { "avail", (getter)Telemetry_getprop_avail, NULL,
          "Records currently readable, without consuming them. A lower bound "
          "while a producer is running -- the true count can only grow after "
          "the snapshot.\n",
          NULL },
        { "_capsule", (getter)Telemetry_getprop__capsule, NULL, " capsule.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
TelemetryObj_destroy (TelemetryObject *self, PyObject *Py_UNUSED (ignored))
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
TelemetryObj_enter (TelemetryObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
TelemetryObj_exit (TelemetryObject *self, PyObject *args)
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

static PyMethodDef TelemetryObj_methods[] = {

  { "read", (PyCFunction)(void *)TelemetryObj_read,
    METH_VARARGS | METH_KEYWORDS,
    "read(n, out) -> ndarray\n"
    "\n"
    "Drains records into out. Non-blocking.\n"
    "\n"
    "Consumer side of the SPSC ring: safe to call from a different thread\n"
    "than the producer. Returns immediately with whatever is available\n"
    "(possibly 0) — never spins.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, default 0\n"
    "    Records wanted; 0 means \"everything available\".\n"
    "out : npt.NDArray[Any] | None\n"
    "    Destination.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    Number of records copied out.\n"
    "\n"
    "    One row per `dp_tlm_rec_t` record, with fields:\n"
    "\n"
    "    n : int\n"
    "        The event's input sample.\n"
    "    value : float\n"
    "        The scalar, narrowed to float.\n"
    "    probe : int\n"
    "        Probe id; index into the registry.\n"
    "    flags : int\n"
    "        Reserved; always 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> eid = tlm.probe(\"sync.e\")\n"
    ">>> for i in range(5):\n"
    "...     tlm.emit(eid, i / 10)\n"
    ">>> recs = tlm.read(2)          # take two\n"
    ">>> recs.shape, recs.dtype.names\n"
    "((2,), ('n', 'value', 'probe', 'flags'))\n"
    ">>> tlm.read().shape            # 0 means \"everything left\"\n"
    "(3,)\n"
    ">>> tlm.read().shape            # drained\n"
    "(0,)\n" },
  { "read_max_out", (PyCFunction)TelemetryObj_read_max_out, METH_NOARGS,
    "read_max_out() -> int\n"
    "\n"
    "Upper bound on what dp_tlm_read() can return right now.\n"
    "\n"
    "Simply the available count: a caller sizing a destination cannot know\n"
    "the request will be smaller, and jm's generated binding allocates this\n"
    "much, reads, then resizes to what actually came back.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    dp_tlm_avail(): records readable now.\n" },
  { "probe", (PyCFunction)(void *)TelemetryObj_probe,
    METH_VARARGS | METH_KEYWORDS,
    "probe(name, decim) -> int\n"
    "\n"
    "Registers (or re-registers) a named probe. Setup path, not hot.\n"
    "\n"
    "Idempotent by name: registering an existing name returns its id and\n"
    "updates decim (re-attach after a reset keeps ids stable). The\n"
    "decimation phase is primed so the FIRST event after registration emits.\n"
    "\n"
    "The probe reports on the block enable, for a value nothing places finer\n"
    "than its block; dp_tlm_probe_on() registers one on an event. Such a\n"
    "probe can report many times in one block, so it is thinned by its own\n"
    "reports. It is the only one that is.\n"
    "\n"
    "A cadence the name was given (dp_tlm_set_cadence()) stays and goes\n"
    "before decim, so an object that attaches its parts again in mid-run\n"
    "does not undo what the caller asked for.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    Probe name, e.g. \"agc.gain_db\". Must be shorter than\n"
    "    DP_TLM_NAME_MAX.\n"
    "decim : int, default 1\n"
    "    Emit every decim-th event; >= 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Probe id (>= 0), or DP_ERR_INVALID on NULL/overlong name, decim ==\n"
    "    0, a full table, or a name a cadence's sampler reports under\n"
    "    (dp_tlm_set_cadence()).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``probe: name is NULL or too long, decim is 0, or the table is\n"
    "    full``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> tlm.probe(\"sync.e\", decim=4)\n"
    "0\n"
    ">>> tlm.probe(\"sync.e\")     # same name: same id, decim retuned\n"
    "0\n"
    ">>> tlm.probe_count\n"
    "1\n" },
  { "probe_id", (PyCFunction)(void *)TelemetryObj_probe_id,
    METH_VARARGS | METH_KEYWORDS,
    "probe_id(name) -> int\n"
    "\n"
    "Looks up a probe id by name; ::DP_ERR_INVALID if unknown.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    Probe name as passed to dp_tlm_probe().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Probe id (>= 0), or ::DP_ERR_INVALID if no such probe.\n"
    "\n"
    "Raises\n"
    "------\n"
    "KeyError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``no probe by that name``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> _ = tlm.probe(\"agc.gain_db\")\n"
    ">>> tlm.probe_id(\"agc.gain_db\")\n"
    "0\n"
    ">>> tlm.probe_id(\"never.registered\")\n"
    "Traceback (most recent call last):\n"
    "KeyError: 'no probe by that name (rc=-4)'\n" },
  { "set_decim", (PyCFunction)(void *)TelemetryObj_set_decim,
    METH_VARARGS | METH_KEYWORDS,
    "set_decim(name, decim) -> None\n"
    "\n"
    "Retunes an EXISTING probe's decimation, by name.\n"
    "\n"
    "Distinct from dp_tlm_probe(), which registers on a miss: this refuses\n"
    "an unknown name rather than quietly creating a probe nothing emits to,\n"
    "which is what a typo in a retune call deserves. A cadence on the probe\n"
    "(dp_tlm_set_cadence()) ends: a probe is thinned one way or the other.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    Name of an ALREADY registered probe.\n"
    "decim : int\n"
    "    Emit every decim-th event; >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_decim failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> _ = tlm.probe(\"sync.e\", decim=1)\n"
    ">>> tlm.set_decim(\"sync.e\", 8)      # retune the existing probe\n"
    ">>> tlm.set_decim(\"typo.e\", 8)      # refused, not silently created\n"
    "Traceback (most recent call last):\n"
    "ValueError: set_decim failed (rc=-4)\n" },
  { "set_cadence", (PyCFunction)(void *)TelemetryObj_set_cadence,
    METH_VARARGS | METH_KEYWORDS,
    "set_cadence(name, samples, sampler) -> None\n"
    "\n"
    "Puts probes on a cadence in input samples, by name or prefix.\n"
    "\n"
    "On a cadence of N every record has a multiple of N as its n, on the\n"
    "caller's own index, whatever event the probe is on. So probes of\n"
    "different events, one a code period and one a symbol, share their rows.\n"
    "\n"
    "What is recorded is the sampler's choice, over the window of the events\n"
    "after the multiple before, up to and on this one:\n"
    "\n"
    "- **last** (the default): the latest value, as if a register were read\n"
    "  right after sample n. No record at a multiple means that there was no\n"
    "  event since, and the register still holds the value before.\n"
    "- **min**, **max**, **mean**: over the values of the window's events. A\n"
    "  window without an event has no record. The mean is over events, not\n"
    "  over samples; it says nothing of a state, or of a phase that wraps. A\n"
    "  NaN makes the mean NaN; min and max pass over it.\n"
    "\n"
    "Two more stand alone, and are not combined with any other:\n"
    "\n"
    "- **next**: the first value at or after the multiple, recorded at the\n"
    "  multiple. This is the cheap one: an object knows before an event that\n"
    "  nobody wants it (dp_tlm_event_due()) and works nothing out, where the\n"
    "  others need every event. Rows are shared as with last. Of several\n"
    "  multiples with no event between them, the latest has the record.\n"
    "- **change**: each value that differs from the one before, on its own\n"
    "  event's sample; samples is then not used, and need only be >= 1. The\n"
    "  first value is written, and dp_tlm_flush() writes the last. A state\n"
    "  or a flag is on it from the start (dp_tlm_probe_state()), and a\n"
    "  cadence set by prefix leaves it there. An object looks at its states\n"
    "  for next to nothing; any other probe on change needs every event, as\n"
    "  last does. A change that finds the ring full is counted as dropped,\n"
    "  and the probe writes what it is at the next event that finds room, or\n"
    "  at a flush.\n"
    "\n"
    "A row is exact for a probe on an event its object places\n"
    "(dp_tlm_probe_on()). A probe on the block (dp_tlm_probe()) reports all\n"
    "it has at the block's first sample, so its row holds the last value of\n"
    "a whole block, up to a block later than n, and there are no more rows\n"
    "than blocks. Shorter blocks give finer rows.\n"
    "\n"
    "last keeps the probe's name. Each other sampler asked for gets a probe\n"
    "of its own, on the same enable: \"rx.code.e.min\", \".max\", \".mean\". "
    "If\n"
    "last is not asked for, the probe itself writes nothing until its\n"
    "cadence ends.\n"
    "\n"
    "A window is written at the first event past it, one record for each\n"
    "sampler however many multiples went by, and by dp_tlm_flush(). An event\n"
    "without a place is left out and moves nothing. An index that goes back,\n"
    "as when a recording is played again, drops the window that was open.\n"
    "\n"
    "Call it after the attach that registers the probes, from the thread\n"
    "that steps them: any object's probes take one, and the object does not\n"
    "know. It lasts until dp_tlm_set_decim() or a samples of 0, which puts a\n"
    "state back on change, also if the object is attached again. Setting one\n"
    "again replaces it and drops an open window.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    A probe (\"rx.code.e\"), or a prefix (\"rx.code\", \"rx\") for "
    "every\n"
    "    probe registered under it so far.\n"
    "samples : int\n"
    "    Input samples, >= 1; or 0 to go back to the decimation.\n"
    "sampler : str, default \"last\"\n"
    "    One or more of \"last\", \"min\", \"max\" and \"mean\", with commas\n"
    "    between: \"min,max\"; or \"next\"; or \"change\". NULL is \"last\".\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_cadence failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> tlm.set_cadence(\"agc\", 1000)\n"
    ">>> for n in range(0, 3000, 300):\n"
    "...     tlm.set_now(n)\n"
    "...     tlm.emit(pid, float(n))\n"
    ">>> [(int(r[\"n\"]), float(r[\"value\"])) for r in tlm.read()]\n"
    "[(0, 0.0), (1000, 900.0), (2000, 1800.0)]\n"
    ">>> tlm.set_cadence(\"agc.gain_db\", 1000, \"min,max\")\n"
    ">>> list(tlm.probe_names)\n"
    "['agc.gain_db', 'agc.gain_db.min', 'agc.gain_db.max']\n"
    ">>> tlm.set_cadence(\"agc.gain_db\", 1000, \"next\")\n"
    ">>> for n in range(3000, 6000, 300):\n"
    "...     tlm.set_now(n)\n"
    "...     tlm.emit(pid, float(n))\n"
    ">>> [(int(r[\"n\"]), float(r[\"value\"])) for r in tlm.read()]\n"
    "[(3000, 3000.0), (4000, 4200.0), (5000, 5100.0)]\n"
    ">>> tlm.set_cadence(\"typo\", 1000)\n"
    "Traceback (most recent call last):\n"
    "ValueError: set_cadence failed (rc=-4)\n" },
  { "flush", (PyCFunction)TelemetryObj_flush, METH_NOARGS,
    "flush() -> None\n"
    "\n"
    "Writes the windows that are complete but still open, and the value\n"
    "each state ends with.\n"
    "\n"
    "A probe on a cadence writes a window at the first event past it, so the\n"
    "last one of a run is still open when the run ends. This writes each\n"
    "whose multiple the input has reached: a sample dp_tlm_set_now() has\n"
    "named, or one taken since by the object that places the probe's event,\n"
    "or for a probe that none does, by any. A multiple still ahead stays\n"
    "open.\n"
    "\n"
    "A probe on change gets its present value once more, at the last sample\n"
    "any object is known to have taken, so that the records say how long it\n"
    "lasted. Nothing is written if its last record is there already.\n"
    "\n"
    "Closing a capture does it for you. Call it yourself, between blocks and\n"
    "from the thread that steps, before the last read of a bare ring.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> tlm.set_cadence(\"agc\", 1000)\n"
    ">>> tlm.set_now(700)\n"
    ">>> tlm.emit(pid, 1.5)\n"
    ">>> tlm.set_now(1100)\n"
    ">>> len(tlm.read())                # no event past 1000 yet\n"
    "0\n"
    ">>> tlm.flush()\n"
    ">>> tlm.read()[\"n\"].tolist()\n"
    "[1000]\n" },
  { "emit", (PyCFunction)(void *)TelemetryObj_emit,
    METH_VARARGS | METH_KEYWORDS,
    "emit(id, v) -> None\n"
    "\n"
    "Validating dp_tlm_emit(): refuses an id the registry never issued.\n"
    "\n"
    "The out-of-line twin of the inline hot-path emit, for callers whose id\n"
    "did not come from dp_tlm_probe() on this context — in practice, a\n"
    "language binding, where the id is whatever the caller passed.\n"
    "dp_tlm_emit() checks only the ARRAY bound (see its docs: checking\n"
    "n_probes there costs ~16% of the decimated path), so an in-range but\n"
    "unregistered id reaches it and emits a record against a probe nobody\n"
    "registered. Here that is an error.\n"
    "\n"
    "C hot loops keep calling dp_tlm_emit() directly and pay nothing for\n"
    "this.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "id : int\n"
    "    Probe id from dp_tlm_probe() on THIS context.\n"
    "v : float\n"
    "    The scalar, narrowed to float by the ring record.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``emit failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"rx.snr_db\")\n"
    ">>> tlm.emit(pid, 12.5)\n"
    ">>> float(tlm.read()[0][\"value\"])\n"
    "12.5\n"
    "\n"
    "An id the registry never issued is refused, not written:\n"
    "\n"
    ">>> tlm.emit(pid + 1, 1.0)\n"
    "Traceback (most recent call last):\n"
    "ValueError: emit failed (rc=-4)\n" },
  { "set_now", (PyCFunction)(void *)TelemetryObj_set_now,
    METH_VARARGS | METH_KEYWORDS,
    "set_now(n) -> None\n"
    "\n"
    "Gives the input index of the next block's first sample, and — when a\n"
    "capture is open — closes out the block just finished.\n"
    "\n"
    "It latches the block enable, so probes registered with dp_tlm_probe()\n"
    "report at it, and it is what an object's dp_tlm_event_take() numbers\n"
    "the block's samples from.\n"
    "\n"
    "Call once per block from whoever owns the pipeline's sample clock\n"
    "(`dp_tlm_set_now (tlm, clk->n)`). NULL-safe so pipeline glue can call\n"
    "it unconditionally.\n"
    "\n"
    "Callers already place this at the top of the block loop, *before*\n"
    "stepping, which makes it exactly the boundary a lossless capture needs:\n"
    "delegating here drains the PREVIOUS block, leaving the ring empty as\n"
    "the next one starts. That is the invariant dp_tlm_block_bound() is\n"
    "sized against, so an existing `set_now / steps / read` loop becomes\n"
    "lossless by opening a capture and changing nothing else.\n"
    "\n"
    "With no capture open it is two stores. The delegation is a cold branch\n"
    "on a per-block call, never a per-sample one, so it is nowhere near the\n"
    "hot loops dp_tlm_emit() cares about.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Input index of the block's first sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> tlm.set_now(1000)           # top of the block, before stepping\n"
    ">>> tlm.emit(pid, -3.5)\n"
    ">>> rec = tlm.read()[0]\n"
    ">>> int(rec[\"n\"]), float(rec[\"value\"])\n"
    "(1000, -3.5)\n" },
  { "emitted", (PyCFunction)(void *)TelemetryObj_emitted,
    METH_VARARGS | METH_KEYWORDS,
    "emitted(id) -> int\n"
    "\n"
    "Records written for probe id (post-decimation, post-drop).\n"
    "\n"
    "Reconcile against dp_tlm_dropped() to account for losses: what a probe\n"
    "emitted is what reached the ring, not what the call sites offered it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "id : int\n"
    "    Probe id from dp_tlm_probe().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Records written for that probe, 0 for an unknown id.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> eid = tlm.probe(\"sync.e\", decim=2)\n"
    ">>> for i in range(4):\n"
    "...     tlm.emit(eid, i / 10)\n"
    ">>> tlm.emitted(eid)            # decim=2: half the events\n"
    "2\n"
    ">>> tlm.dropped\n"
    "0\n" },
  { "stats", (PyCFunction)TelemetryObj_stats, METH_NOARGS,
    "stats() -> TelemetryStats record (dropped, emitted, capacity, probes)\n"
    "\n"
    "Snapshots the context's counters. Zeroed for a NULL context.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "TelemetryStats\n"
    "    The four counters as one ::dp_tlm_stats_t value.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> tlm.emit(pid, -3.5)\n"
    ">>> tlm.stats()\n"
    "doppler.telemetry.TelemetryStats(dropped=0, emitted=1, capacity=4096, "
    "probes=1)\n"
    ">>> tlm.stats().emitted\n"
    "1\n" },
  { "read_dict", (PyCFunction)(void (*) (void))TelemetryObj_read_dict,
    METH_VARARGS | METH_KEYWORDS,
    "Drains like read(), but grouped by probe name.\n"
    "\n"
    "The same records read() returns, split per probe so a consumer never\n"
    "writes the ``recs[recs[\"probe\"] == tlm.probe_id(name)][\"value\"]``\n"
    "filter or the id-to-name inversion by hand. Every REGISTERED probe\n"
    "gets a key, including one that emitted nothing this drain, so the key\n"
    "set is stable across calls.\n"
    "\n"
    "Consuming: this DRAINS the ring, exactly as read() does. Calling both\n"
    "in one loop splits the records between them.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, optional\n"
    "    Records wanted; 0 (the default) means everything available.\n"
    "index : bool, optional\n"
    "    When True each value is ``(n, values)`` — the input sample of each\n"
    "    event, a whole number. When False (the default) each value is just\n"
    "    the values array, with every record in it.\n"
    "seconds : bool, optional\n"
    "    When True each value is ``(t, values)``, ``t`` the event's sample "
    "over\n"
    "    `fs`. ``round(t * fs)`` is the sample again.\n"
    "fs : float, optional\n"
    "    The sample rate in Hz, which `seconds` needs: nothing here knows "
    "it.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "dict\n"
    "    ``{probe_name: values}``, or ``{probe_name: (n, values)}`` when\n"
    "    `index` is True, or ``{probe_name: (t, values)}`` when `seconds` "
    "is.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    `seconds` without an `fs` above 0, or with `index`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> eid = tlm.probe(\"sync.e\")\n"
    ">>> lid = tlm.probe(\"sync.lock\")\n"
    ">>> tlm.set_now(7)\n"
    ">>> tlm.emit(eid, 0.5)\n"
    ">>> tlm.emit(lid, 1.0)\n"
    ">>> d = tlm.read_dict()\n"
    ">>> sorted(d)\n"
    "['sync.e', 'sync.lock']\n"
    ">>> d[\"sync.e\"]\n"
    "array([0.5], dtype=float32)\n"
    ">>> n, v = tlm.read_dict(index=True)[\"sync.e\"]\n"
    ">>> n.size          # drained by the call above\n"
    "0\n" },
  { "destroy", (PyCFunction)TelemetryObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)TelemetryObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Telemetry be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Telemetry\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)TelemetryObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Telemetry.\n"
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

static PyTypeObject TelemetryObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.telemetry.Telemetry",
  .tp_basicsize                           = sizeof (TelemetryObject),
  .tp_dealloc                             = (destructor)TelemetryObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Creates a telemetry context with a ring of ring_records slots.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ring_records : int, default 16384\n"
    "    Ring capacity in records: any size from 1 up, and dp_tlm_capacity() "
    "is\n"
    "    exactly this number (buffer.h rounds the MAPPING behind it, not the\n"
    "    capacity).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``ring_records must "
    "be\n"
    "    at least 1, and small enough to map``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> obj = Telemetry()\n",
  .tp_methods = TelemetryObj_methods,
  .tp_getset  = Telemetry_getset,
  .tp_new     = TelemetryObj_new,
  .tp_init    = (initproc)TelemetryObj_init,
};
