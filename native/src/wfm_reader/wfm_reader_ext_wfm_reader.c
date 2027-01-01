/* jm:generated wfm_reader_ext_wfm_reader.c */
/*
 * wfm_reader_ext_wfm_reader.c — Reader type for the wfm_reader module.
 *
 * Included by wfm_reader_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_reader_ext_wfm_reader_extra.c.
 * Do NOT compile this file directly — only wfm_reader_ext.c is compiled.
 */
/* ======================================================== */
/* ReaderObject — wraps dp_wfm_reader_state_t *       */
/* ======================================================== */

#include "doppler/wfm_reader/wfm_reader_core.h"

typedef struct
{
  PyObject_HEAD dp_wfm_reader_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} ReaderObject;

static void
ReaderObj_dealloc (ReaderObject *self)
{
  if (self->handle)
    dp_wfm_reader_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
ReaderObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  ReaderObject *self = (ReaderObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
ReaderObj_init (ReaderObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]        = { "path", "sample_type", "endian", NULL };
  PyObject    *path            = NULL; /* fspath -> bytes */
  const char  *sample_type_str = "auto";
  const char  *endian_str      = "le";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O&|ss", kwlist,
                                    PyUnicode_FSConverter, &path,
                                    &sample_type_str, &endian_str))
    {
      Py_XDECREF (path);
      return -1;
    }
  int sample_type = 0;
  if (strcmp (sample_type_str, "auto") == 0)
    sample_type = DP_WFM_READER_STYPE_AUTO;
  else if (strcmp (sample_type_str, "cf32") == 0)
    sample_type = DP_WFM_READER_STYPE_CF32;
  else if (strcmp (sample_type_str, "cf64") == 0)
    sample_type = DP_WFM_READER_STYPE_CF64;
  else if (strcmp (sample_type_str, "ci32") == 0)
    sample_type = DP_WFM_READER_STYPE_CI32;
  else if (strcmp (sample_type_str, "ci16") == 0)
    sample_type = DP_WFM_READER_STYPE_CI16;
  else if (strcmp (sample_type_str, "ci8") == 0)
    sample_type = DP_WFM_READER_STYPE_CI8;
  else if (strcmp (sample_type_str, "f32") == 0)
    sample_type = DP_WFM_READER_STYPE_F32;
  else if (strcmp (sample_type_str, "f64") == 0)
    sample_type = DP_WFM_READER_STYPE_F64;
  else if (strcmp (sample_type_str, "i32") == 0)
    sample_type = DP_WFM_READER_STYPE_I32;
  else if (strcmp (sample_type_str, "i16") == 0)
    sample_type = DP_WFM_READER_STYPE_I16;
  else if (strcmp (sample_type_str, "i8") == 0)
    sample_type = DP_WFM_READER_STYPE_I8;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "sample_type must be one of \"auto\", \"cf32\", \"cf64\", "
                    "\"ci32\", \"ci16\", \"ci8\", \"f32\", \"f64\", \"i32\", "
                    "\"i16\", \"i8\", got '%s'",
                    sample_type_str);
      Py_XDECREF (path);
      return -1;
    }
  int endian = 0;
  if (strcmp (endian_str, "le") == 0)
    endian = 0;
  else if (strcmp (endian_str, "be") == 0)
    endian = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "endian must be one of \"le\", \"be\", got '%s'",
                    endian_str);
      Py_XDECREF (path);
      return -1;
    }
  const char *_why = NULL;
  self->handle     = dp_wfm_reader_create_why (PyBytes_AS_STRING (path),
                                               sample_type, endian, &_why);
  Py_XDECREF (path);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError,
                         "cannot open capture: no such file, unrecognised "
                         "file type, or an unsupported BLUE format mode "
                         "(only S and C are supported)");
      return -1;
    }
  return 0;
}

/* String-enum tables — order is the C int (the [[enum]] SSOT). */
static const char *const _enum_6_Reader_follow_end[] = {
  "none", "eof", "timeout", "interrupted", "error", "malformed", NULL,
};

static const char *const _enum_6_Reader_ftype[] = {
  "raw", "csv", "blue", "sigmf", NULL,
};

static const char *const _enum_6_Reader_stype[] = {
  "cf32", "cf64", "ci32", "ci16", "ci8", "f32",
  "f64",  "i32",  "i16",  "i8",   NULL,
};

static const char *const _enum_6_Reader_sample_mode[] = {
  "complex",
  "scalar",
  NULL,
};

static const char *const _enum_6_Reader_endian[] = {
  "le",
  "be",
  NULL,
};

static const char *const _enum_6_Reader_fs_source[] = {
  "none",
  "xdelta",
  "core:sample_rate",
  NULL,
};

static const char *const _enum_6_Reader_t0_source[] = {
  "none",
  "timecode",
  "sigmf",
  NULL,
};

static const char *const _enum_6_Reader_fc_source[] = {
  "none", "FREQ", "RF_FREQ", "CENTER_FREQ", "F_C", "core:frequency", NULL,
};

static PyObject *
ReaderObj_read_max_out (ReaderObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_wfm_reader_read_checked_max_out (self->handle, (size_t)n));
}

static PyObject *
ReaderObj_read (ReaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
          return NULL;
        }
      size_t _omax
          = dp_wfm_reader_read_checked_max_out (self->handle, (size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
          return NULL;
        }
      int         _status = 0;
      const char *_why    = NULL;
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_wfm_reader_read_checked (_jm_h, (size_t)n, _ng0, _cap,
                                            &_status, &_why);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          switch (_status)
            {
            case DP_ERR_INVALID:
              if (_why)
                PyErr_SetString (PyExc_ValueError, _why);
              else
                PyErr_SetString (PyExc_ValueError,
                                 "the pipe brought a line that is no sample");
              return NULL;
            default:
              break;
            }
          if (_why)
            PyErr_SetString (PyExc_OSError, _why);
          else
            PyErr_SetString (PyExc_OSError, "the pipe could not be read");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "Reader.read: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_wfm_reader_read_checked_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Reader.read: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  int         _status = 0;
  const char *_why    = NULL;
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_wfm_reader_read_checked (_jm_h, (size_t)n, _d0, _cap, &_status,
                                        &_why);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      return NULL;
    }
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      switch (_status)
        {
        case DP_ERR_INVALID:
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError,
                             "the pipe brought a line that is no sample");
          return NULL;
        default:
          break;
        }
      if (_why)
        PyErr_SetString (PyExc_OSError, _why);
      else
        PyErr_SetString (PyExc_OSError, "the pipe could not be read");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Reader.read: wrote %zu elements into a buffer of %zu",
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
ReaderObj_reset (ReaderObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  int _rc = dp_wfm_reader_reset (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "reset: the capture is a pipe, which can't go back to "
                    "its first sample",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
ReaderObj_read_follow_max_out (ReaderObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_wfm_reader_read_follow_checked_max_out (self->handle, (size_t)n));
}

static PyObject *
ReaderObj_read_follow (ReaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = 1;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
          return NULL;
        }
      size_t _omax = dp_wfm_reader_read_follow_checked_max_out (self->handle,
                                                                (size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
          return NULL;
        }
      int         _status = 0;
      const char *_why    = NULL;
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_wfm_reader_read_follow_checked (_jm_h, (size_t)n, _ng0,
                                                   _cap, &_status, &_why);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          switch (_status)
            {
            case DP_ERR_INVALID:
              if (_why)
                PyErr_SetString (PyExc_ValueError, _why);
              else
                PyErr_SetString (PyExc_ValueError,
                                 "the pipe brought a line that is no sample");
              return NULL;
            default:
              break;
            }
          if (_why)
            PyErr_SetString (PyExc_OSError, _why);
          else
            PyErr_SetString (PyExc_OSError, "the pipe could not be read");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Reader.read_follow: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap
      = dp_wfm_reader_read_follow_checked_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Reader.read_follow: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  int         _status = 0;
  const char *_why    = NULL;
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_wfm_reader_read_follow_checked (_jm_h, (size_t)n, _d0, _cap,
                                               &_status, &_why);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      return NULL;
    }
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      switch (_status)
        {
        case DP_ERR_INVALID:
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError,
                             "the pipe brought a line that is no sample");
          return NULL;
        default:
          break;
        }
      if (_why)
        PyErr_SetString (PyExc_OSError, _why);
      else
        PyErr_SetString (PyExc_OSError, "the pipe could not be read");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Reader.read_follow: wrote %zu elements into a buffer of %zu",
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
ReaderObj_seek (ReaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  static char *_kwlist[] = { "index", NULL };
  long long    index_raw = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "L", _kwlist, &index_raw))
    return NULL;
  int64_t index = (int64_t)index_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  int _rc = dp_wfm_reader_seek (self->handle, index);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "seek: index is negative, or past the end of the capture "
                    "(0 <= index <= num_samples), or the capture is a pipe, "
                    "which only goes forward",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
