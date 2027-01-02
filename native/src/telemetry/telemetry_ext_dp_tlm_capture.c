/* jm:generated telemetry_ext_dp_tlm_capture.c */
/*
 * telemetry_ext_dp_tlm_capture.c — MemoryCapture type for the telemetry
 * module.
 *
 * Included by telemetry_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in telemetry_ext_dp_tlm_capture_extra.c.
 * Do NOT compile this file directly — only telemetry_ext.c is compiled.
 */
/* ======================================================== */
/* MemoryCaptureObject — wraps dp_tlm_capture_state_t *       */
/* ======================================================== */

#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"

typedef struct
{
  PyObject_HEAD dp_tlm_capture_state_t *handle;
  PyObject                             *_tlm_owner;
  PyObject                             *_clock_owner;
} MemoryCaptureObject;

static void
MemoryCaptureObj_dealloc (MemoryCaptureObject *self)
{
  if (self->handle)
    {
      /* gh-541: tp_dealloc has no exception context — there
         is no caller to raise to, and an in-flight exception
         must not be clobbered. Discarding the status is the
         only correct choice here; the explicit teardown and
         __exit__ paths do report it. */
      (void)dp_tlm_capture_destroy (self->handle);
    }
  Py_XDECREF (self->_tlm_owner);
  Py_XDECREF (self->_clock_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
MemoryCaptureObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  MemoryCaptureObject *self = (MemoryCaptureObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
MemoryCaptureObj_init (MemoryCaptureObject *self, PyObject *args,
                       PyObject *kwds)
{
  static char       *kwlist[] = { "tlm", "block_samples", "clock", NULL };
  PyObject          *tlm_obj  = NULL;
  PyObject          *block_samples_obj = NULL;
  unsigned long long block_samples_raw = 0ULL;
  PyObject          *clock_obj         = NULL;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOO", kwlist, &tlm_obj,
                                    &block_samples_obj, &clock_obj))
    return -1;
  dp_tlm_state_t *tlm = NULL;
  if (tlm_obj == Py_None || tlm_obj == NULL)
    {
      PyErr_SetString (
          PyExc_TypeError,
          "tlm is required and cannot be None;"
          " pass the doppler.telemetry.dp_tlm capsule or an object"
          " exposing it as ._capsule");
      return -1;
    }
  PyObject *tlm_cap = tlm_obj;
  Py_INCREF (tlm_cap);
  if (!PyCapsule_CheckExact (tlm_cap))
    {
      Py_DECREF (tlm_cap);
      tlm_cap = PyObject_GetAttrString (tlm_obj, "_capsule");
      if (!tlm_cap)
        {
          if (!PyErr_ExceptionMatches (PyExc_AttributeError))
            return -1;
          PyErr_Clear ();
          PyErr_Format (PyExc_TypeError,
                        "tlm must be the doppler.telemetry.dp_tlm capsule"
                        " or an object exposing it as ._capsule,"
                        " not %s",
                        Py_TYPE (tlm_obj)->tp_name);
          return -1;
        }
    }
  tlm = (dp_tlm_state_t *)PyCapsule_GetPointer (tlm_cap,
                                                "doppler.telemetry.dp_tlm");
  Py_DECREF (tlm_cap);
  if (!tlm)
    return -1;
  Py_INCREF (tlm_obj);
  Py_XSETREF (self->_tlm_owner, tlm_obj);
  if (block_samples_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (block_samples_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      block_samples_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((block_samples_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || block_samples_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "block_samples: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t                   block_samples = (size_t)block_samples_raw;
  const dp_sample_clock_t *clock         = NULL;
  if (clock_obj != Py_None)
    {
      PyObject *clock_cap = clock_obj;
      Py_INCREF (clock_cap);
      if (!PyCapsule_CheckExact (clock_cap))
        {
          Py_DECREF (clock_cap);
          clock_cap = PyObject_GetAttrString (clock_obj, "_capsule");
          if (!clock_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return -1;
              PyErr_Clear ();
              PyErr_Format (
                  PyExc_TypeError,
                  "clock must be the doppler.wfm.dp_sample_clock capsule"
                  " or an object exposing it as ._capsule,"
                  " not %s",
                  Py_TYPE (clock_obj)->tp_name);
              return -1;
            }
        }
      clock = (const dp_sample_clock_t *)PyCapsule_GetPointer (
          clock_cap, "doppler.wfm.dp_sample_clock");
      Py_DECREF (clock_cap);
      if (!clock)
        return -1;
    }
  Py_INCREF (clock_obj);
  Py_XSETREF (self->_clock_owner, clock_obj);
  self->handle = dp_tlm_capture_open_memory (tlm, block_samples, clock);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "capture could not be opened: attach every probe "
                       "BEFORE opening (the ring is sized from the probe "
                       "table, so no probes means no bound), pass a non-zero "
                       "block_samples, use a context with no capture already "
                       "open, and — for the file flavour — a writable path");
      return -1;
    }
  return 0;
}

static PyObject *
MemoryCaptureObj_records_max_out (MemoryCaptureObject *self,
                                  PyObject            *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_tlm_capture_read_max_out (self->handle));
}

static PyArray_Descr *MemoryCaptureObj_records_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
MemoryCaptureObj_records_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (MemoryCaptureObj_records_dtype)
    {
      Py_INCREF (MemoryCaptureObj_records_dtype);
      return MemoryCaptureObj_records_dtype;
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
      MemoryCaptureObj_records_dtype = out;
      Py_INCREF (MemoryCaptureObj_records_dtype);
    }
  return out;
}

static PyObject *
MemoryCaptureObj_records (MemoryCaptureObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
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
        PyArray_Descr *_want = MemoryCaptureObj_records_get_dtype ();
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
          PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
          return NULL;
        }
      size_t _omax    = dp_tlm_capture_read_max_out (self->handle);
      size_t _min_cap = _omax > dp_tlm_capture_read_max_out (self->handle)
                            ? _omax
                            : (dp_tlm_capture_read_max_out (self->handle));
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
          PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
          return NULL;
        }
      size_t n_out = dp_tlm_capture_read (
          self->handle, n, (dp_tlm_rec_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MemoryCapture.records: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = MemoryCaptureObj_records_get_dtype ();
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
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  size_t _need = dp_tlm_capture_read_max_out (self->handle);
  size_t _cap  = dp_tlm_capture_read_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "MemoryCapture.records: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = MemoryCaptureObj_records_get_dtype ();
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
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  size_t n_out = dp_tlm_capture_read (self->handle, n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "MemoryCapture.records: wrote %zu elements into a buffer of %zu",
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
MemoryCaptureObj_block (MemoryCaptureObject *self,
                        PyObject            *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_capture_block (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "block failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
MemoryCaptureObj_close (MemoryCaptureObject *self,
                        PyObject            *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_capture_close (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "the capture has a hole: records were dropped, which the "
                    "block bound makes impossible unless a step ran longer "
                    "than block_samples or no boundary was reached at all — "
                    "see Capture.dropped",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
MemoryCaptureObj_write_csv (MemoryCaptureObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "path", "probes", "seconds", "fs", NULL };
  PyObject    *path        = NULL; /* fspath -> bytes */
  const char  *probes      = NULL;
  int          seconds_raw = false;
  double       fs          = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O&|zpd", _kwlist,
                                    PyUnicode_FSConverter, &path, &probes,
                                    &seconds_raw, &fs))
    return NULL;
  bool seconds = (int)seconds_raw;
  if (!self->handle)
    {
      Py_XDECREF (path);
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_capture_write_csv (self->handle, PyBytes_AS_STRING (path),
                                      probes, seconds, fs);
  Py_XDECREF (path);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "write_csv: close the capture first, name only probes it "
                    "has, and give a path that can be written and is not its "
                    "own file; seconds needs a sample rate, the clock's or "
                    "fs",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
MemoryCapture_getprop_count (MemoryCaptureObject *self,
                             void                *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_capture_count (self->handle)));
}
static PyObject *
MemoryCapture_getprop_dropped (MemoryCaptureObject *self,
                               void                *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MemoryCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_capture_dropped (self->handle)));
}

static PyGetSetDef MemoryCapture_getset[]
    = { { "count", (getter)MemoryCapture_getprop_count, NULL,
          "Records captured so far, across memory and file alike.\n", NULL },
        { "dropped", (getter)MemoryCapture_getprop_dropped, NULL,
          "Records the ring dropped during THIS capture (latched at open "
          "against the context's monotonic counter). Non-zero means a hole.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
MemoryCaptureObj_destroy (MemoryCaptureObject *self,
                          PyObject            *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      int rc = dp_tlm_capture_destroy (self->handle);
      /* gh-541: clear the handle before reporting, so a second
         call is a no-op rather than a double free — the state is
         released whatever the status says. */
      self->handle = NULL;
      if (rc != 0)
        {
          PyErr_SetString (PyExc_ValueError,
                           "the capture has a hole: records were dropped, "
                           "which the block bound makes impossible unless a "
                           "step ran longer than block_samples or no "
                           "boundary was reached at all — see "
                           "Capture.dropped");
          return NULL;
        }
    }
  Py_RETURN_NONE;
}

static PyObject *
MemoryCaptureObj_enter (MemoryCaptureObject *self,
                        PyObject            *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
MemoryCaptureObj_exit (MemoryCaptureObject *self, PyObject *args)
{
  (void)args;
  if (!self->handle)
    Py_RETURN_NONE;
  /* gh-805 §H: the handle deliberately SURVIVES this call —
     finalize is not free, and the captured results only become
     valid once it has run. The free stays in tp_dealloc. */
  int _rc = dp_tlm_capture_close (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "the capture has a hole: records were dropped, which the "
                    "block bound makes impossible unless a step ran longer "
                    "than block_samples or no boundary was reached at all — "
                    "see Capture.dropped",
                    (long long)_rc);
      goto _jm_close_failed;
    }
  Py_RETURN_NONE;
_jm_close_failed:
  /* gh-3206: the close failed and its exception is set. If the body
     of the `with` raised first, that exception goes on and carries
     this one as a note (Python 3.11 and later). */
  {
    PyObject *_exc
        = PyTuple_GET_SIZE (args) > 1 ? PyTuple_GET_ITEM (args, 1) : Py_None;
    if (_exc == Py_None)
      return NULL;
    PyObject *_t, *_e, *_tb;
    PyErr_Fetch (&_t, &_e, &_tb);
    PyErr_NormalizeException (&_t, &_e, &_tb);
    PyObject *_note = PyUnicode_FromFormat ("closing it also failed: %s: %S",
                                            ((PyTypeObject *)_t)->tp_name, _e);
    PyObject *_r
        = _note ? PyObject_CallMethod (_exc, "add_note", "O", _note) : NULL;
    Py_XDECREF (_r);
    Py_XDECREF (_note);
    Py_XDECREF (_t);
    Py_XDECREF (_e);
    Py_XDECREF (_tb);
    PyErr_Clear ();
    Py_RETURN_NONE;
  }
}

static PyMethodDef MemoryCaptureObj_methods[] = {

  { "records", (PyCFunction)(void *)MemoryCaptureObj_records,
    METH_VARARGS | METH_KEYWORDS,
    "records(n, out) -> ndarray\n"
    "\n"
    "Copies accumulated records out. Memory mode only.\n"
    "\n"
    "The copying twin of dp_tlm_capture_records(): same records, same order,\n"
    "but into caller memory rather than a borrowed pointer. Both exist\n"
    "because they serve opposite callers — a C consumer wants the zero-copy\n"
    "view, and a binding must not hand out a pointer the capture can free\n"
    "underneath it.\n"
    "\n"
    "Deliberately the same shape as dp_tlm_read(), so the two drains bind\n"
    "identically and neither needs a second convention invented for it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, default 0\n"
    "    Records wanted; 0 means \"everything accumulated\".\n"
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
    ">>> import numpy as np\n"
    ">>> from doppler.telemetry import Telemetry, MemoryCapture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))\n"
    ">>> for blk in range(4):\n"
    "...     tlm.set_now(blk * 256)\n"
    "...     tlm.emit(pid, float(blk))\n"
    ">>> cap.close()\n"
    ">>> [float(v) for v in cap.records()[\"value\"]]\n"
    "[0.0, 1.0, 2.0, 3.0]\n"
    ">>> cap.records(2).shape             # 0 (the default) means \"all\"\n"
    "(2,)\n" },
  { "records_max_out", (PyCFunction)MemoryCaptureObj_records_max_out,
    METH_NOARGS,
    "records_max_out() -> int\n"
    "\n"
    "Upper bound on what dp_tlm_capture_read() can return right now.\n"
    "\n"
    "The accumulated count: a caller sizing a destination cannot know its\n"
    "own request will be smaller, and the generated binding allocates this\n"
    "much, reads, then resizes to what actually came back.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Records accumulated in memory; always 0 for a file capture.\n" },
  { "block", (PyCFunction)MemoryCaptureObj_block, METH_NOARGS,
    "block() -> None\n"
    "\n"
    "Block boundary: drains the ring to empty.\n"
    "\n"
    "Grows the ring first if probes appeared since the last boundary, which\n"
    "is safe precisely here — the ring is about to be emptied and the\n"
    "producer is between blocks. Then copies everything available into the\n"
    "active staging buffer, handing it to the sink and swapping when it can\n"
    "no longer hold another block.\n"
    "\n"
    "**May block** in file mode, if the writer still holds the other buffer.\n"
    "That wait is the backpressure that keeps the capture lossless; it\n"
    "happens at the boundary, never inside the DSP loop.\n"
    "\n"
    "Usually reached through dp_tlm_set_now() rather than called directly.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``block failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry, MemoryCapture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))\n"
    ">>> tlm.emit(pid, 1.5)\n"
    "\n"
    "An explicit boundary; set_now() reaches this for you:\n"
    "\n"
    ">>> cap.block()\n"
    ">>> cap.count\n"
    "1\n" },
  { "close", (PyCFunction)MemoryCaptureObj_close, METH_NOARGS,
    "close() -> None\n"
    "\n"
    "Final boundary, then flush, join, and write the sidecar.\n"
    "\n"
    "Sweeps the tail the last block left behind, writes the complete windows\n"
    "of probes on a cadence (dp_tlm_flush()), drains the staging buffers,\n"
    "joins the writer thread, closes the file and writes `<path>-meta`.\n"
    "Idempotent: a second call is a no-op returning the first call's\n"
    "verdict.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``the capture has a hole: records were dropped, which the block\n"
    "    bound makes impossible unless a step ran longer than block_samples\n"
    "    or no boundary was reached at all — see Capture.dropped``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry, MemoryCapture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))\n"
    ">>> for blk in range(4):\n"
    "...     tlm.set_now(blk * 256)\n"
    "...     tlm.emit(pid, float(blk))\n"
    ">>> cap.close()          # silent: the block contract was honoured\n"
    ">>> cap.close()          # idempotent, same verdict\n"
    "\n"
    "Breaking the contract -- here, never reaching a boundary at all -- is "
    "the\n"
    "one way to lose a record, and it is reported rather than absorbed:\n"
    "\n"
    ">>> tlm2 = Telemetry(1 << 12)\n"
    ">>> p2 = tlm2.probe(\"x\")\n"
    ">>> bad = MemoryCapture(tlm2, 8, SampleClock(1e6))\n"
    ">>> for i in range(20000):\n"
    "...     tlm2.emit(p2, float(i))\n"
    ">>> bad.close()  # doctest: +ELLIPSIS\n"
    "Traceback (most recent call last):\n"
    "ValueError: the capture has a hole: ...\n" },
  { "write_csv", (PyCFunction)(void *)MemoryCaptureObj_write_csv,
    METH_VARARGS | METH_KEYWORDS,
    "write_csv(path, probes, seconds, fs) -> None\n"
    "\n"
    "Writes a closed capture as CSV: input samples, then the probes.\n"
    "\n"
    "The first column is sample, the others are the probes by name. There is\n"
    "a row for each n at which some probe written has a record, in rising\n"
    "order; so with a cadence shorter than the time between events the\n"
    "sample column has gaps. A value reads back to the same float.\n"
    "\n"
    "A cell is empty where its probe has no record at that n, with one\n"
    "exception: a probe on the sampler last, next or change, as every state\n"
    "and flag is, has the value it still has there, from its first record\n"
    "on. That is so after a signal is lost and its loops are released, too:\n"
    "the value stays and describes nothing any more. Write the object's\n"
    "state or lock probe beside it, which is the column that tells.\n"
    "\n"
    "A probe that reports twice at one n gets a second row.\n"
    "\n"
    "With seconds there is a second column, seconds: the sample over the\n"
    "rate. The sample is what was recorded and the time is made from it\n"
    "here, so `round (seconds * fs)` is the sample again.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str | os.PathLike\n"
    "    CSV file; truncated if it exists. Not the capture's own file or\n"
    "    sidecar, which is refused.\n"
    "probes : str | None, default None\n"
    "    Probes or prefixes, with commas between, in the order of the\n"
    "    columns: \"rx.state,rx.code\". NULL or \"\" is every probe.\n"
    "seconds : bool, default False\n"
    "    Write the seconds column too.\n"
    "fs : float, default 0.0\n"
    "    Its rate in Hz; 0 is the capture's own, from its clock.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``write_csv: close the capture first, name only probes it has, and\n"
    "    give a path that can be written and is not its own file; seconds\n"
    "    needs a sample rate, the clock's or fs``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import os, tempfile\n"
    ">>> from doppler.telemetry import MemoryCapture, Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> a, b = tlm.probe(\"agc.gain_db\"), tlm.probe(\"agc.p_avg\")\n"
    ">>> tlm.set_cadence(\"agc.gain_db\", 100)\n"
    ">>> with MemoryCapture(tlm, 100, None) as cap:\n"
    "...     for n in range(0, 400, 100):\n"
    "...         tlm.set_now(n)\n"
    "...         if n < 200:\n"
    "...             tlm.emit(a, n / 8)\n"
    "...         tlm.emit(b, 1.0)\n"
    ">>> path = os.path.join(tempfile.mkdtemp(), \"agc.csv\")\n"
    ">>> cap.write_csv(path)\n"
    ">>> print(open(path).read(), end=\"\")\n"
    "sample,agc.gain_db,agc.p_avg\n"
    "0,0,1\n"
    "100,12.5,1\n"
    "200,12.5,1\n"
    "300,12.5,1\n"
    ">>> cap.write_csv(path, \"agc.p_avg\", seconds=True, fs=1e6)\n"
    ">>> print(open(path).read(), end=\"\")\n"
    "sample,seconds,agc.p_avg\n"
    "0,0,1\n"
    "100,0.0001,1\n"
    "200,0.0002,1\n"
    "300,0.0003,1\n" },
  { "read_dict", (PyCFunction)(void (*) (void))MemoryCaptureObj_read_dict,
    METH_VARARGS | METH_KEYWORDS,
    "The captured records, grouped by probe name.\n"
    "\n"
    "records() hands back one structured array carrying every probe\n"
    "interleaved; this splits it, so a consumer never writes the\n"
    "``recs[recs[\"probe\"] == id][\"value\"]`` filter or the id-to-name\n"
    "inversion by hand. Every REGISTERED probe gets a key, including one\n"
    "that captured nothing, so the key set is stable.\n"
    "\n"
    "Like records(), this does NOT consume — call it as often as you like.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, optional\n"
    "    Records to take from the front; 0 (the default) means all.\n"
    "index : bool, optional\n"
    "    When True each value is ``(n, values)`` — the input sample of each\n"
    "    event, a whole number.\n"
    "blocks : list of (int, int or None), optional\n"
    "    One ``(index, nanoseconds)`` a block: its first input sample, as "
    "given\n"
    "    to ``set_now()``, and when that sample was taken, or None if nobody\n"
    "    knows. Each value is then ``(t, values)`` with ``t`` a timestamp,\n"
    "    ``datetime64[ns]``: NaT for an event that lies before the first row "
    "or\n"
    "    in a block without a time. Every block needs its row, and the "
    "indices rise. It needs a sample rate.\n"
    "seconds : bool, optional\n"
    "    When True each value is ``(t, values)``, ``t`` the event's sample "
    "over\n"
    "    the sample rate, from sample 0. ``round(t * fs)`` is the sample "
    "again.\n"
    "fs : float, optional\n"
    "    The sample rate in Hz; 0 (the default) is the capture's own, from "
    "its\n"
    "    clock.\n"
    "at : str, optional\n"
    "    A probe's name. Each series then has one value for each record of "
    "that\n"
    "    probe, so that every probe is on its samples: a flag, which is "
    "written\n"
    "    only when it changes, beside its metric. A probe on ``last``, "
    "``next`` or\n"
    "    ``change``, as every state and flag is, has its latest value there; "
    "any\n"
    "    other has its record on that sample, or NaN. A row is one of\n"
    "    write_csv()'s. With `index` or `seconds` all share that axis.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "dict\n"
    "    ``{probe_name: values}``, or ``{probe_name: (n, values)}`` when\n"
    "    `index` is True, or ``{probe_name: (t, values)}`` with `blocks` or\n"
    "    `seconds`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    `blocks` is empty or does not rise; `seconds` or `blocks` has no "
    "sample\n"
    "    rate; or more than one of `index`, `blocks` and `seconds` is asked "
    "for\n"
    "    with `seconds`; or `at` names no probe, or is given with `n` or "
    "`blocks`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "A lock flag over its metric:\n"
    "\n"
    ">>> from doppler.telemetry import MemoryCapture, Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> lock, locked = tlm.probe(\"rx.lock\"), tlm.probe(\"rx.locked\")\n"
    ">>> tlm.set_cadence(\"rx.locked\", 1, \"change\")\n"
    ">>> with MemoryCapture(tlm, 64, None) as cap:\n"
    "...     for k, metric in enumerate([0.25, 0.5, 1.0, 0.75]):\n"
    "...         tlm.set_now(64 * k)\n"
    "...         tlm.emit(lock, metric)\n"
    "...         tlm.emit(locked, float(metric > 0.5))\n"
    ">>> rows = cap.read_dict(at=\"rx.lock\")\n"
    ">>> rows[\"rx.lock\"]\n"
    "array([0.25, 0.5 , 1.  , 0.75], dtype=float32)\n"
    ">>> rows[\"rx.locked\"]\n"
    "array([0., 0., 1., 1.], dtype=float32)\n"
    "\n"
    "Each probe with its own records:\n"
    "\n"
    ">>> from doppler.telemetry import MemoryCapture, Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> eid = tlm.probe(\"sync.e\")\n"
    ">>> with MemoryCapture(tlm, 64, None) as cap:\n"
    "...     tlm.set_now(0)\n"
    "...     tlm.emit(eid, 0.25)\n"
    "...     tlm.set_now(64)\n"
    ">>> n, v = cap.read_dict(index=True)[\"sync.e\"]\n"
    ">>> v\n"
    "array([0.25], dtype=float32)\n"
    ">>> n\n"
    "array([0], dtype=uint64)\n"
    ">>> t, v = cap.read_dict(seconds=True, fs=1e6)[\"sync.e\"]\n"
    ">>> t\n"
    "array([0.])\n" },
  { "load", (PyCFunction)(void (*) (void))MemoryCaptureObj_load,
    METH_CLASS | METH_O,
    "A filed capture, read back into memory.\n"
    "\n"
    "What a `Capture` wrote, closed and with the names from its sidecar, so\n"
    "records(), read_dict() and write_csv() work on it as on one made here.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str or os.PathLike\n"
    "    The file `Capture` was given; its ``<path>-meta`` has to lie beside "
    "it.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MemoryCapture\n"
    "    Closed, with a context of its own.\n"
    "\n"
    "Raises\n"
    "------\n"
    "OSError\n"
    "    A file cannot be read.\n"
    "ValueError\n"
    "    It is not a capture, or not all of one.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import os, tempfile\n"
    ">>> from doppler.telemetry import Capture, MemoryCapture, Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> path = os.path.join(tempfile.mkdtemp(), \"rx.tlm\")\n"
    ">>> with Capture(tlm, 256, path, None):\n"
    "...     tlm.set_now(256)\n"
    "...     tlm.emit(pid, 1.5)\n"
    ">>> MemoryCapture.load(path).read_dict()\n"
    "{'agc.gain_db': array([1.5], dtype=float32)}\n" },
  { "destroy", (PyCFunction)MemoryCaptureObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C destructor reports failure. Raised from an explicit call\n"
    "    and from ``__exit__`` alike, so a failing teardown propagates out\n"
    "    of a ``with`` block (gh-541).\n" },
  { "__enter__", (PyCFunction)MemoryCaptureObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a MemoryCapture be used in a `with` statement so its C resources\n"
    "are finalized deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MemoryCapture\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)MemoryCaptureObj_exit, METH_VARARGS,
    "Exit a context manager, finalizing the MemoryCapture.\n"
    "\n"
    "Equivalent to calling `close()`. The MemoryCapture is **not** released\n"
    "here: it stays usable, which is what makes results gathered during the\n"
    "`with` body readable after it. The memory is freed when the object is\n"
    "collected.\n"
    "\n"
    "Returns ``None``, so an exception raised inside the `with` body\n"
    "propagates normally; this never suppresses one.\n"
    "\n"
    "If the body raised and closing fails too, the body's exception is the\n"
    "one that propagates; the failed close is added to it as a note on\n"
    "Python 3.11 and later (gh-3206).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "exc_type : object | None\n"
    "    Exception class, or None. Ignored.\n"
    "exc : object | None\n"
    "    Exception instance, or None. Given a note if closing fails.\n"
    "tb : object | None\n"
    "    Traceback object, or None. Ignored.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If ``close()`` reports failure. ``__exit__`` calls it and raises\n"
    "    what it raises, so a failed finalize propagates out of the ``with``\n"
    "    block (gh-805 §H).\n" },
  { NULL, NULL, 0, NULL }
};

static PyTypeObject MemoryCaptureObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.telemetry.MemoryCapture",
  .tp_basicsize                           = sizeof (MemoryCaptureObject),
  .tp_dealloc = (destructor)MemoryCaptureObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Opens a capture that accumulates in memory instead of a file.\n"
    "\n"
    "Identical to dp_tlm_capture_open() with a NULL path, and exists as its "
    "own\n"
    "entry point because \"no file\" is a *different constructor*, not a\n"
    "degenerate path string: the two flavours differ in what they can answer\n"
    "afterwards. A memory capture can hand back its records\n"
    "(dp_tlm_capture_read()); a file capture cannot, because the file IS the\n"
    "capture. Splitting the constructors lets each Python flavour carry only "
    "the\n"
    "methods that mean something for it, rather than one class with an "
    "accessor\n"
    "that returns nothing half the time.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : Any\n"
    "    Telemetry context to capture. Must outlive the capture.\n"
    "block_samples : int\n"
    "    The LARGEST number of input samples processed between two boundaries "
    "—\n"
    "    the step of your own block loop, not a buffer size to tune.\n"
    "    Over-stating it costs only memory; under-stating it is the one way "
    "to\n"
    "    lose a record, and close() reports it.\n"
    "clock : Any\n"
    "    The pipeline's sample clock, borrowed for the sidecar's time base. "
    "Read\n"
    "    at close(), so later track() corrections are picked up. Must "
    "outlive\n"
    "    the capture. Pass None to state that there is no time base: the "
    "sidecar\n"
    "    then omits the rate and epoch keys rather than fabricating them into "
    "a\n"
    "    file that outlives the process. The argument itself is not omittable "
    "—\n"
    "    say None deliberately.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``capture could not "
    "be\n"
    "    opened: attach every probe BEFORE opening (the ring is sized from "
    "the\n"
    "    probe table, so no probes means no bound), pass a non-zero\n"
    "    block_samples, use a context with no capture already open, and — "
    "for\n"
    "    the file flavour — a writable path``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry, MemoryCapture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")   # probes FIRST: they set the "
    "bound\n"
    ">>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))\n"
    ">>> for blk in range(4):\n"
    "...     tlm.set_now(blk * 256)       # drains the block just finished\n"
    "...     tlm.emit(pid, float(blk))\n"
    ">>> cap.close()                      # raises if anything was lost\n"
    ">>> [float(v) for v in cap.records()[\"value\"]]\n"
    "[0.0, 1.0, 2.0, 3.0]\n"
    ">>> cap.dropped\n"
    "0\n",
  .tp_methods = MemoryCaptureObj_methods,
  .tp_getset  = MemoryCapture_getset,
  .tp_new     = MemoryCaptureObj_new,
  .tp_init    = (initproc)MemoryCaptureObj_init,
};
