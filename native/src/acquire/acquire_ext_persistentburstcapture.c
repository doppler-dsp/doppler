/* jm:generated acquire_ext_persistentburstcapture.c */
/*
 * acquire_ext_persistentburstcapture.c — PersistentBurstCapture type for the
 * acquire module.
 *
 * Included by acquire_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in acquire_ext_persistentburstcapture_extra.c.
 * Do NOT compile this file directly — only acquire_ext.c is compiled.
 */
/* ======================================================== */
/* PersistentBurstCaptureObject — wraps dp_burst_capture_state_t *       */
/* ======================================================== */

#include "doppler/burst_capture/burst_capture_core.h"

typedef struct
{
  PyObject_HEAD dp_burst_capture_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} PersistentBurstCaptureObject;

static void
PersistentBurstCaptureObj_dealloc (PersistentBurstCaptureObject *self)
{
  if (self->handle)
    dp_burst_capture_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
PersistentBurstCaptureObj_new (PyTypeObject *type, PyObject *args,
                               PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  PersistentBurstCaptureObject *self
      = (PersistentBurstCaptureObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
PersistentBurstCaptureObj_init (PersistentBurstCaptureObject *self,
                                PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "path", "preamble",   "burst_len",           "reps",
          "fs",   "cn0_dbhz",   "doppler_uncertainty", "pfa",
          "pd",   "noise_mode", "doppler_rate",        "rate_hypotheses",
          NULL };
  PyObject          *preamble_obj        = NULL;
  PyObject          *path                = NULL; /* fspath -> bytes */
  PyObject          *burst_len_obj       = NULL;
  unsigned long long burst_len_raw       = 8192;
  PyObject          *reps_obj            = NULL;
  unsigned long long reps_raw            = 5;
  double             fs                  = 1.0;
  double             cn0_dbhz            = DP_CORRELATOR_CN0_NONE;
  double             doppler_uncertainty = 0.0;
  double             pfa                 = 1e-3;
  double             pd                  = 0.9;
  const char        *noise_mode_str      = "mean";
  double             doppler_rate        = 0.0;
  PyObject          *rate_hypotheses_obj = NULL;
  unsigned long long rate_hypotheses_raw = 1;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "O&O|OOdddddsdO", kwlist, PyUnicode_FSConverter, &path,
          &preamble_obj, &burst_len_obj, &reps_obj, &fs, &cn0_dbhz,
          &doppler_uncertainty, &pfa, &pd, &noise_mode_str, &doppler_rate,
          &rate_hypotheses_obj))
    {
      Py_XDECREF (path);
      return -1;
    }
  if (burst_len_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (burst_len_obj);
      if (_ix == NULL)
        {
          Py_XDECREF (path);
          return -1;
        }
      burst_len_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((burst_len_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || burst_len_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "burst_len: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          Py_XDECREF (path);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t burst_len = (size_t)burst_len_raw;
  if (reps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (reps_obj);
      if (_ix == NULL)
        {
          Py_XDECREF (path);
          return -1;
        }
      reps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((reps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || reps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "reps: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          Py_XDECREF (path);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t reps       = (size_t)reps_raw;
  int    noise_mode = 0;
  if (strcmp (noise_mode_str, "mean") == 0)
    noise_mode = 0;
  else if (strcmp (noise_mode_str, "median") == 0)
    noise_mode = 1;
  else if (strcmp (noise_mode_str, "min") == 0)
    noise_mode = 2;
  else if (strcmp (noise_mode_str, "max") == 0)
    noise_mode = 3;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "noise_mode must be one of \"mean\", \"median\", \"min\", "
                    "\"max\", got '%s'",
                    noise_mode_str);
      Py_XDECREF (path);
      return -1;
    }
  if (rate_hypotheses_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (rate_hypotheses_obj);
      if (_ix == NULL)
        {
          Py_XDECREF (path);
          return -1;
        }
      rate_hypotheses_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((rate_hypotheses_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || rate_hypotheses_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "rate_hypotheses: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          Py_XDECREF (path);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t         rate_hypotheses = (size_t)rate_hypotheses_raw;
  PyArrayObject *preamble_arr    = jm_array_arg (
      preamble_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "preamble");
  if (!preamble_arr)
    {
      Py_XDECREF (path);
      return -1;
    }
  size_t preamble_len = (size_t)PyArray_SIZE (preamble_arr);
  self->handle        = dp_burst_capture_create_backed (
      PyBytes_AS_STRING (path),
      (const float _Complex *)PyArray_DATA (preamble_arr), preamble_len,
      burst_len, reps, fs, cn0_dbhz, doppler_uncertainty, pfa, pd, noise_mode,
      doppler_rate, rate_hypotheses);
  Py_XDECREF (path);
  Py_DECREF (preamble_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "BurstCapture: invalid parameter (need a non-empty "
                       "preamble with finite, non-zero energy, reps >= 1, fs "
                       "> 0, burst_len >= 1, cn0_dbhz finite or NaN, "
                       "doppler_rate >= 0, 0 <= rate_hypotheses <= 64 (0 = "
                       "auto; doppler_rate nonzero unless 1), 0 < pfa < 1, 0 "
                       "< pd < 1)");
      return -1;
    }
  return 0;
}

static PyObject *
PersistentBurstCaptureObj_push_max_out (PersistentBurstCaptureObject *self,
                                        PyObject                     *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  Py_ssize_t x_len = 0;
  if (!PyArg_ParseTuple (args, "n", &x_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_burst_capture_push_max_out (self->handle, (size_t)x_len));
}

static PyObject *
PersistentBurstCaptureObj_push (PersistentBurstCaptureObject *self,
                                PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PersistentBurstCapture is destroyed");
          return NULL;
        }
      size_t _omax = dp_burst_capture_push_max_out (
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PersistentBurstCapture is destroyed");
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
        n_out = dp_burst_capture_push (_jm_h, x, x_len, _ng0, _cap);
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
                        "PersistentBurstCapture.push: wrote %zu elements into "
                        "a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_burst_capture_push_max_out (self->handle,
                                                (size_t)PyArray_SIZE (x_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "PersistentBurstCapture.push: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_burst_capture_push (_jm_h, x, x_len, _d0, _cap);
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
                    "PersistentBurstCapture.push: wrote %zu elements into a "
                    "buffer of %zu",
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
PersistentBurstCaptureObj_detections_max_out (
    PersistentBurstCaptureObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_burst_capture_detections_max_out (self->handle, (size_t)n));
}

static PyArray_Descr *PersistentBurstCaptureObj_detections_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
PersistentBurstCaptureObj_detections_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (PersistentBurstCaptureObj_detections_dtype)
    {
      Py_INCREF (PersistentBurstCaptureObj_detections_dtype);
      return PersistentBurstCaptureObj_detections_dtype;
    }
  names = Py_BuildValue ("[sssss]", "epoch", "doppler_hz", "cn0_dbhz",
                         "test_stat", "peak_mag");
  if (!names)
    goto done;
  formats = PyList_New (5);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 4, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  offsets = Py_BuildValue (
      "[nnnnn]", (Py_ssize_t)offsetof (dp_burst_capture_detection_t, epoch),
      (Py_ssize_t)offsetof (dp_burst_capture_detection_t, doppler_hz),
      (Py_ssize_t)offsetof (dp_burst_capture_detection_t, cn0_dbhz),
      (Py_ssize_t)offsetof (dp_burst_capture_detection_t, test_stat),
      (Py_ssize_t)offsetof (dp_burst_capture_detection_t, peak_mag));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_burst_capture_detection_t));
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
      PersistentBurstCaptureObj_detections_dtype = out;
      Py_INCREF (PersistentBurstCaptureObj_detections_dtype);
    }
  return out;
}

static PyObject *
PersistentBurstCaptureObj_detections (PersistentBurstCaptureObject *self,
                                      PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact record dtype AND C-contiguity. Compared with
       * EquivTypes against the generated descr: a structured array's type
       * num is NPY_VOID, so a scalar enum cannot say what layout is
       * wanted, and coercing to one would silently reinterpret the
       * caller's buffer. */
      {
        PyArray_Descr *_want
            = PersistentBurstCaptureObj_detections_get_dtype ();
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PersistentBurstCapture is destroyed");
          return NULL;
        }
      size_t _omax
          = dp_burst_capture_detections_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PersistentBurstCapture is destroyed");
          return NULL;
        }
      size_t n_out = dp_burst_capture_detections (
          self->handle, (size_t)n,
          (dp_burst_capture_detection_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "PersistentBurstCapture.detections: wrote %zu "
                        "elements into a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim = (npy_intp)n_out;
      PyArray_Descr *_vdescr
          = PersistentBurstCaptureObj_detections_get_dtype ();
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
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_burst_capture_detections_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "PersistentBurstCapture.detections: output of %zu "
                    "elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = PersistentBurstCaptureObj_detections_get_dtype ();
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
  dp_burst_capture_detection_t *_d0
      = (dp_burst_capture_detection_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_burst_capture_detections (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "PersistentBurstCapture.detections: wrote %zu elements "
                    "into a buffer of %zu",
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
PersistentBurstCaptureObj_events_max_out (PersistentBurstCaptureObject *self,
                                          PyObject                     *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_burst_capture_events_max_out (self->handle, (size_t)n));
}

static PyArray_Descr *PersistentBurstCaptureObj_events_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
PersistentBurstCaptureObj_events_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (PersistentBurstCaptureObj_events_dtype)
    {
      Py_INCREF (PersistentBurstCaptureObj_events_dtype);
      return PersistentBurstCaptureObj_events_dtype;
    }
  names
      = Py_BuildValue ("[sssss]", "preamble_start", "doppler_hz_est",
                       "doppler_res_hz", "cn0_dbhz_est", "doppler_rate_hz_s");
  if (!names)
    goto done;
  formats = PyList_New (5);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  PyList_SET_ITEM (formats, 4, (PyObject *)PyArray_DescrFromType (NPY_DOUBLE));
  offsets = Py_BuildValue (
      "[nnnnn]",
      (Py_ssize_t)offsetof (dp_burst_capture_event_t, preamble_start),
      (Py_ssize_t)offsetof (dp_burst_capture_event_t, doppler_hz_est),
      (Py_ssize_t)offsetof (dp_burst_capture_event_t, doppler_res_hz),
      (Py_ssize_t)offsetof (dp_burst_capture_event_t, cn0_dbhz_est),
      (Py_ssize_t)offsetof (dp_burst_capture_event_t, doppler_rate_hz_s));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_burst_capture_event_t));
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
      PersistentBurstCaptureObj_events_dtype = out;
      Py_INCREF (PersistentBurstCaptureObj_events_dtype);
    }
  return out;
}

static PyObject *
PersistentBurstCaptureObj_events (PersistentBurstCaptureObject *self,
                                  PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact record dtype AND C-contiguity. Compared with
       * EquivTypes against the generated descr: a structured array's type
       * num is NPY_VOID, so a scalar enum cannot say what layout is
       * wanted, and coercing to one would silently reinterpret the
       * caller's buffer. */
      {
        PyArray_Descr *_want = PersistentBurstCaptureObj_events_get_dtype ();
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PersistentBurstCapture is destroyed");
          return NULL;
        }
      size_t _omax = dp_burst_capture_events_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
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
          PyErr_SetString (PyExc_RuntimeError,
                           "PersistentBurstCapture is destroyed");
          return NULL;
        }
      size_t n_out = dp_burst_capture_events (
          self->handle, (size_t)n,
          (dp_burst_capture_event_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "PersistentBurstCapture.events: wrote %zu elements "
                        "into a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = PersistentBurstCaptureObj_events_get_dtype ();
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
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_burst_capture_events_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "PersistentBurstCapture.events: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = PersistentBurstCaptureObj_events_get_dtype ();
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
  dp_burst_capture_event_t *_d0
      = (dp_burst_capture_event_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  size_t n_out = dp_burst_capture_events (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "PersistentBurstCapture.events: wrote %zu elements into a "
                    "buffer of %zu",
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
PersistentBurstCaptureObj_configure_search_raw (
    PersistentBurstCaptureObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  static char       *_kwlist[]        = { "doppler_bins", "n_noncoh", NULL };
  PyObject          *doppler_bins_obj = NULL;
  unsigned long long doppler_bins_raw = 0ULL;
  PyObject          *n_noncoh_obj     = NULL;
  unsigned long long n_noncoh_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist,
                                    &doppler_bins_obj, &n_noncoh_obj))
    return NULL;
  if (doppler_bins_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (doppler_bins_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      doppler_bins_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((doppler_bins_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || doppler_bins_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "doppler_bins: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t doppler_bins = (size_t)doppler_bins_raw;
  if (n_noncoh_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_noncoh_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_noncoh_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_noncoh_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_noncoh_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_noncoh: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n_noncoh = (size_t)n_noncoh_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  int _rc = dp_burst_capture_configure_search_raw (self->handle, doppler_bins,
                                                   n_noncoh);
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INVALID:
          PyErr_SetString (
              PyExc_ValueError,
              "configure_search_raw: doppler_bins must lie in 1..reps, "
              "n_noncoh in "
              "1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent "
              "looks "
              "(n_noncoh > 1) need rate_hypotheses 1; and n_noncoh x "
              "doppler_bins "
              "must not exceed the code periods refine reaches back (k_lo)");
          return NULL;
        case DP_ERR_MEMORY:
          PyErr_SetString (
              PyExc_MemoryError,
              "configure_search_raw: rebuilding the engine's grid could not "
              "allocate; the engine keeps its prior grid");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "configure_search_raw failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
PersistentBurstCaptureObj_release (PersistentBurstCaptureObject *self,
                                   PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "i", NULL };
  PyObject          *i_obj     = NULL;
  unsigned long long i_raw     = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &i_obj))
    return NULL;
  if (i_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (i_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      i_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((i_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || i_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "i: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t i = (size_t)i_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  int _rc = dp_burst_capture_release (self->handle, i);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "release failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
PersistentBurstCaptureObj_reset (PersistentBurstCaptureObject *self,
                                 PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  dp_burst_capture_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
PersistentBurstCaptureObj_state_bytes (PersistentBurstCaptureObject *self,
                                       PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_burst_capture_state_bytes (self->handle));
}

static PyObject *
PersistentBurstCaptureObj_get_state (PersistentBurstCaptureObject *self,
                                     PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  size_t    _n = dp_burst_capture_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_burst_capture_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
PersistentBurstCaptureObj_set_state (PersistentBurstCaptureObject *self,
                                     PyObject                     *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_burst_capture_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  int _rc = dp_burst_capture_set_state (self->handle, PyBytes_AS_STRING (arg));
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_MEMORY:
          PyErr_SetString (PyExc_MemoryError,
                           "set_state: the acquisition child's carrier needs "
                           "its delay-Doppler "
                           "map rebuilt, and the rebuild could not allocate; "
                           "the capture is "
                           "unchanged");
          return NULL;
        default:
          break;
        }
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
PersistentBurstCapture_getprop_preamble_start (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_preamble_start (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_doppler_hz_est (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_capture_get_doppler_hz_est (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_doppler_res_hz (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_capture_get_doppler_res_hz (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_cn0_dbhz_est (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_cn0_dbhz_est (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_doppler_rate_hz_s (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_capture_get_doppler_rate_hz_s (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_burst_len (PersistentBurstCaptureObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->burst_len);
}
static PyObject *
PersistentBurstCapture_getprop_refine_span (PersistentBurstCaptureObject *self,
                                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->refine_span);
}
static PyObject *
PersistentBurstCapture_getprop_min_gap (PersistentBurstCaptureObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->min_gap);
}
static PyObject *
PersistentBurstCapture_getprop_retain_span (PersistentBurstCaptureObject *self,
                                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->retain_span);
}
static PyObject *
PersistentBurstCapture_getprop_underpowered (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(self->handle->underpowered));
}
static PyObject *
PersistentBurstCapture_getprop_doppler_rate (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_doppler_rate (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_rate_hypotheses (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_rate_hypotheses (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_pd_predicted (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_pd_predicted (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_pd_burst (PersistentBurstCaptureObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_pd_burst (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_psl_db (PersistentBurstCaptureObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_psl_db (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_eta (PersistentBurstCaptureObject *self,
                                    void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_eta (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_eta_nc (PersistentBurstCaptureObject *self,
                                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_burst_capture_get_eta_nc (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_straddle_loss (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_capture_get_straddle_loss (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_doppler_bins (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_doppler_bins (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_n_noncoh (PersistentBurstCaptureObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_n_noncoh (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_code_bins (PersistentBurstCaptureObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_code_bins (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_doppler_span_hz (
    PersistentBurstCaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_burst_capture_get_doppler_span_hz (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_pending (PersistentBurstCaptureObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_pending (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_dropped (PersistentBurstCaptureObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_dropped (self->handle));
}
static PyObject *
PersistentBurstCapture_getprop_n_bursts (PersistentBurstCaptureObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError,
                       "PersistentBurstCapture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_burst_capture_get_n_bursts (self->handle));
}

static PyGetSetDef PersistentBurstCapture_getset[] = {
  { "preamble_start", (getter)PersistentBurstCapture_getprop_preamble_start,
    NULL,
    "Stream-absolute sample index the most recent window's preamble starts "
    "at; 0 before the first window and after reset(). Never late is refine's "
    "design goal, not a guarantee (a window that began after the preamble has "
    "destroyed the burst): refine takes the strongest whole-period position "
    "over a range reaching both sides of the anchor, so at low C/N0 it can "
    "pick a wrong repetition, early or late.\n",
    NULL },
  { "doppler_hz_est", (getter)PersistentBurstCapture_getprop_doppler_hz_est,
    NULL,
    "Folded/signed coarse Doppler estimate of the most recent window, Hz. "
    "Acquisition's own bin, mapped through dp_fftfreq -- the ONE home for "
    "that fold, because a consumer seeded on the wrong side of it is off by "
    "the full search span.\n",
    NULL },
  { "doppler_res_hz", (getter)PersistentBurstCapture_getprop_doppler_res_hz,
    NULL,
    "Acquisition's native Doppler bin width = "
    "fs/(len(preamble)*coherent_bins), Hz. The width of doppler_hz_est: the "
    "estimate is that value +/- half of this.\n",
    NULL },
  { "cn0_dbhz_est", (getter)PersistentBurstCapture_getprop_cn0_dbhz_est, NULL,
    "Estimated carrier-to-noise density of the most recent window (dB-Hz), "
    "backed out of the hit's test statistic. A LOWER BOUND: it tracks the "
    "true C/N0 while receiver noise dominates the CFAR estimate, then "
    "saturates at the code's own autocorrelation-sidelobe floor once the true "
    "C/N0 exceeds what this code and geometry can resolve -- a real ceiling, "
    "not a fault.\n",
    NULL },
  { "doppler_rate_hz_s",
    (getter)PersistentBurstCapture_getprop_doppler_rate_hz_s, NULL,
    "Refine's winning Doppler-rate hypothesis for the most recent window, "
    "Hz/s: the rate whose de-chirp made the whole preamble's coherent sum "
    "largest at its start, from refine's grid over [-doppler_rate, "
    "+doppler_rate] (at least as dense as the acquisition's, and searched "
    "whenever a rate is declared, even with one acquisition hypothesis). 0 "
    "without a declared rate. A hypothesis, not a fit: it names the grid "
    "point nearest the carrier's rate well above the design point, and less "
    "often near it (validate_acq_rate_pd's event-rate rows).\n",
    NULL },
  { "burst_len", (getter)PersistentBurstCapture_getprop_burst_len, NULL,
    "Samples in one emitted window -- the burst length this capture was built "
    "for, and the stride of a row in push()'s return.\n",
    NULL },
  { "refine_span", (getter)PersistentBurstCapture_getprop_refine_span, NULL,
    "Coalescing window, in samples -- the reach over which two detections\n"
    "are ONE preamble.\n"
    "\n"
    "Both sides of that test are burst STARTS (resolved code epochs), so "
    "this\n"
    "bounds start-to-start separation, NOT the dead air between bursts. The "
    "two\n"
    "differ by a whole burst, and reading it as dead air costs a caller real\n"
    "airtime for nothing: the gap actually required is\n"
    "`max(0, refine_span - burst_len)`, which is 0 whenever a burst is longer "
    "than\n"
    "the refine reach (doppler#1085).\n",
    NULL },
  { "min_gap", (getter)PersistentBurstCapture_getprop_min_gap, NULL,
    "Dead air to leave BETWEEN bursts, in samples — edge to edge, not\n"
    "start to start.\n"
    "\n"
    "Derived rather than documented as a rule the caller has to apply: a\n"
    "detection's anchor is the code epoch of whichever frame detected, and\n"
    "acquisition's framing is not aligned to the preamble, so the last frame "
    "that\n"
    "can detect sits up to `reps * code_period` past the true start. CLAIM "
    "merges\n"
    "two anchors closer than `refine_span`, so a pair survives only when\n"
    "`gap >= refine_span + reps*code_period - burst_len`.\n"
    "\n"
    "**Zero is a real answer** — a burst longer than `refine_span + reps*P` "
    "needs\n"
    "no gap for the claim rule's sake — but it does not mean zero is wise: a "
    "zero\n"
    "gap is a continuous stream rather than a burst link, and it measures 88% "
    "at a\n"
    "geometry where this reads 0.\n"
    "\n"
    "Replaces the prose `max(0, refine_span - burst_len)`, which was short by "
    "the\n"
    "whole detection-lag term: 32 samples against 528 at the C suite's "
    "geometry\n"
    "(doppler#1172).\n",
    NULL },
  { "retain_span", (getter)PersistentBurstCapture_getprop_retain_span, NULL,
    "History kept per anchor, in samples -- the MINIMUM TRAILING CONTEXT.\n"
    "\n"
    "`refine_span` plus one whole burst. A burst closer than this to the end "
    "of\n"
    "what has been pushed is held rather than emitted, because refine cannot "
    "yet\n"
    "see the samples it needs. Feed at least this many more, or the last "
    "burst of\n"
    "a capture never comes out.\n",
    NULL },
  { "underpowered", (getter)PersistentBurstCapture_getprop_underpowered, NULL,
    "True when the search cannot meet the requested `pd` at this `cn0_dbhz` "
    "and geometry — `pd_burst < pd`. The grid is still built, best-effort, so "
    "the symptom is bursts that are never captured rather than a failure. "
    "Construction also emits a UserWarning; this is the same fact as a value, "
    "for a caller that would rather ask than catch.\n",
    NULL },
  { "doppler_rate", (getter)PersistentBurstCapture_getprop_doppler_rate, NULL,
    "Doppler rate (Hz/s) the acquisition's coherent depth is bounded against: "
    "`doppler_bins <= f_epoch/sqrt(2*doppler_rate)`, so the carrier drifts "
    "less than half a slow-time row per block. 0 is no bound.\n",
    NULL },
  { "rate_hypotheses", (getter)PersistentBurstCapture_getprop_rate_hypotheses,
    NULL,
    "Doppler-rate hypotheses the acquisition searches, as given at "
    "construction, or the count the acquisition chose when it was built with "
    "0 (auto: the fewest whose residual stops limiting the depth); 1 is none "
    "-- `doppler_rate` then only caps the coherent depth. Above 1 "
    "`doppler_rate` is the span of the hypotheses, the depth is bounded by "
    "the residual `doppler_rate/(rate_hypotheses - 1)`, and refine tries the "
    "rates too.\n",
    NULL },
  { "pd_predicted", (getter)PersistentBurstCapture_getprop_pd_predicted, NULL,
    "Detection probability of ONE dwell of the sized grid lying wholly inside "
    "the preamble, at `cn0_dbhz`. A burst gets about `reps/doppler_bins` "
    "dwells at an alignment it does not choose, so compare `pd_burst`, not "
    "this, against the `pd` that was asked for.\n",
    NULL },
  { "pd_burst", (getter)PersistentBurstCapture_getprop_pd_burst, NULL,
    "Detection probability of one burst at `cn0_dbhz`: every dwell its "
    "preamble spans, at a uniform alignment against the stream, any one "
    "detecting. The number behind `underpowered`, and the one to compare "
    "against the `pd` that was asked for. It models the ENGINE; what refine "
    "loses afterwards is not in the model. Measured on a Zadoff-Chu 127 x 8 "
    "preamble, the capture delivers at least `pd_burst` at a 0.6 design point "
    "and at 0.9, the default `pd` (validation report §2.8). NaN with no "
    "design `cn0_dbhz`.\n",
    NULL },
  { "psl_db", (getter)PersistentBurstCapture_getprop_psl_db, NULL,
    "The preamble's peak sidelobe level, dB: the largest lag of its periodic "
    "autocorrelation OUTSIDE the mainlobe, relative to the peak. A "
    "detection's sidelobes sit this far below it, at delays the peak list's "
    "exclusion does not cover, so a burst clearing the threshold by more than "
    "`-psl_db` also lists its own sidelobe (with `max_peaks > 1`), and a "
    "strong burst's sidelobe can mask a weak one there. -29.8 dB for a "
    "31-chip m-sequence (1/31); `-inf` for a perfect sequence such as "
    "Zadoff-Chu. Fixed at construction.\n",
    NULL },
  { "eta", (getter)PersistentBurstCapture_getprop_eta, NULL,
    "Coherent detection gate: the normalised statistic a single-look decision "
    "must clear, from `pfa` spread across the search surface. In force when "
    "`n_noncoh == 1`.\n",
    NULL },
  { "eta_nc", (getter)PersistentBurstCapture_getprop_eta_nc, NULL,
    "Non-coherent detection gate — the one in force when `n_noncoh > 1`, "
    "which a burst search never chooses on its own (it reads 0 unless "
    "`configure_search_raw` pins looks). Higher than `eta` for the same "
    "`pfa`, because combining looks costs the threshold what it buys in "
    "sensitivity.\n",
    NULL },
  { "straddle_loss", (getter)PersistentBurstCapture_getprop_straddle_loss,
    NULL,
    "Correlation kept, worst case, by a burst landing BETWEEN grid points "
    "rather than on one. The search is a finite grid in Doppler and code "
    "phase, so a real burst almost never sits on a hypothesis exactly; this "
    "is what that costs, and it is already priced into `pd_predicted` and "
    "`pd_burst`.\n",
    NULL },
  { "doppler_bins", (getter)PersistentBurstCapture_getprop_doppler_bins, NULL,
    "Doppler hypotheses searched: the coherent depth chosen (the slow-time "
    "FFT length in code reps, <= reps), times the window-tile count when "
    "doppler_uncertainty exceeds the native span -- a tile keeps its own "
    "coherent depth when a design cn0_dbhz asks for one, and a hit's "
    "doppler_bin indexes all of window_bins * depth rows. This is the count "
    "to fold a hit's bin over (bin_to_signed(bin, doppler_bins) * "
    "doppler_res_hz is the signed Doppler); it is dp_correlator_grid_bins(), "
    "and the same number the burst search's doppler_bins reads. "
    "`configure_search_raw` pins it.\n",
    NULL },
  { "n_noncoh", (getter)PersistentBurstCapture_getprop_n_noncoh, NULL,
    "Non-coherent looks combined per decision. Above 1 the object needs that "
    "many frames before it can decide at all, which is why a caller sweeping "
    "in short dwells has to pin it.\n",
    NULL },
  { "code_bins", (getter)PersistentBurstCapture_getprop_code_bins, NULL,
    "Delay hypotheses per Doppler row: one repetition of the preamble, in "
    "samples (len(preamble)).\n",
    NULL },
  { "doppler_span_hz", (getter)PersistentBurstCapture_getprop_doppler_span_hz,
    NULL,
    "Unambiguous Doppler half-range, ± this. Beyond it the per-segment "
    "integrate-and-dump's sinc rolloff suppresses the correlation, so a burst "
    "outside the span is not merely harder to find — it is nulled.\n",
    NULL },
  { "pending", (getter)PersistentBurstCapture_getprop_pending, NULL,
    "Detections held because their burst window has NOT fully arrived.\n"
    "\n"
    "push() deliberately emits nothing for these: a window is returned when "
    "it is\n"
    "complete, not when it is guessed at. What this exists for is the other "
    "end --\n"
    "a caller closing a file or a socket while this is non-zero is discarding "
    "a\n"
    "burst that would have been captured, and every other read-back looks\n"
    "identical to \"nothing was ever there\".\n",
    NULL },
  { "dropped", (getter)PersistentBurstCapture_getprop_dropped, NULL,
    "Samples of look-back discarded while a queued detection still needed "
    "them, lifetime: the part of a dead detection's span -- one whose history "
    "is gone, so it can never be emitted -- behind the ring's tail. A "
    "shadowed detection is not counted. On a live stream this stays 0: push() "
    "never refuses input, a moved anchor is a later one, and a re-armed "
    "refine reads no further back than the history kept for an unarrived "
    "detection at or ahead of it. A resume carries all the look-back, so what "
    "makes it non-zero is a blob that names history it does not hold. A LOST "
    "BURST each, not a statistic -- it survives reset().\n",
    NULL },
  { "n_bursts", (getter)PersistentBurstCapture_getprop_n_bursts, NULL,
    "Windows emitted, lifetime.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
PersistentBurstCaptureObj_destroy (PersistentBurstCaptureObject *self,
                                   PyObject *Py_UNUSED (ignored))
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
      dp_burst_capture_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
PersistentBurstCaptureObj_enter (PersistentBurstCaptureObject *self,
                                 PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
PersistentBurstCaptureObj_exit (PersistentBurstCaptureObject *self,
                                PyObject                     *args)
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
      dp_burst_capture_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef PersistentBurstCaptureObj_methods[] = {

  { "push", (PyCFunction)(void *)PersistentBurstCaptureObj_push,
    METH_VARARGS | METH_KEYWORDS,
    "push(x, out) -> ndarray\n"
    "\n"
    "Stream raw cf32 samples and get back the SAMPLES of every burst whose "
    "window has fully arrived, concatenated: burst i occupies burst_len "
    "samples starting at i*burst_len, and events() returns the matching "
    "record for each. Samples feed the embedded burst search (a Correlator) "
    "and are retained in a history ring; when a detection fires, the refine "
    "stage correlates one code period at each preamble position to recover "
    "the exact preamble start -- the one quantity acquisition structurally "
    "cannot report, since its code_phase is a lag modulo one code period -- "
    "and the window is emitted the moment its last sample has arrived. It "
    "stops there: what to DO with a burst (demodulate it, write it to a file, "
    "ship it to another process) is the caller's. An empty return is normal, "
    "not an error: it means no burst completed in this call. Accepts any "
    "block size -- the history ring is a contiguous window over the stream "
    "and is never reset between bursts, so a burst whose tail falls outside "
    "one call is completed by a later one.\n"
    "\n"
    "Windows are concatenated: burst `i` occupies `burst_len` samples\n"
    "starting at `i*burst_len`, and events() returns the matching record for\n"
    "each. Every sample of x is consumed. An empty return is normal -- it\n"
    "means no burst completed in this call.\n"
    "\n"
    "It aborts the process in two places, both a defect in this object and\n"
    "neither reachable from any input or from any blob set_state() accepts:\n"
    "a history ring with no room after trim (the bound in the\n"
    "implementation's trim proves room), and an acquisition call that took\n"
    "nothing while input was left (each call starts with its result empty,\n"
    "and a push with its result empty takes at least the next frame, or the\n"
    "rest as carry). Each stops rather than spinning forever -- and in a\n"
    "Python host it ends the interpreter.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples, x_len long.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Written with the completed windows; may be NULL to drop.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Samples written -- always a multiple of `burst_len`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import BurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> win = cap.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> win.size % cap.burst_len        # whole windows, never a partial\n"
    "0\n"
    ">>> win.size                        # silence, so no burst completed\n"
    "0\n" },
  { "push_max_out", (PyCFunction)PersistentBurstCaptureObj_push_max_out,
    METH_VARARGS,
    "push_max_out(x_len) -> int\n"
    "\n"
    "Upper bound on samples push() can return for x_len input.\n"
    "\n"
    "Distinct bursts cannot overlap, so `x_len` samples complete at most\n"
    "`x_len/burst_len + 1` of them, plus whatever is already queued.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x_len : int\n"
    "    Samples the next push() will be given.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `(x_len/burst_len + 1 + queue capacity) * burst_len` samples.\n" },
  { "detections", (PyCFunction)(void *)PersistentBurstCaptureObj_detections,
    METH_VARARGS | METH_KEYWORDS,
    "detections(count=1, out=None) -> ndarray\n"
    "\n"
    "Every hit the search made in the last push(), unfiltered — before the "
    "claim rule coalesced the several detections of one preamble, and before "
    "the suppression window dropped the ones inside a burst already captured. "
    "So several rows can name one burst and a row can be a false alarm; that "
    "is the point. Each carries the STREAM-ABSOLUTE code epoch, which "
    "acquisition's own `code_phase` is not (it is a lag modulo one code "
    "period), plus the folded Doppler, the C/N0 lower bound and the CFAR "
    "statistic that gated it. Read `events()` instead for the bursts that "
    "survived and whose windows arrived. Valid until the next push(), reset() "
    "or set_state().\n"
    "\n"
    "BEFORE the claim rule and the suppression window: several rows can name\n"
    "one preamble, and a row can be a false alarm. That is the point -- this\n"
    "is what acquisition FOUND, and `events()` is what survived. Valid until\n"
    "the next push(), reset() or set_state().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[Any] | None\n"
    "    Destination rows; may be NULL to copy nothing (the count is still\n"
    "    returned).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    min(detections held, max_out): the rows copied, or with a NULL out\n"
    "    the rows that would have been.\n"
    "\n"
    "    One row per `dp_burst_capture_detection_t` record, with fields:\n"
    "\n"
    "    epoch : int\n"
    "        Stream-absolute code epoch of the hit.\n"
    "    doppler_hz : float\n"
    "        Signed coarse Doppler, folded, Hz.\n"
    "    cn0_dbhz : float\n"
    "        C/N0 estimate from the hit, dB-Hz.\n"
    "    test_stat : float\n"
    "        The CFAR gating statistic, peak over noise.\n"
    "    peak_mag : float\n"
    "        Raw CFAR peak magnitude.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import BurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> _ = cap.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> # what the search found, against what became a burst\n"
    ">>> len(cap.detections()) >= len(cap.events())\n"
    "True\n" },
  { "detections_max_out",
    (PyCFunction)PersistentBurstCaptureObj_detections_max_out, METH_VARARGS,
    "detections_max_out(n) -> int\n"
    "\n"
    "Raw detections available from the last push(). n is ignored.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Ignored: the count is the last push's, not a request.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Rows detections() can copy out now (0 before any push).\n" },
  { "events", (PyCFunction)(void *)PersistentBurstCaptureObj_events,
    METH_VARARGS | METH_KEYWORDS,
    "events(count=1, out=None) -> ndarray\n"
    "\n"
    "The event record for each burst the last push() returned. Row i "
    "describes the window at samples[i*burst_len ...] of that push. Valid "
    "until the next push(), reset() or set_state().\n"
    "\n"
    "Row `i` describes the window at `i*burst_len`. Valid until the next\n"
    "push(), reset() or set_state().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[Any] | None\n"
    "    Destination rows; may be NULL to copy nothing (the count is still\n"
    "    returned).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    min(windows of the last push, max_out): the rows copied, or with a\n"
    "    NULL out the rows that would have been.\n"
    "\n"
    "    One row per `dp_burst_capture_event_t` record, with fields:\n"
    "\n"
    "    preamble_start : int\n"
    "        Refined stream position of the preamble.\n"
    "    doppler_hz_est : float\n"
    "        Signed coarse Doppler, Hz.\n"
    "    doppler_res_hz : float\n"
    "        Acquisition's native bin width, Hz.\n"
    "    cn0_dbhz_est : float\n"
    "        C/N0 estimate from the hit, dB-Hz.\n"
    "    doppler_rate_hz_s : float\n"
    "        Refine's winning rate hypothesis, Hz/s: the rate whose de-chirp "
    "made the whole preamble's coherent sum largest at preamble_start. One of "
    "refine's R grid points from -doppler_rate to +doppler_rate, spaced "
    "2*doppler_rate/(R - 1); 0 without a declared rate (doppler_rate 0). "
    "Refine searches the grid whenever a rate is declared, with one "
    "acquisition hypothesis or many (doppler#2219). A hypothesis, not a fit, "
    "from the whole preamble rather than one dwell: it is the grid point "
    "nearest the carrier's rate in every event 23 dB over the design point, "
    "on or off the grid. At the design point it is in 82% to 89% of events "
    "whose rate is ON a grid point, but in 51% of those 0.4 of a step off "
    "one, where the neighbouring point is only 0.6 of a step away "
    "(validate_acq_rate_pd's event-rate rows; docs/design/burst-capture.md). "
    "Appended last, so positional initialisers do not shift (doppler#2219).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import BurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> win = cap.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> len(cap.events()) == win.size // cap.burst_len\n"
    "True\n" },
  { "events_max_out", (PyCFunction)PersistentBurstCaptureObj_events_max_out,
    METH_VARARGS,
    "events_max_out(n) -> int\n"
    "\n"
    "Records available from the last push(). n is ignored.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Ignored: the count is the last push's, not a request.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Event rows events() can copy out now: one per window returned.\n" },
  { "configure_search_raw",
    (PyCFunction)(void *)PersistentBurstCaptureObj_configure_search_raw,
    METH_VARARGS | METH_KEYWORDS,
    "configure_search_raw(doppler_bins, n_noncoh) -> None\n"
    "\n"
    "Pin the embedded burst search (a Correlator)'s search grid directly, "
    "bypassing the auto-sizing -- the escape hatch for a caller who wants a "
    "specific (doppler_bins, n_noncoh). Forwards to the engine unchanged.\n"
    "\n"
    "The escape hatch for a caller who wants a specific (doppler_bins,\n"
    "n_noncoh). Forwards to the engine, with one refusal of this object's\n"
    "own: a grid whose anchor can lag the preamble by more than refine\n"
    "reaches -- `n_noncoh * doppler_bins` code periods against `k_lo` -- is\n"
    "rejected rather than accepted and silently mis-refined. Acquisition\n"
    "stamps a hit at the end of the LAST accumulated look, so every look\n"
    "past the one holding the preamble moves the anchor a whole frame later;\n"
    "a burst has one frame of preamble, so `n_noncoh = 1` is the grid a\n"
    "capture wants and the sizer now always picks (doppler#1181).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "doppler_bins : int\n"
    "    Coherent depth to pin (see dp_correlator_configure_search_raw()).\n"
    "n_noncoh : int\n"
    "    Non-coherent looks to pin; `n_noncoh * doppler_bins` must not\n"
    "    exceed the refine reach.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``DP_ERR_INVALID``. The exception message is\n"
    "    ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh\n"
    "    in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks\n"
    "    (n_noncoh > 1) need rate_hypotheses 1; and n_noncoh x doppler_bins\n"
    "    must not exceed the code periods refine reaches back (k_lo)``.\n"
    "MemoryError\n"
    "    If the C call returns ``DP_ERR_MEMORY``. The exception message is\n"
    "    ``configure_search_raw: rebuilding the engine's grid could not\n"
    "    allocate; the engine keeps its prior grid``.\n"
    "ValueError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``configure_search_raw failed``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import BurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> cap.configure_search_raw(4, 1)   # 4 Doppler bins, coherent only\n" },
  { "release", (PyCFunction)(void *)PersistentBurstCaptureObj_release,
    METH_VARARGS | METH_KEYWORDS,
    "release(i) -> None\n"
    "\n"
    "Give back the span window `i` of the last push() claimed. An emitted "
    "window owns its whole span: detections inside it are the payload firing "
    "against the acquisition code, so they are HELD rather than reported. A "
    "consumer that knows better -- a demodulator whose CRC failed -- calls "
    "this for that window, and the held detections are searched again on the "
    "next push(). Unreleased, they are dropped when the next push() begins. "
    "Raises ValueError if `i` is not a window of the last push().\n"
    "\n"
    "An emitted window owns its whole span: a detection inside it is the\n"
    "payload firing against the acquisition code, not a new burst, so it is\n"
    "HELD rather than reported. Whether the window WAS a burst is a verdict\n"
    "this object cannot reach -- it stops at samples; error detection,\n"
    "whatever form the frame gives it, is the consumer's -- so a consumer\n"
    "that knows better calls this for that window, and the held detections\n"
    "are searched again on the next push(). Unreleased, they are dropped\n"
    "when the next push() begins, which is exactly the behaviour a consumer\n"
    "with no verdict always had.\n"
    "\n"
    "What it prevents (doppler#1181): a spurious window ending just after a\n"
    "real burst begins used to swallow that burst's first detections -- the\n"
    "receiver's own design says only a DECODED burst may own a span (§10.3,\n"
    "doppler#1004), and the capture underneath had been owning it on\n"
    "emission.\n"
    "\n"
    "Must be called BEFORE the next push(): `i` indexes THIS push's windows.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    Window index from the last push().\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``release failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import BurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> _ = cap.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> cap.release(0)   # no window 0 in a quiet push\n"
    "Traceback (most recent call last):\n"
    "  ...\n"
    "ValueError: release failed (rc=-4)\n" },
  { "reset", (PyCFunction)PersistentBurstCaptureObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Return to the searching state: resets the embedded acquisition, drops "
    "the history ring's contents, clears every queued detection and every "
    "read-back, so a fresh stream cannot inherit the previous one's position. "
    "Construction parameters are untouched.\n"
    "\n"
    "Resets the embedded acquisition, rewinds the history ring, clears every\n"
    "queued detection and every read-back. Construction parameters are\n"
    "untouched; `dropped` and `n_bursts` deliberately survive, because a\n"
    "lost burst stays lost and a lifetime count is a lifetime count.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.acquire import BurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> cap.push(np.zeros(4096, dtype=np.complex64)).size\n"
    "0\n"
    ">>> cap.reset()\n"
    ">>> cap.pending\n"
    "0\n" },
  { "state_bytes", (PyCFunction)PersistentBurstCaptureObj_state_bytes,
    METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the PersistentBurstCapture has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)PersistentBurstCaptureObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the PersistentBurstCapture has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)PersistentBurstCaptureObj_set_state, METH_O,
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
    "length differs from `state_bytes()`, the exception listed under Raises\n"
    "if the core rejects it, and ``RuntimeError`` if the\n"
    "PersistentBurstCapture has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` long.\n"
    "\n"
    "Raises\n"
    "------\n"
    "MemoryError\n"
    "    If the C call returns ``DP_ERR_MEMORY``. The exception message is\n"
    "    ``set_state: the acquisition child's carrier needs its\n"
    "    delay-Doppler map rebuilt, and the rebuild could not allocate; the\n"
    "    capture is unchanged``.\n"
    "ValueError\n"
    "    If the C core rejects the blob with any other non-zero status. The\n"
    "    exception message is ``set_state rejected the blob``.\n" },
  { "destroy", (PyCFunction)PersistentBurstCaptureObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)PersistentBurstCaptureObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a PersistentBurstCapture be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "PersistentBurstCapture\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)PersistentBurstCaptureObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the PersistentBurstCapture.\n"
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

static PyTypeObject PersistentBurstCaptureObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name
  = "doppler.acquire.PersistentBurstCapture",
  .tp_basicsize = sizeof (PersistentBurstCaptureObject),
  .tp_dealloc   = (destructor)PersistentBurstCaptureObj_dealloc,
  .tp_flags     = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a capture whose look-back lives in a FILE.\n"
    "\n"
    "Same object, same behaviour, one difference in where the history ring's\n"
    "pages come from: they are a `MAP_SHARED` mapping of path, so the ring's\n"
    "samples ARE the file's contents. There is no copy and no separate flush\n"
    "path — the kernel writes the pages back, and `get_state()` forces the "
    "point\n"
    "so a checkpoint and its history agree.\n"
    "\n"
    "Two things follow, and they are the reason to reach for this "
    "constructor:\n"
    "\n"
    "- **The blob stops carrying the look-back.** For an in-RAM capture the\n"
    "  retained history IS the blob (measured 2026-10-10: 8.47 MB at a\n"
    "  1029-symbol frame, 33.64 MB at 8029). Backed, `state_bytes()` is the\n"
    "  detection queue plus the acquisition child (83-88 kB there), because "
    "the\n"
    "  samples are already durable and the blob only has to name where in "
    "the\n"
    "  ring they sit.\n"
    "- **The history outlives the process.** Point a new capture at the same\n"
    "  path and the samples are there; restore the blob and it reaches back\n"
    "  across the restart into a burst that began before it.\n"
    "\n"
    "The file is created if absent and truncated to the ring's mapped size,\n"
    "which zeroes it. An existing file of exactly that size is adopted as it\n"
    "stands. That size is the capacity in bytes, `capacity * sizeof(float\n"
    "_Complex)`, rounded up to a whole page -- do not compute it from\n"
    "`burst_len`. The blob saves exactly the capacity in bytes; on a "
    "large-page\n"
    "system the file can be bigger.\n"
    "\n"
    "A blob from a backed capture does NOT restore into an in-RAM one, or "
    "the\n"
    "reverse: `state_bytes()` differs, so jm's length check rejects it. That "
    "is\n"
    "the intent — they are different configurations, and silently accepting "
    "one\n"
    "for the other would resume a capture whose history was somewhere else.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str | os.PathLike\n"
    "    File to back the ring with; not NULL and not empty.\n"
    "preamble : NDArray[np.complex64]\n"
    "    One period of the preamble, preamble_len samples.\n"
    "burst_len : int, default 8192\n"
    "    Samples in one burst -- what gets captured.\n"
    "reps : int, default 5\n"
    "    Preamble repetitions (>= 1).\n"
    "fs : float, default 1.0\n"
    "    Sample rate, Hz (> 0).\n"
    "cn0_dbhz : float, default DP_CORRELATOR_CN0_NONE\n"
    "    C/N0 the search is sized for, dB-Hz: any finite value, or NaN\n"
    "    (DP_CORRELATOR_CN0_NONE) for no design point.\n"
    "doppler_uncertainty : float, default 0.0\n"
    "    Doppler search half-range, Hz (0 = native).\n"
    "pfa : float, default 1e-3\n"
    "    Target false-alarm probability, in (0, 1).\n"
    "pd : float, default 0.9\n"
    "    Target detection probability, in (0, 1).\n"
    "noise_mode : Literal[\"mean\", \"median\", \"min\", \"max\"], default "
    "\"mean\"\n"
    "    The CFAR reference: the statistic the noise floor is estimated "
    "with,\n"
    "    which the detection threshold scales.\n"
    "    One of ``\"mean\"``, ``\"median\"``, ``\"min\"``, ``\"max\"``.\n"
    "doppler_rate : float, default 0.0\n"
    "    Doppler rate, Hz/s (>= 0), that caps the acquisition's coherent "
    "depth\n"
    "    at `f_epoch/sqrt(2*doppler_rate)` repetitions (doppler#1482); 0 is "
    "no\n"
    "    bound. With rate_hypotheses > 1 it is the span instead.\n"
    "rate_hypotheses : int, default 1\n"
    "    Doppler-rate hypotheses to search; see dp_burst_capture_create().\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``BurstCapture: "
    "invalid\n"
    "    parameter (need a non-empty preamble with finite, non-zero energy, "
    "reps\n"
    "    >= 1, fs > 0, burst_len >= 1, cn0_dbhz finite or NaN, doppler_rate "
    ">=\n"
    "    0, 0 <= rate_hypotheses <= 64 (0 = auto; doppler_rate nonzero "
    "unless\n"
    "    1), 0 < pfa < 1, 0 < pd < 1)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np, tempfile, os\n"
    ">>> from doppler.acquire import BurstCapture, PersistentBurstCapture\n"
    ">>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)\n"
    ">>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)\n"
    ">>> path = os.path.join(tempfile.mkdtemp(), \"ring.cf32\")\n"
    ">>> cap = PersistentBurstCapture(path, pre, burst_len=512,\n"
    "...                             reps=4, fs=2e6)\n"
    ">>> ram = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)\n"
    ">>> _ = cap.push(np.zeros(4096, dtype=np.complex64))\n"
    ">>> # the look-back is in the file, so the blob stops carrying the\n"
    ">>> # ring: twice retain_span rounded up to a power of two, 8 B a "
    "sample\n"
    ">>> ring = 1 << (2 * ram.retain_span - 1).bit_length()\n"
    ">>> ram.state_bytes() - cap.state_bytes() == ring * 8\n"
    "True\n"
    ">>> os.path.getsize(path) >= ring * 8   # rounded up to a page\n"
    "True\n",
  .tp_methods = PersistentBurstCaptureObj_methods,
  .tp_getset  = PersistentBurstCapture_getset,
  .tp_new     = PersistentBurstCaptureObj_new,
  .tp_init    = (initproc)PersistentBurstCaptureObj_init,
};