ReaderObj_seek_time (ReaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  static char *_kwlist[] = { "seconds", NULL };
  double       seconds   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &seconds))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  int _rc = dp_wfm_reader_seek_time (self->handle, seconds);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "seek_time: the capture declares no sample rate "
                    "(fs_source is 'none' -- raw and CSV always), or is a "
                    "pipe, which only goes forward, or the time is negative, "
                    "not finite, or past the end",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Reader_getprop_position (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_wfm_reader_get_position (self->handle));
}
static PyObject *
Reader_getprop_follow_timeout_ms (ReaderObject *self,
                                  void         *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_wfm_reader_get_follow_timeout_ms (self->handle));
}
static int
Reader_setprop_follow_timeout_ms (ReaderObject *self, PyObject *value,
                                  void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return -1;
    }
  long long v_raw = 0LL;
  if (!PyArg_Parse (value, "L", &v_raw))
    return -1;
  if (v_raw < 0 || v_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "follow_timeout_ms: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)v_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t v = (uint32_t)v_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return -1;
    }
  dp_wfm_reader_set_follow_timeout_ms (self->handle, v);
  return 0;
}
static PyObject *
Reader_getprop_ending (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_ending (self->handle));
  if (_v < 0 || _v >= 6)
    {
      PyErr_Format (PyExc_ValueError,
                    "ending holds out-of-range follow_end value %ld"
                    " (valid: 0..5)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_follow_end[_v]);
}
static PyObject *
Reader_getprop_file_type (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_file_type (self->handle));
  if (_v < 0 || _v >= 4)
    {
      PyErr_Format (PyExc_ValueError,
                    "file_type holds out-of-range ftype value %ld"
                    " (valid: 0..3)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_ftype[_v]);
}
static PyObject *
Reader_getprop_sample_type (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_sample_type (self->handle));
  if (_v < 0 || _v >= 10)
    {
      PyErr_Format (PyExc_ValueError,
                    "sample_type holds out-of-range stype value %ld"
                    " (valid: 0..9)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_stype[_v]);
}
static PyObject *
Reader_getprop_mode (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_mode (self->handle));
  if (_v < 0 || _v >= 2)
    {
      PyErr_Format (PyExc_ValueError,
                    "mode holds out-of-range sample_mode value %ld"
                    " (valid: 0..1)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_sample_mode[_v]);
}
static PyObject *
Reader_getprop_endian (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_endian (self->handle));
  if (_v < 0 || _v >= 2)
    {
      PyErr_Format (PyExc_ValueError,
                    "endian holds out-of-range endian value %ld"
                    " (valid: 0..1)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_endian[_v]);
}
static PyObject *
Reader_getprop_fs (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_wfm_reader_get_fs (self->handle));
}
static PyObject *
Reader_getprop_fc (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_wfm_reader_get_fc (self->handle));
}
static PyObject *
Reader_getprop_fs_source (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_fs_source (self->handle));
  if (_v < 0 || _v >= 3)
    {
      PyErr_Format (PyExc_ValueError,
                    "fs_source holds out-of-range fs_source value %ld"
                    " (valid: 0..2)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_fs_source[_v]);
}
static PyObject *
Reader_getprop_t0 (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_wfm_reader_get_t0 (self->handle));
}
static PyObject *
Reader_getprop_t0_source (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_t0_source (self->handle));
  if (_v < 0 || _v >= 3)
    {
      PyErr_Format (PyExc_ValueError,
                    "t0_source holds out-of-range t0_source value %ld"
                    " (valid: 0..2)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_t0_source[_v]);
}
static PyObject *
Reader_getprop_num_samples (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  size_t _got = 0;
  int    _rc  = dp_wfm_reader_get_num_samples (self->handle, &_got);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "num_samples: the capture is a pipe, and its length is "
                    "known only once its end has been read",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)_got);
}
static PyObject *
Reader_getprop_fc_source (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  long _v = (long)(dp_wfm_reader_get_fc_source (self->handle));
  if (_v < 0 || _v >= 6)
    {
      PyErr_Format (PyExc_ValueError,
                    "fc_source holds out-of-range fc_source value %ld"
                    " (valid: 0..5)",
                    _v);
      return NULL;
    }
  return PyUnicode_FromString (_enum_6_Reader_fc_source[_v]);
}
static PyObject *
Reader_getprop_trailing_bytes (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_wfm_reader_get_trailing_bytes (self->handle));
}
static PyObject *
Reader_getprop_annotations (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  char *_js = dp_wfm_reader_get_annotations (self->handle);
  if (!_js)
    {
      PyErr_SetString (
          PyExc_RuntimeError,
          "annotations: dp_wfm_reader_get_annotations returned NULL");
      return NULL;
    }
  PyObject *_mod = PyImport_ImportModule ("json");
  if (!_mod)
    {
      free (_js);
      return NULL;
    }
  PyObject *_v = PyObject_CallMethod (_mod, "loads", "s", _js);
  Py_DECREF (_mod);
  free (_js);
  if (!_v && PyErr_ExceptionMatches (PyExc_ValueError))
    {
      /* JSONDecodeError and UnicodeDecodeError are both
         ValueErrors: re-raise naming the property. */
#if PY_VERSION_HEX >= 0x030C0000
      PyObject *_e = PyErr_GetRaisedException ();
#else
      PyObject *_t, *_e, *_tb;
      PyErr_Fetch (&_t, &_e, &_tb);
      PyErr_NormalizeException (&_t, &_e, &_tb);
      Py_XDECREF (_t);
      Py_XDECREF (_tb);
#endif
      PyErr_Format (PyExc_ValueError,
                    "annotations: dp_wfm_reader_get_annotations returned "
                    "malformed JSON: %S",
                    _e ? _e : Py_None);
      Py_XDECREF (_e);
    }
  return _v;
}
static PyObject *
Reader_decode_keywords (const dp_wfm_keyword_t *_e)
{
  size_t _esz      = 0;
  int    _is_float = 0, _is_bytes = 0;
  switch (_e->type)
    {
    case 'A':
      _is_bytes = 1;
      break;
    case 'B':
      _esz = sizeof (int8_t);
      break;
    case 'I':
      _esz = sizeof (int16_t);
      break;
    case 'L':
      _esz = sizeof (int32_t);
      break;
    case 'T':
      _esz = sizeof (int32_t);
      break;
    case 'X':
      _esz = sizeof (int64_t);
      break;
    case 'F':
      _esz      = sizeof (float);
      _is_float = 1;
      break;
    case 'D':
      _esz      = sizeof (double);
      _is_float = 1;
      break;
    default:
      PyErr_Format (PyExc_ValueError, "unknown code '%c'", _e->type);
      return NULL;
    }
  if (_is_bytes)
    return PyUnicode_FromStringAndSize ((const char *)_e->value,
                                        (Py_ssize_t)_e->count);
  PyObject *_lst = PyList_New ((Py_ssize_t)_e->count);
  if (!_lst)
    return NULL;
  for (size_t _k = 0; _k < _e->count; _k++)
    {
      const uint8_t *_p  = (const uint8_t *)_e->value + _k * _esz;
      PyObject      *_it = NULL;
      if (_is_float)
        {
          switch (_e->type)
            {
            case 'F':
              {
                float _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyFloat_FromDouble ((double)_v);
                break;
              }
            case 'D':
              {
                double _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyFloat_FromDouble ((double)_v);
                break;
              }
            default:
              break;
            }
        }
      else
        {
          switch (_e->type)
            {
            case 'B':
              {
                int8_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'I':
              {
                int16_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'L':
              {
                int32_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'T':
              {
                int32_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'X':
              {
                int64_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            default:
              break;
            }
        }
      if (!_it)
        {
          Py_DECREF (_lst);
          return NULL;
        }
      PyList_SET_ITEM (_lst, (Py_ssize_t)_k, _it);
    }
  if (_e->count == 1)
    {
      PyObject *_s = PyList_GET_ITEM (_lst, 0);
      Py_INCREF (_s);
      Py_DECREF (_lst);
      return _s;
    }
  return _lst;
}

static PyObject *
Reader_getprop_keywords (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  size_t    _n = dp_wfm_reader_num_keywords (self->handle);
  PyObject *_c = PyDict_New ();
  if (!_c)
    return NULL;
  for (size_t _i = 0; _i < _n; _i++)
    {
      const char *_k = dp_wfm_reader_keyword_tag (self->handle, _i);
      if (!_k)
        {
          PyErr_Format (
              PyExc_RuntimeError,
              "keywords: dp_wfm_reader_keyword_tag returned NULL at index %zu",
              _i);
          Py_DECREF (_c);
          return NULL;
        }
      PyObject *_v
          = Reader_decode_keywords (dp_wfm_reader_keyword (self->handle, _i));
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
Reader_decode_header (const dp_wfm_keyword_t *_e)
{
  size_t _esz      = 0;
  int    _is_float = 0, _is_bytes = 0;
  switch (_e->type)
    {
    case 'A':
      _is_bytes = 1;
      break;
    case 'B':
      _esz = sizeof (int8_t);
      break;
    case 'I':
      _esz = sizeof (int16_t);
      break;
    case 'L':
      _esz = sizeof (int32_t);
      break;
    case 'T':
      _esz = sizeof (int32_t);
      break;
    case 'X':
      _esz = sizeof (int64_t);
      break;
    case 'F':
      _esz      = sizeof (float);
      _is_float = 1;
      break;
    case 'D':
      _esz      = sizeof (double);
      _is_float = 1;
      break;
    default:
      PyErr_Format (PyExc_ValueError, "unknown code '%c'", _e->type);
      return NULL;
    }
  if (_is_bytes)
    return PyUnicode_FromStringAndSize ((const char *)_e->value,
                                        (Py_ssize_t)_e->count);
  PyObject *_lst = PyList_New ((Py_ssize_t)_e->count);
  if (!_lst)
    return NULL;
  for (size_t _k = 0; _k < _e->count; _k++)
    {
      const uint8_t *_p  = (const uint8_t *)_e->value + _k * _esz;
      PyObject      *_it = NULL;
      if (_is_float)
        {
          switch (_e->type)
            {
            case 'F':
              {
                float _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyFloat_FromDouble ((double)_v);
                break;
              }
            case 'D':
              {
                double _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyFloat_FromDouble ((double)_v);
                break;
              }
            default:
              break;
            }
        }
      else
        {
          switch (_e->type)
            {
            case 'B':
              {
                int8_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'I':
              {
                int16_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'L':
              {
                int32_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'T':
              {
                int32_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            case 'X':
              {
                int64_t _v;
                memcpy (&_v, _p, sizeof _v);
                _it = PyLong_FromLongLong ((long long)_v);
                break;
              }
            default:
              break;
            }
        }
      if (!_it)
        {
          Py_DECREF (_lst);
          return NULL;
        }
      PyList_SET_ITEM (_lst, (Py_ssize_t)_k, _it);
    }
  if (_e->count == 1)
    {
      PyObject *_s = PyList_GET_ITEM (_lst, 0);
      Py_INCREF (_s);
      Py_DECREF (_lst);
      return _s;
    }
  return _lst;
}

static PyObject *
Reader_getprop_header (ReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Reader is closed");
      return NULL;
    }
  size_t    _n = dp_wfm_reader_num_header_fields (self->handle);
  PyObject *_c = PyDict_New ();
  if (!_c)
    return NULL;
  for (size_t _i = 0; _i < _n; _i++)
    {
      const char *_k = dp_wfm_reader_header_tag (self->handle, _i);
      if (!_k)
        {
          PyErr_Format (
              PyExc_RuntimeError,
              "header: dp_wfm_reader_header_tag returned NULL at index %zu",
              _i);
          Py_DECREF (_c);
          return NULL;
        }
      PyObject *_v = Reader_decode_header (
          dp_wfm_reader_header_field (self->handle, _i));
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

static PyGetSetDef Reader_getset[] = {
  { "position", (getter)Reader_getprop_position, NULL,
    "How far into the capture the reader is, in samples from the first one: 0 "
    "at open and after `reset()`, `num_samples` once the capture is "
    "exhausted, and whatever `seek()` was last given. Every read advances it "
    "-- `read()` and `read_follow()` alike -- so it is also how a following "
    "reader reports where the stream it is draining has got to.\n",
    NULL },
  { "follow_timeout_ms", (getter)Reader_getprop_follow_timeout_ms,
    (setter)Reader_setprop_follow_timeout_ms,
    "How long `read_follow()` waits for samples to arrive, in milliseconds; "
    "**0 (the default) waits forever**, which is the right answer for a "
    "stream with no end -- any finite budget fires during an ordinary quiet "
    "patch and reports an ending that has not happened. Set it only if the "
    "caller has its own reason to give up. A bounded wait that expires leaves "
    "`ending` at `\"timeout\"`.\n",
    NULL },
  { "ending", (getter)Reader_getprop_ending, NULL,
    "Why the last `read_follow()`, or the last `read()` from a pipe, came "
    "back empty: `\"none\"` while the capture is still live, `\"eof\"` once "
    "the writer closed and said so, or the pipe ended, `\"timeout\"` when "
    "`follow_timeout_ms` ran out, `\"interrupted\"` after a stop, whether "
    "Ctrl+C or `Interrupt.interrupt()`. After a call that raised it is "
    "`\"error\"` where a pipe could not be read, and `\"malformed\"` where it "
    "brought a line of CSV that is no sample. The values are doppler's own "
    "return codes (`DP_OK`, `DP_ERR_EOF`, `DP_ERR_TIMEOUT`, "
    "`DP_ERR_INTERRUPTED`, `DP_ERR_RECV`, `DP_ERR_INVALID`), so a C caller "
    "reads the same vocabulary every other transport uses.\n",
    NULL },
  { "file_type", (getter)Reader_getprop_file_type, NULL,
    "Which file type the capture turned out to be -- `\"raw\"`, `\"csv\"`, "
    "`\"blue\"` or `\"sigmf\"`. Detected from the file's CONTENT, not its "
    "name, so a CSV called `capture.dat` reports `\"csv\"` and a BLUE file "
    "called `capture.csv` reports `\"blue\"`. `\"raw\"` is also the fallback "
    "for a file nothing else recognised, so it means \"headerless interleaved "
    "I/Q at the sample_type you passed\" rather than a positive "
    "identification.\n",
    NULL },
  { "sample_type", (getter)Reader_getprop_sample_type, NULL,
    "The wire sample type the samples are being decoded FROM -- one of the "
    "complex `\"cf32\"`, `\"cf64\"`, `\"ci32\"`, `\"ci16\"`, `\"ci8\"`, or "
    "for a scalar (real) capture `\"f32\"`, `\"f64\"`, `\"i32\"`, `\"i16\"`, "
    "`\"i8\"`, so it always agrees with `mode`. For BLUE and SigMF this was "
    "read from the file's metadata and is authoritative; for raw and CSV it "
    "is simply the hint passed to the constructor, echoed back. `read()` "
    "returns `complex64` at unit scale regardless.\n",
    NULL },
  { "mode", (getter)Reader_getprop_mode, NULL,
    "Components per wire sample: `\"complex\"` for interleaved I/Q, "
    "`\"scalar\"` for a real capture. Only BLUE carries this (its `format` "
    "field's mode designator, `C` or `S`); every other file type is complex. "
    "A scalar capture still reads back as `complex64` -- the imaginary part "
    "is exactly 0, so a real signal lands on the real axis.\n",
    NULL },
  { "endian", (getter)Reader_getprop_endian, NULL,
    "Byte order of the samples on the wire, `\"le\"` or `\"be\"`. Read from "
    "the metadata for BLUE (the HCB's `head_rep`) and SigMF (the `_be`/`_le` "
    "datatype suffix); for raw it is the constructor hint echoed back. CSV is "
    "text and ignores it.\n",
    NULL },
  { "fs", (getter)Reader_getprop_fs, NULL,
    "Sample rate in Hz, or 0.0 when the file type does not carry one. BLUE "
    "derives it from the header's `xdelta` (fs = 1/xdelta); SigMF reads "
    "`core:sample_rate`. Raw and CSV have nowhere to record a rate, so they "
    "always report 0.0 -- whatever rate the capture was taken at has to "
    "travel with it by other means.\n",
    NULL },
  { "fc", (getter)Reader_getprop_fc, NULL,
    "Centre frequency in Hz, or 0.0 when nothing in the capture declares one. "
    "**0.0 is ambiguous on its own** -- a genuine baseband capture and a "
    "capture whose frequency could not be found report the same number -- so "
    "read `fc_source` alongside it: `\"none\"` there is what distinguishes "
    "them. SigMF takes it from `captures[0][\"core:frequency\"]`; BLUE from a "
    "`FREQ` keyword (see `fc_source` for the tags tried), in either the ASCII "
    "HCB keyword area or the typed extended header. Raw and CSV carry no "
    "metadata at all.\n",
    NULL },
  { "fs_source", (getter)Reader_getprop_fs_source, NULL,
    "Which metadata `fs` was read from -- `\"xdelta\"` for BLUE (the "
    "type-1000 adjunct, as 1/xdelta), `\"core:sample_rate\"` for SigMF, or "
    "`\"none\"` when nothing carried a rate. Raw and CSV always report "
    "`\"none\"`: they have nowhere to record one, so whatever rate the "
    "capture was taken at has to travel with it by other means.\n",
    NULL },
  { "t0", (getter)Reader_getprop_t0, NULL,
    "Capture start time in seconds since the UNIX epoch, or 0.0 when the "
    "capture does not declare one. **0.0 does not mean 1970** -- read "
    "`t0_source` alongside it, exactly as with `fc`/`fc_source`. This is the "
    "`t0` of `t = t0 + n/fs`: hand it to a `SampleClock` via `track()` and a "
    "replayed capture's timeline lands where the samples were taken, not "
    "where they are being replayed. BLUE carries it as a J1950 `timecode` in "
    "the header, converted here to the UNIX epoch; SigMF carries it as an ISO "
    "8601 `core:datetime` string in `captures[0]`.\n",
    NULL },
  { "t0_source", (getter)Reader_getprop_t0_source, NULL,
    "Where `t0` was read from -- `\"timecode\"` for a BLUE header that "
    "declares one, `\"sigmf\"` for a sidecar's "
    "`captures[0].\"core:datetime\"`, or `\"none\"`. **`\"none\"` is the "
    "common answer and the one that matters**: a zero BLUE timecode means the "
    "field was never set, not 1950-01-01, and doppler's own writer leaves it "
    "zero -- so a caller that skips this check dates every doppler-written "
    "capture to 1950. A SigMF stamp that is malformed, or that carries no "
    "timezone, also reads as `\"none\"`: taking a zone-less local time for "
    "UTC is wrong by hours and looks authoritative, where reporting nothing "
    "does not.\n",
    NULL },
  { "num_samples", (getter)Reader_getprop_num_samples, NULL,
    "Total samples in the capture, or 0 when the file type cannot say. BLUE "
    "takes it from the header's `data_size`; raw and SigMF divide the file "
    "length by the sample stride. A CSV has to be counted, so the first read "
    "of this property scans the file once (the scan is exact -- it parses "
    "rows the same way `read` does -- and leaves the read position alone); "
    "every later read is free. A pipe says it only in a finished BLUE file's "
    "header or once its end has been read; before that, ValueError.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On read, if ``dp_wfm_reader_get_num_samples`` returns non-zero\n"
    "    instead of writing a value. The exception message is ``num_samples:\n"
    "    the capture is a pipe, and its length is known only once its end\n"
    "    has been read``, with the return code appended.\n",
    NULL },
  { "fc_source", (getter)Reader_getprop_fc_source, NULL,
    "Which piece of metadata `fc` was read from -- the keyword's own tag "
    "(`\"FREQ\"`, `\"RF_FREQ\"`, `\"CENTER_FREQ\"`, `\"F_C\"`), "
    "`\"core:frequency\"` for SigMF, or `\"none\"` when nothing carried it. "
    "Check this before trusting `fc == 0.0`: `\"none\"` means not found, "
    "anything else means the capture really does say 0 Hz. BLUE type-1000 has "
    "no header field for centre frequency, so an RF capture conveys it as a "
    "keyword; `FREQ` in the HCB keyword area is the X-Midas convention and is "
    "tried first.\n",
    NULL },
  { "trailing_bytes", (getter)Reader_getprop_trailing_bytes, NULL,
    "Payload bytes left over after the last whole sample; 0 for a capture "
    "whose declared sample type and mode match its content, and always 0 for "
    "CSV. Non-zero means either the `sample_type`/`endian` hint is wrong for "
    "a headerless file type or the capture is truncated -- the reader cannot "
    "tell which, and stops at the last complete sample either way. This is "
    "the only signal available for a raw file: a wrong hint does not fail, it "
    "returns plausible garbage at the wrong stride. For a pipe it is known "
    "once the end has been read.\n",
    NULL },
  { "annotations", (getter)Reader_getprop_annotations, NULL,
    "The capture's SigMF annotations: the sidecar's `annotations` array, one "
    "dict per row with the SigMF keys as the file has them "
    "(`core:sample_start`, `core:sample_count`, `core:freq_lower_edge`, "
    "`core:label`, ...). Keys and strings are the file's. Numbers are "
    "re-printed by cJSON at 15 significant digits whenever that is within one "
    "ulp, so in a sidecar written elsewhere an integer past 2**53 comes back "
    "rounded, and a float with more than 15 significant digits can move by "
    "one ulp (and read back as an int if that lands on a whole number). A "
    "capture this library wrote reads back exactly, since its writer prints "
    "through the same cJSON: one written from a scene with Writer.annotate() "
    "gives the rows Composer.to_sigmf() gives for it. An empty list when "
    "there are none: a BLUE capture, a sidecar without the key, or a raw/CSV "
    "capture with no sidecar. A raw or CSV capture reads them from the "
    "sidecar this library's writer leaves beside it.\n",
    NULL },
  { "keywords", (getter)Reader_getprop_keywords, NULL,
    "The BLUE extended header as a {tag: value} dict, in file order; empty "
    "when the capture carries no extended header. Values follow the keyword "
    "type: a str for A, an int/float for a single-element numeric keyword, a "
    "list for a multi-element one. For a detached capture these come from the "
    "HEADER file. From a pipe they are only those ahead of the samples; what "
    "stands behind them, where `Writer` puts its own, is not read, not at the "
    "end either.\n",
    NULL },
  { "header", (getter)Reader_getprop_header, NULL,
    "The BLUE header control block as a {field: value} dict, under the names "
    "the format itself uses -- `version`, `head_rep`, `data_rep`, `detached`, "
    "`protected`, `pipe`, `ext_start`, `ext_size`, `data_start`, `data_size`, "
    "`type`, `format`, `flagmask`, `timecode`, `inlet`, `outlets`, `outmask`, "
    "`pipeloc`, `pipesize`, `in_byte`, `out_byte`, `outbytes`, `keylength`, "
    "and the type-1000 adjunct `xstart`, `xdelta`, `xunits`. Empty for a "
    "non-BLUE file type. Nothing is renamed or omitted, so what you see is "
    "what the file holds; the decoded keywords are in `keywords`.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
ReaderObj_destroy (ReaderObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_wfm_reader_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
ReaderObj_enter (ReaderObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
ReaderObj_exit (ReaderObject *self, PyObject *args)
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
      dp_wfm_reader_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

/* ---- Block iterator: stream() / __iter__ --------------- */
_Static_assert ((DP_STREAM_BLOCK) == 65536,
                "DP_STREAM_BLOCK is not 65536, the value the manifest gives");

typedef struct
{
  PyObject_HEAD PyObject *src; /* the Reader instance (holds a reference) */
  PyObject               *on_block; /* post-yield hook, or NULL */
  PyObject               *prev;  /* last block, held for the post-yield hook */
  Py_ssize_t              block; /* producer argument (block / sample count) */
  Py_ssize_t              count; /* block cap, or -1 when unbounded */
  Py_ssize_t              emitted; /* blocks yielded so far */
  const char             *read;    /* the method this iterator drives */
} ReaderStreamIter;

static PyTypeObject ReaderStreamIterType;

static void
ReaderStreamIter_dealloc (ReaderStreamIter *it)
{
  Py_XDECREF (it->src);
  Py_XDECREF (it->on_block);
  Py_XDECREF (it->prev);
  Py_TYPE (it)->tp_free ((PyObject *)it);
}

static PyObject *
ReaderStreamIter_next (ReaderStreamIter *it)
{
  /* Fire on_block AFTER the consumer processed the previous block, so a
     pacing hook can account for the consumer's own time. */
  if (it->on_block && it->prev)
    {
      PyObject *r
          = PyObject_CallFunctionObjArgs (it->on_block, it->prev, NULL);
      Py_CLEAR (it->prev);
      if (!r)
        return NULL;
      Py_DECREF (r);
    }
  if (it->count >= 0 && it->emitted >= it->count)
    return NULL;
  PyObject *blk = PyObject_CallMethod (it->src, it->read, "n", it->block);
  if (!blk)
    return NULL;
  Py_ssize_t n = PySequence_Size (blk);
  if (n < 0)
    {
      Py_DECREF (blk);
      return NULL;
    }
  if (n == 0)
    { /* producer drained — stop iteration */
      Py_DECREF (blk);
      return NULL;
    }
  it->emitted++;
  if (it->on_block)
    {
      Py_INCREF (blk);
      it->prev = blk;
    }
  return blk;
}

static PyTypeObject ReaderStreamIterType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.ReaderStreamIter",
  .tp_basicsize                           = sizeof (ReaderStreamIter),
  .tp_dealloc  = (destructor)ReaderStreamIter_dealloc,
  .tp_flags    = Py_TPFLAGS_DEFAULT,
  .tp_doc      = "Block iterator over Reader.",
  .tp_iter     = PyObject_SelfIter,
  .tp_iternext = (iternextfunc)ReaderStreamIter_next,
};

static PyObject *
ReaderObj_make_iter (ReaderObject *self, Py_ssize_t block, Py_ssize_t count,
                     PyObject *on_block, const char *read)
{
  /* tp_alloc zeroes the object: a field added to the iterator and not
     named below starts empty, not as garbage (gh-2292). */
  ReaderStreamIter *it = (ReaderStreamIter *)ReaderStreamIterType.tp_alloc (
      &ReaderStreamIterType, 0);
  if (!it)
    return NULL;
  Py_INCREF (self);
  it->src = (PyObject *)self;
  Py_XINCREF (on_block);
  it->on_block = on_block;
  it->prev     = NULL;
  it->block    = block;
  it->count    = count;
  it->emitted  = 0;
  it->read     = read;
  return (PyObject *)it;
}

static PyObject *
ReaderObj_stream (ReaderObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "block", "follow", NULL };
  Py_ssize_t   block    = 65536;
  int          _flag    = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|np", kwlist, &block, &_flag))
    return NULL;
  if (block <= 0)
    {
      PyErr_SetString (PyExc_ValueError, "block must be > 0");
      return NULL;
    }
  return ReaderObj_make_iter (self, block, -1, NULL,
                              _flag ? "read_follow" : "read");
}

static PyObject *
ReaderObj_getiter (ReaderObject *self)
{
  return ReaderObj_make_iter (self, 65536, -1, NULL, "read");
}

static PyMethodDef ReaderObj_methods[] = {

  { "read", (PyCFunction)(void *)ReaderObj_read, METH_VARARGS | METH_KEYWORDS,
    "read(count=1, out=None) -> ndarray\n"
    "\n"
    "Read up to count samples, returning them as `complex64`.\n"
    "\n"
    "Samples come out at unit scale whatever the wire type was: a float type\n"
    "is reinterpreted, an integer type is divided by its full scale. Returns\n"
    "fewer than asked at the end of the capture, and 0 once it is exhausted,\n"
    "so a `while` over the result terminates. Never returns more than the\n"
    "file's declared payload — trailing bytes past `data_size` (an extended\n"
    "header, X-Midas slack) are not samples.\n"
    "\n"
    "From a pipe it waits until it has all n samples or the sender has\n"
    "closed. A stop ends that wait with 0: nothing is lost, the next read\n"
    "begins with what had come. `ending` then says why a read came back\n"
    "empty.\n"
    "\n"
    "A pipe that can't be read, and a line of CSV in it that is no sample,\n"
    "are not its end: the samples before them come first, and the next call\n"
    "refuses. A last line that the end cut off counts as\n"
    "::dp_wfm_reader_get_trailing_bytes.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    destination, at least max_out samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    samples written to out, at most min(n, max_out); 0 at the end of\n"
    "    the capture (or when n or max_out is 0). In C `SIZE_MAX` on a\n"
    "    refusal.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call refuses and reports ``DP_ERR_INVALID`` in\n"
    "    ``*status``. The exception message is the reason the C call gives,\n"
    "    or ``the pipe brought a line that is no sample`` when it gives\n"
    "    none.\n"
    "OSError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is the reason the C call gives, or\n"
    "    ``the pipe could not be read`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> from doppler.wfm import Composer, Reader, Segment, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"capture.blue\"\n"
    ">>> x = Composer([Segment(\"qpsk\", sps=8, "
    "num_samples=1024)]).compose()\n"
    ">>> with Writer(p, file_type=\"blue\", sample_type=\"ci16\",\n"
    "...             fs=2.4e6, fc=1.2e9) as w:\n"
    "...     _ = w.write(x)\n"
    ">>> r = Reader(p)\n"
    ">>> r.file_type, r.sample_type, r.endian\n"
    "('blue', 'ci16', 'le')\n"
    ">>> r.fs, r.fc, r.fc_source\n"
    "(2400000.0, 1200000000.0, 'FREQ')\n"
    ">>> total = 0\n"
    ">>> while len(block := r.read(256)):\n"
    "...     total += len(block)\n"
    ">>> total\n"
    "1024\n"
    ">>> r.close()\n"
    ">>> tmp.cleanup()   # directory and contents removed\n" },
  { "read_max_out", (PyCFunction)ReaderObj_read_max_out, METH_VARARGS,
    "read_max_out(n) -> int\n"
    "\n"
    "::dp_wfm_reader_read_max_out, of the checked form.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    the requested sample count.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the most samples one ::dp_wfm_reader_read_checked of n gives.\n" },
  { "reset", (PyCFunction)ReaderObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Rewind to the first sample of the capture.\n"
    "\n"
    "`seek()` at index 0, and nothing else — one implementation of \"put the\n"
    "read position at sample k\" rather than two that can drift. It lands\n"
    "where the payload starts (512 bytes into an attached BLUE file, byte 0\n"
    "of a `.det` or a raw/SigMF payload), so the capture reads again from\n"
    "the top. The file's metadata and decoded keywords are unaffected: they\n"
    "came from the header and do not change.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``reset: the capture is a pipe, which can't go back to its first\n"
    "    sample``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> from doppler.wfm import Reader\n"
    "    >>> obj = Reader(path=...)\n"
    "    >>> obj.reset()\n" },
  { "read_follow", (PyCFunction)(void *)ReaderObj_read_follow,
    METH_VARARGS | METH_KEYWORDS,
    "read_follow(count=1, out=None) -> ndarray\n"
    "\n"
    "Read whatever whole samples have arrived in a capture that is still "
    "being written, blocking until at least one does. Unlike `read()`, a "
    "short result does not mean end-of-file: the reader waits. By default it "
    "waits as long as it takes, which is the right answer for a stream with "
    "no end; `follow_timeout_ms` bounds the wait. An empty result means there "
    "is no more to wait for; read `ending` for why. Ctrl+C ends the wait at "
    "once with a KeyboardInterrupt, and `Interrupt.interrupt()` ends it with "
    "an empty result; both leave `ending` at `\"interrupted\"`. Neither loses "
    "a sample: what is in the file is returned first, and the next call goes "
    "on from there. Never consumes a partial sample, so a writer flushing "
    "mid-sample cannot desynchronise the stream.\n"
    "\n"
    "Blocks until whole samples arrive. A short result does not mean\n"
    "end-of-file the way ::dp_wfm_reader_read's does -- the reader waits.\n"
    "**Zero means there is no more to wait for**: the call does not come\n"
    "back for \"not yet\". ::dp_wfm_reader_get_ending says why: the writer\n"
    "closed, a stop was requested, or a bounded wait ran out.\n"
    "\n"
    "Polls the file once per interrupt slice. Data already on disk is\n"
    "returned before any stop is honored; in a pipe it stays there for the\n"
    "next call. Only whole samples are consumed, so a writer flushing\n"
    "mid-sample cannot desynchronize the stream. For a BLUE capture the end\n"
    "is the writer patching `data_size` at close; raw, CSV and SigMF carry\n"
    "no end marker, so only a stop or a bounded budget ends their wait.\n"
    "\n"
    "A CSV capture is followed as ::dp_wfm_reader_read reads it, line by\n"
    "line, and gives the same samples (#2658). Its unit is a complete line:\n"
    "one the writer has not finished with a newline is left unread until it\n"
    "is, and a complete line that does not parse stops the read there, as it\n"
    "stops ::dp_wfm_reader_read, so the follow then waits.\n"
    "\n"
    "A pipe does say when it ends: when the sender closes, this returns 0\n"
    "with ending ::DP_WFM_FOLLOW_EOF, whatever the file type.\n"
    "\n"
    "A pipe that can't be read, and a line of CSV in it that is no sample,\n"
    "are not its end: the samples before them come first, and the next call\n"
    "refuses. A last line that the end cut off counts as\n"
    "::dp_wfm_reader_get_trailing_bytes.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    destination, at least max_out samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    samples written (at most min(n, max_out)), or 0 when the capture\n"
    "    ended -- then ::dp_wfm_reader_get_ending says why. Also 0, with\n"
    "    ending ::DP_WFM_FOLLOW_NONE, if n or max_out is 0. In C `SIZE_MAX`\n"
    "    on a refusal.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call refuses and reports ``DP_ERR_INVALID`` in\n"
    "    ``*status``. The exception message is the reason the C call gives,\n"
    "    or ``the pipe brought a line that is no sample`` when it gives\n"
    "    none.\n"
    "OSError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is the reason the C call gives, or\n"
    "    ``the pipe could not be read`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Reader, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"capture.blue\"\n"
    ">>> x = np.zeros(8, dtype=np.complex64)\n"
    ">>> with Writer(p, file_type=\"blue\", sample_type=\"ci16\", fs=2.4e6) "
    "as w:\n"
    "...     _ = w.write(x)\n"
    ">>> r = Reader(p)\n"
    ">>> total = 0\n"
    ">>> while len(block := r.read_follow(4)):   # 0 only when the capture "
    "ends\n"
    "...     total += len(block)\n"
    ">>> total, r.ending\n"
    "(8, 'eof')\n"
    ">>> r.close()\n"
    ">>> tmp.cleanup()\n" },
  { "read_follow_max_out", (PyCFunction)ReaderObj_read_follow_max_out,
    METH_VARARGS,
    "read_follow_max_out(n) -> int\n"
    "\n"
    "::dp_wfm_reader_read_follow_max_out, of the checked form.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    the requested sample count.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    n.\n" },
  { "seek", (PyCFunction)(void *)ReaderObj_seek, METH_VARARGS | METH_KEYWORDS,
    "seek(index) -> None\n"
    "\n"
    "Move the read position to sample index.\n"
    "\n"
    "Random access, in the timebase the data owns. The index is **absolute**\n"
    "— 0 is the first sample, there is no `whence` — and it is in SAMPLES,\n"
    "which is the only unit every container can answer: `fs` is 0.0 on a\n"
    "headerless capture, so a time would mean nothing there — see\n"
    "`seek_time()`, which refuses rather than pretend.\n"
    "\n"
    "Cost follows the container. Raw, BLUE and SigMF are strided, so this is\n"
    "one `fseek` to `data_start + index * bytes_per_sample`. **CSV is\n"
    "delimited rather than strided** and has no byte arithmetic at all, so\n"
    "it is a scan: forward from the current position when seeking forward,\n"
    "from the first sample when seeking back. A loop that seeks forward\n"
    "monotonically therefore walks the file once, not once per seek.\n"
    "\n"
    "Seeking to `num_samples` exactly is legal and lands at the end, where\n"
    "`read()` returns 0. Past it is refused, as is a negative index: that is\n"
    "a caller's arithmetic gone wrong, and a silent empty read would hide\n"
    "it. **A refused seek does not move the read position** — the bound is\n"
    "checked before anything moves, and the CSV scan puts the position back\n"
    "if it runs out.\n"
    "\n"
    "On a capture still being written, the bound is what is on disk right\n"
    "now, measured at the call. A BLUE capture whose writer has not closed\n"
    "yet still carries the placeholder `data_size` it opened with, so its\n"
    "declared length is not used until the writer patches it in;\n"
    "`read_follow()` is the read that works on such a capture, and seeking\n"
    "does not change that.\n"
    "\n"
    "A pipe only goes forward: every index but the current position is\n"
    "refused.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "index : int\n"
    "    sample to move to; 0 to `num_samples` inclusive.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``seek: index is negative, or past the end of the capture (0 <=\n"
    "    index <= num_samples), or the capture is a pipe, which only goes\n"
    "    forward``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Composer, Reader, Segment, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"capture.blue\"\n"
    ">>> x = Composer([Segment(\"qpsk\", sps=8, "
    "num_samples=1024)]).compose()\n"
    ">>> w = Writer(p, file_type=\"blue\", sample_type=\"cf32\", fs=2.4e6)\n"
    ">>> _ = w.write(x)\n"
    ">>> w.close()\n"
    ">>> r = Reader(p)\n"
    ">>> r.seek(600)                  # straight there, no decode first\n"
    ">>> np.array_equal(r.read(424), x[600:])\n"
    "True\n"
    ">>> r.position                      # the read left us at the end\n"
    "1024\n"
    ">>> try:                            # past the end is a refusal...\n"
    "...     r.seek(1025)\n"
    "... except ValueError:\n"
    "...     print(\"refused\")\n"
    "refused\n"
    ">>> r.position                      # ...that did not move us\n"
    "1024\n"
    ">>> r.close()\n"
    ">>> tmp.cleanup()\n" },
  { "seek_time", (PyCFunction)(void *)ReaderObj_seek_time,
    METH_VARARGS | METH_KEYWORDS,
    "seek_time(seconds) -> None\n"
    "\n"
    "Move the read position to seconds into the capture.\n"
    "\n"
    "`seek()` over `index = round(seconds * fs)`, and the rounding is to\n"
    "nearest. The conversion is the whole method; the REFUSAL is the point\n"
    "of having it.\n"
    "\n"
    "A capture that declares no sample rate reports `fs == 0.0`, and that is\n"
    "raw and CSV always — neither container has anywhere to record one. A\n"
    "caller computing `round(t * r.fs)` for itself gets sample 0 for every\n"
    "time, silently. So this refuses when `fs_source` says nothing declared\n"
    "a rate, rather than convert through one — the same reason the\n"
    "provenance accessors exist at all.\n"
    "\n"
    "**Seconds are measured from the FIRST SAMPLE of the capture, never from\n"
    "the UNIX epoch.** A capture's absolute start is `t0`, and `t0_source`\n"
    "is `none` on every capture written without one — doppler's own writer\n"
    "included, unless it is given a `t0` — so an absolute face would be\n"
    "unusable by default. Converting is the caller's, and it is\n"
    "`r.seek_time(t_unix - r.t0)` once `t0_source` says there is a `t0` to\n"
    "subtract.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "seconds : float\n"
    "    offset from the first sample; 0 to `num_samples / fs` inclusive.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``seek_time: the capture declares no sample rate (fs_source is\n"
    "    'none' -- raw and CSV always), or is a pipe, which only goes\n"
    "    forward, or the time is negative, not finite, or past the end``,\n"
    "    with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Composer, Reader, Segment, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"capture.blue\"\n"
    ">>> x = Composer([Segment(\"qpsk\", sps=8, "
    "num_samples=1024)]).compose()\n"
    ">>> w = Writer(p, file_type=\"blue\", sample_type=\"cf32\", fs=1e6)\n"
    ">>> _ = w.write(x)\n"
    ">>> w.close()\n"
    ">>> r = Reader(p)\n"
    ">>> r.fs, r.fs_source            # the rate it converts through\n"
    "(1000000.0, 'xdelta')\n"
    ">>> r.seek_time(250e-6)             # 250 us at 1 MHz is sample 250\n"
    ">>> r.position\n"
    "250\n"
    ">>> np.array_equal(r.read(774), x[250:])\n"
    "True\n"
    ">>> r.close()\n"
    ">>> raw = pathlib.Path(tmp.name) / \"capture.raw\"\n"
    ">>> w = Writer(raw, 0.0, file_type=\"raw\", sample_type=\"cf32\",\n"
    "...            sidecar=False)   # no sidecar: nothing records a rate\n"
    ">>> _ = w.write(x)\n"
    ">>> w.close()\n"
    ">>> h = Reader(raw, sample_type=\"cf32\")\n"
    ">>> h.fs, h.fs_source            # headerless: no rate declared\n"
    "(0.0, 'none')\n"
    ">>> try:                            # so a time cannot mean anything\n"
    "...     h.seek_time(250e-6)\n"
    "... except ValueError:\n"
    "...     print(\"refused\")\n"
    "refused\n"
    ">>> h.seek(250)                  # ...the sample index still does\n"
    ">>> h.position\n"
    "250\n"
    ">>> h.close()\n"
    ">>> tmp.cleanup()\n" },
  { "stream", (PyCFunction)(void *)ReaderObj_stream,
    METH_VARARGS | METH_KEYWORDS,
    "stream(block=65536, follow=False) -> iterator.\n"
    "\n"
    "Read the capture in chunks, one after another, for a file of any "
    "length.\n"
    "\n"
    "It goes on where the last read stopped, and shares that position with\n"
    "`read()`; `reset()` goes back to the start. Every chunk has `block`\n"
    "samples, except the last, which holds what is left. Leaving the loop "
    "early\n"
    "needs nothing, and the next `stream()` goes on from there.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "block : int\n"
    "    Samples in a chunk, 65,536 by default. Below 1 is refused.\n"
    "follow : bool\n"
    "    For a file that is still being written: wait for more at its end. A\n"
    "    chunk is then what has arrived, at most `block` samples. The loop "
    "ends\n"
    "    when the writer closes a BLUE file, or as `follow_timeout_ms` says;\n"
    "    `ending` tells which.\n"
    "\n"
    "Yields\n"
    "------\n"
    "NDArray[np.complex64]\n"
    "    The next chunk, yours to keep.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import os, tempfile\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Reader, Writer\n"
    ">>> path = os.path.join(tempfile.mkdtemp(), \"x.cf32\")\n"
    ">>> with Writer(path, 1e6) as w:\n"
    "...     _ = w.write(np.zeros(100_000, np.complex64))\n"
    ">>> with Reader(path) as r:\n"
    "...     [len(x) for x in r.stream()]\n"
    "[65536, 34464]\n" },
  { "close", (PyCFunction)ReaderObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "destroy", (PyCFunction)ReaderObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)ReaderObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Reader be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Reader\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)ReaderObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Reader.\n"
    "\n"
    "Equivalent to calling `close()`. Returns ``None``, so an exception\n"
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

static PyTypeObject ReaderObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.Reader",
  .tp_basicsize                           = sizeof (ReaderObject),
  .tp_dealloc                             = (destructor)ReaderObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Open a capture, auto-detecting its file type from its content.\n"
    "\n"
    "This is the constructor the Python `Reader` calls: it opens exactly as\n"
    "::dp_wfm_reader_create does, with dp_interrupt_poll() as the stop "
    "predicate\n"
    "(::dp_wfm_reader_set_stop_fn), so Ctrl-C ends a following read and "
    "every\n"
    "wait for a pipe. Without a predicate a follow read has no escape at "
    "all,\n"
    "because the wait defaults to \"forever\" on purpose. A C consumer that "
    "wants\n"
    "a different predicate, or none, keeps ::dp_wfm_reader_create. The link "
    "cost\n"
    "is nil: this object already links `dp_interrupt_guard_core`, and only a\n"
    "caller of this function pulls `dp_interrupted` out of an archive.\n"
    "\n"
    "Detection order, first match wins: the BLUE magic at byte 0; a first "
    "line\n"
    "that scans as `I,Q`; otherwise headerless raw. Two suffixes are decided "
    "by\n"
    "name instead, because neither has content that identifies it — `.det`, "
    "a\n"
    "detached payload described by its header sibling, and `.sigmf-data`, "
    "half\n"
    "of a pair whose other half carries the datatype.\n"
    "\n"
    "Nothing is refused for looking unfamiliar: an unrecognised file opens "
    "as\n"
    "raw at the caller's sample_type, because a truncated or partial "
    "recording\n"
    "is a real thing and a reader that rejects it is useless. What you get\n"
    "instead of a refusal is ::dp_wfm_reader_get_trailing_bytes.\n"
    "\n"
    "**A pipe.** `-` is standard input, and the path of a named pipe or\n"
    "`/dev/stdin` works as well (a file called `-` is `./-`). Raw, CSV and "
    "BLUE\n"
    "are told apart as in a file; the open waits for the first 512 bytes, or "
    "the\n"
    "end. ::dp_wfm_reader_read then waits for every sample it was asked for "
    "or\n"
    "the end, and ::dp_wfm_reader_read_follow gives what has arrived. A BLUE\n"
    "stream whose header gives no size is read to the end of the pipe. What\n"
    "needs to go back or to know the length is refused: seeking, a reset "
    "once\n"
    "samples have been read, and the sample count, which is known from a\n"
    "finished BLUE file's header or once the end has been read. Two files "
    "can't\n"
    "come through one pipe, so a detached BLUE header is refused, and no "
    "sidecar\n"
    "is looked for. BLUE keywords that stand behind the samples are not "
    "read,\n"
    "not at the end either. Opening from Python holds the interpreter: a "
    "sender\n"
    "that is a thread of the same program has to have written its first 512\n"
    "bytes before, or closed; to have been started is not enough. One reader "
    "is\n"
    "for one thread at a time.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str | os.PathLike\n"
    "    file to read -- a `str` or any `os.PathLike` from Python. For a\n"
    "    DETACHED BLUE capture this is normally the HEADER file -- "
    "`<base>.tmp`\n"
    "    or `<base>.prm` per BLUE 3.1.1.4 (this library's own writer emits\n"
    "    `<base>.hdr`) -- whose HCB `detached` field points at the "
    "collocated\n"
    "    `<base>.det` payload; the extension does not decide, `detached` "
    "does.\n"
    "    Passing the `<base>.det` directly also works (its header sibling is\n"
    "    resolved). A SigMF `.sigmf-data` file resolves its `.sigmf-meta`\n"
    "    sidecar the same way.\n"
    "sample_type : Literal[\"auto\", \"cf32\", \"cf64\", \"ci32\", \"ci16\", "
    "\"ci8\", \"f32\", \"f64\", \"i32\", \"i16\", \"i8\"], default \"auto\"\n"
    "    The wire sample type, used only as a HINT for the headerless file "
    "types\n"
    "    (raw, CSV); BLUE and SigMF carry their own and ignore it. A real "
    "type\n"
    "    is the only way to say that a headerless file carries one component "
    "per\n"
    "    sample rather than interleaved I/Q. `auto`, the default, names no "
    "type:\n"
    "    a headerless capture takes its type, byte order and rate from the\n"
    "    `<path>.sigmf-meta` sidecar the writer of this library leaves "
    "beside\n"
    "    it, falling back to cf32/le when there is none. A named type still "
    "wins\n"
    "    over the sidecar, so a stale one can be overridden. A wrong hint "
    "does\n"
    "    not fail, and `trailing_bytes` is NOT the way to notice it.\n"
    "    One of ``\"auto\"``, ``\"cf32\"``, ``\"cf64\"``, ``\"ci32\"``, "
    "``\"ci16\"``,\n"
    "    ``\"ci8\"``, ``\"f32\"``, ``\"f64\"``, ``\"i32\"``, ``\"i16\"``, "
    "``\"i8\"``.\n"
    "\n"
    "    - ``\"cf32\"`` — interleaved float32 I/Q.\n"
    "    - ``\"cf64\"`` — interleaved float64 I/Q.\n"
    "    - ``\"ci32\"`` — interleaved int32 I/Q.\n"
    "    - ``\"ci16\"`` — interleaved int16 I/Q.\n"
    "    - ``\"ci8\"`` — interleaved int8 I/Q.\n"
    "    - ``\"f32\"`` — real float32.\n"
    "    - ``\"f64\"`` — real float64.\n"
    "    - ``\"i32\"`` — real int32.\n"
    "    - ``\"i16\"`` — real int16.\n"
    "    - ``\"i8\"`` — real int8.\n"
    "endian : Literal[\"le\", \"be\"], default \"le\"\n"
    "    Byte order, likewise a hint that only headerless raw uses.\n"
    "    One of ``\"le\"``, ``\"be\"``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is the reason the\n"
    "    constructor gives, or ``cannot open capture: no such file, "
    "unrecognised\n"
    "    file type, or an unsupported BLUE format mode (only S and C are\n"
    "    supported)`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> from doppler.wfm import Composer, Reader, Segment, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"capture.blue\"\n"
    ">>> x = Composer([Segment(\"qpsk\", sps=8, "
    "num_samples=1024)]).compose()\n"
    ">>> w = Writer(p, file_type=\"blue\", sample_type=\"ci16\", fs=2.4e6)\n"
    ">>> w.add_keyword(\"NAME\", \"A\", \"demo\")   # tag the header\n"
    ">>> _ = w.write(x)\n"
    ">>> w.close()\n"
    ">>> r = Reader(p)                         # file type auto-detected\n"
    ">>> r.file_type, r.sample_type, r.fs\n"
    "('blue', 'ci16', 2400000.0)\n"
    ">>> r.keywords[\"NAME\"]                    # keyword round-trips\n"
    "'demo'\n"
    ">>> total = 0\n"
    ">>> while len(block := r.read(256)):      # read returns 0 at EOF\n"
    "...     total += len(block)\n"
    ">>> total == r.num_samples == 1024\n"
    "True\n"
    ">>> r.close()\n"
    ">>> tmp.cleanup()\n",
  .tp_methods = ReaderObj_methods,
  .tp_getset  = Reader_getset,
  .tp_iter    = (getiterfunc)ReaderObj_getiter,
  .tp_new     = ReaderObj_new,
  .tp_init    = (initproc)ReaderObj_init,
};
