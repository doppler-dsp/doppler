/* jm:generated wfm_writer_ext_wfm_writer.c */
/*
 * wfm_writer_ext_wfm_writer.c — Writer type for the wfm_writer module.
 *
 * Included by wfm_writer_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_writer_ext_wfm_writer_extra.c.
 * Do NOT compile this file directly — only wfm_writer_ext.c is compiled.
 */
/* ======================================================== */
/* WriterObject — wraps dp_wfm_writer_state_t *       */
/* ======================================================== */

#include "doppler/wfm_writer/wfm_writer_core.h"

typedef struct
{
  PyObject_HEAD dp_wfm_writer_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_jm_retain_annotate_scene; /* keeps scene's owner alive */
  PyObject     *_jm_filename;              /* gh-3208: e.filename */
} WriterObject;

static void
WriterObj_dealloc (WriterObject *self)
{
  if (self->handle)
    {
      /* gh-541: tp_dealloc has no exception context — there
         is no caller to raise to, and an in-flight exception
         must not be clobbered. Discarding the status is the
         only correct choice here; the explicit teardown and
         __exit__ paths do report it. */
      (void)dp_wfm_writer_destroy (self->handle);
    }
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_annotate_scene);
  Py_XDECREF (self->_jm_filename);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
WriterObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  WriterObject *self = (WriterObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
WriterObj_init (WriterObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "path",  "fs",       "file_type", "sample_type", "endian", "fc",
          "total", "headroom", "t0",        "sidecar",     NULL };
  PyObject          *path            = NULL; /* fspath -> bytes */
  double             fs              = 0.0;
  const char        *file_type_str   = "raw";
  const char        *sample_type_str = "cf32";
  const char        *endian_str      = "le";
  double             fc              = 0.0;
  PyObject          *total_obj       = NULL;
  unsigned long long total_raw       = 0;
  double             headroom        = 0.0;
  double             t0              = 0.0;
  int                sidecar_raw     = true;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "O&d|sssdOddp", kwlist, PyUnicode_FSConverter, &path,
          &fs, &file_type_str, &sample_type_str, &endian_str, &fc, &total_obj,
          &headroom, &t0, &sidecar_raw))
    {
      Py_XDECREF (path);
      return -1;
    }
  int file_type = 0;
  if (strcmp (file_type_str, "raw") == 0)
    file_type = 0;
  else if (strcmp (file_type_str, "csv") == 0)
    file_type = 1;
  else if (strcmp (file_type_str, "blue") == 0)
    file_type = 2;
  else if (strcmp (file_type_str, "sigmf") == 0)
    file_type = 3;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "file_type must be one of \"raw\", \"csv\", \"blue\", "
                    "\"sigmf\", got '%s'",
                    file_type_str);
      Py_XDECREF (path);
      return -1;
    }
  int sample_type = 0;
  if (strcmp (sample_type_str, "cf32") == 0)
    sample_type = 0;
  else if (strcmp (sample_type_str, "cf64") == 0)
    sample_type = 1;
  else if (strcmp (sample_type_str, "ci32") == 0)
    sample_type = 2;
  else if (strcmp (sample_type_str, "ci16") == 0)
    sample_type = 3;
  else if (strcmp (sample_type_str, "ci8") == 0)
    sample_type = 4;
  else if (strcmp (sample_type_str, "f32") == 0)
    sample_type = 5;
  else if (strcmp (sample_type_str, "f64") == 0)
    sample_type = 6;
  else if (strcmp (sample_type_str, "i32") == 0)
    sample_type = 7;
  else if (strcmp (sample_type_str, "i16") == 0)
    sample_type = 8;
  else if (strcmp (sample_type_str, "i8") == 0)
    sample_type = 9;
  else
    {
      PyErr_Format (
          PyExc_ValueError,
          "sample_type must be one of \"cf32\", \"cf64\", \"ci32\", \"ci16\", "
          "\"ci8\", \"f32\", \"f64\", \"i32\", \"i16\", \"i8\", got '%s'",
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
  if (total_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (total_obj);
      if (_ix == NULL)
        {
          Py_XDECREF (path);
          return -1;
        }
      total_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((total_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || total_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "total: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          Py_XDECREF (path);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t total   = (size_t)total_raw;
  bool   sidecar = (int)sidecar_raw;
  Py_XSETREF (self->_jm_filename,
              PyUnicode_DecodeFSDefaultAndSize (PyBytes_AS_STRING (path),
                                                PyBytes_GET_SIZE (path)));
  if (!self->_jm_filename)
    PyErr_Clear ();
  int _jm_errno = 0;
  errno         = 0;
  self->handle = dp_wfm_writer_create (PyBytes_AS_STRING (path), fs, file_type,
                                       sample_type, endian, fc, total,
                                       headroom, t0, sidecar);
  _jm_errno    = errno;
  Py_XDECREF (path);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      if (_jm_errno)
        {
          jm_oserror (_jm_errno,
                      PyUnicode_FromString (
                          "cannot open the capture for writing: check the "
                          "path, the directory, and permissions -- and note "
                          "that file_type=\"sigmf\" requires a path ending "
                          "in .sigmf-data, since a SigMF capture is a "
                          "<base>.sigmf-data + <base>.sigmf-meta pair found "
                          "by name"),
                      self->_jm_filename);
          return -1;
        }
      PyErr_SetString (PyExc_OSError,
                       "cannot open the capture for writing: check the path, "
                       "the directory, and permissions -- and note that "
                       "file_type=\"sigmf\" requires a path ending in "
                       ".sigmf-data, since a SigMF capture is a "
                       "<base>.sigmf-data + <base>.sigmf-meta pair found by "
                       "name");
      return -1;
    }
  return 0;
}

static PyObject *
WriterObj_write (WriterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  static char *_kwlist[] = { "x", NULL };
  PyObject    *x_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &x_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  if (!self->handle)
    {
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t y;
  int    _jm_errno;
  void  *_jm_h = self->handle;
  if (self->_jm_inflight.n > 0)
    {
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError,
                       "Writer is in use by another thread; "
                       "use one instance per thread");
      return NULL;
    }
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    errno     = 0;
    y         = dp_wfm_writer_write (_jm_h, x, x_len);
    _jm_errno = errno;
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  Py_DECREF (x_arr);
  if (y < x_len)
    {
      if (PyErr_Occurred ())
        return NULL;
      const char *_why = dp_wfm_writer_error (_jm_h);
      if (_jm_errno)
        {
          jm_oserror (_jm_errno,
                      _why ? PyUnicode_FromFormat ("%s", _why)
                           : PyUnicode_FromFormat ("%s: took %zu of %zu",
                                                   "write failed", y, x_len),
                      self->_jm_filename);
          return NULL;
        }
      if (_why)
        PyErr_SetString (PyExc_OSError, _why);
      else
        PyErr_Format (PyExc_OSError, "%s: took %zu of %zu", "write failed", y,
                      x_len);
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
WriterObj_flush (WriterObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  int _jm_errno;
  errno     = 0;
  int _rc   = dp_wfm_writer_flush (self->handle);
  _jm_errno = errno;
  if (_rc != 0)
    {
      if (_jm_errno)
        {
          jm_oserror (_jm_errno, NULL, self->_jm_filename);
          return NULL;
        }
      PyErr_Format (PyExc_OSError, "%s (rc=%lld)", "flush failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
WriterObj_annotate (WriterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  static char *_kwlist[] = { "scene", NULL };
  PyObject    *scene_obj = Py_None;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &scene_obj))
    return NULL;
  const dp_wfm_compose_state_t *scene = NULL;
  if (scene_obj == Py_None || scene_obj == NULL)
    {
      PyErr_SetString (PyExc_TypeError,
                       "scene is required and cannot be None;"
                       " pass the doppler.wfm.composer capsule or an object"
                       " exposing it as ._capsule");
      return NULL;
    }
  PyObject *scene_cap = scene_obj;
  Py_INCREF (scene_cap);
  if (!PyCapsule_CheckExact (scene_cap))
    {
      Py_DECREF (scene_cap);
      scene_cap = PyObject_GetAttrString (scene_obj, "_capsule");
      if (!scene_cap)
        {
          if (!PyErr_ExceptionMatches (PyExc_AttributeError))
            return NULL;
          PyErr_Clear ();
          PyErr_Format (PyExc_TypeError,
                        "scene must be the doppler.wfm.composer capsule"
                        " or an object exposing it as ._capsule,"
                        " not %s",
                        Py_TYPE (scene_obj)->tp_name);
          return NULL;
        }
    }
  scene = (const dp_wfm_compose_state_t *)PyCapsule_GetPointer (
      scene_cap, "doppler.wfm.composer");
  Py_DECREF (scene_cap);
  if (!scene)
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  int _rc = dp_wfm_writer_annotate (self->handle, scene);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "annotate failed",
                    (long long)_rc);
      return NULL;
    }
  /* retain: the kernel keeps `scene`, so this object keeps its owner
     until the next call replaces it. */
  Py_INCREF (scene_obj);
  Py_XSETREF (self->_jm_retain_annotate_scene, scene_obj);
  Py_RETURN_NONE;
}

static PyObject *
WriterObj_track_clipping (WriterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  static char *_kwlist[] = { "on", NULL };
  int          on        = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|i", _kwlist, &on))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  dp_wfm_writer_track_clipping (self->handle, on);
  Py_RETURN_NONE;
}

static PyObject *
WriterObj_add_keyword (WriterObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  static char *_kwlist[] = { "tag", "type", "value", NULL };
  const char  *tag       = NULL;
  int          _type_i   = 0;
  PyObject    *value     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sCO", _kwlist, &tag, &_type_i,
                                    &value))
    return NULL;
  char _type = (char)_type_i;

  size_t _esz      = 0;
  int    _is_float = 0, _is_bytes = 0;
  switch (_type)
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
      PyErr_Format (PyExc_ValueError, "unsupported code '%c'", _type);
      return NULL;
    }

  if (_is_bytes)
    {
      if (!PyUnicode_Check (value))
        {
          PyErr_SetString (PyExc_TypeError, "value must be a str");
          return NULL;
        }
      Py_ssize_t  _n = 0;
      const char *_s = PyUnicode_AsUTF8AndSize (value, &_n);
      if (!_s)
        return NULL;
      if (!self->handle)
        {
          PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
          return NULL;
        }
      int _rc = dp_wfm_writer_add_keyword (self->handle, tag, _type, _s,
                                           (size_t)_n);
      if (_rc != 0)
        {
          PyErr_SetString (PyExc_ValueError, "add_keyword failed");
          return NULL;
        }
      Py_RETURN_NONE;
    }

  PyObject *_seq   = NULL;
  size_t    _count = 1;
  if (PySequence_Check (value) && !PyUnicode_Check (value))
    {
      _seq = PySequence_Fast (value, "value must be a number or a sequence");
      if (!_seq)
        return NULL;
      _count = (size_t)PySequence_Fast_GET_SIZE (_seq);
    }
  if (_count == 0)
    {
      PyErr_SetString (PyExc_ValueError, "value sequence is empty");
      Py_XDECREF (_seq);
      return NULL;
    }
  uint8_t *_buf = (uint8_t *)malloc (_count * _esz);
  if (!_buf)
    {
      PyErr_NoMemory ();
      Py_XDECREF (_seq);
      return NULL;
    }
  for (size_t _i = 0; _i < _count; _i++)
    {
      PyObject *_item = _seq ? PySequence_Fast_GET_ITEM (_seq, _i) : value;
      uint8_t  *_p    = _buf + _i * _esz;
      if (_is_float)
        {
          double _d = PyFloat_AsDouble (_item);
          if (_d == -1.0 && PyErr_Occurred ())
            goto _err;
          switch (_type)
            {
            case 'F':
              {
                float _v = (float)_d;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            case 'D':
              {
                double _v = (double)_d;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            default:
              break;
            }
        }
      else
        {
          long long _ll = PyLong_AsLongLong (_item);
          if (_ll == -1 && PyErr_Occurred ())
            goto _err;
          switch (_type)
            {
            case 'B':
              {
                int8_t _v = (int8_t)_ll;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            case 'I':
              {
                int16_t _v = (int16_t)_ll;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            case 'L':
              {
                int32_t _v = (int32_t)_ll;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            case 'T':
              {
                int32_t _v = (int32_t)_ll;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            case 'X':
              {
                int64_t _v = (int64_t)_ll;
                memcpy (_p, &_v, sizeof _v);
                break;
              }
            default:
              break;
            }
        }
      continue;
    _err:
      free (_buf);
      Py_XDECREF (_seq);
      return NULL;
    }
  if (!self->handle)
    {
      free (_buf);
      Py_XDECREF (_seq);
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  int _rc = dp_wfm_writer_add_keyword (self->handle, tag, _type, _buf, _count);
  free (_buf);
  Py_XDECREF (_seq);
  if (_rc != 0)
    {
      PyErr_SetString (PyExc_ValueError, "add_keyword failed");
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
Writer_getprop_clip_fraction (WriterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_wfm_writer_get_clip_fraction (self->handle));
}
static PyObject *
Writer_getprop_peak_dbfs (WriterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_wfm_writer_get_peak_dbfs (self->handle));
}
static PyObject *
Writer_getprop_clipped (WriterObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Writer is closed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_wfm_writer_get_clipped (self->handle)));
}

static PyGetSetDef Writer_getset[] = {
  { "clip_fraction", (getter)Writer_getprop_clip_fraction, NULL,
    "Fraction (0..1) of I/Q components that saturated. Always 0.0 unless "
    "`track_clipping()` was enabled: only components quantised while it is on "
    "count, in the clips and the denominator alike (one per sample for a real "
    "type, two for a complex one), so enabling it mid-stream measures what "
    "follows -- the counter is the one extra per-sample compare, so it is "
    "opt-in. `peak_dbfs` is always tracked and is enough to tell you clipping "
    "happened; this tells you how much.\n",
    NULL },
  { "peak_dbfs", (getter)Writer_getprop_peak_dbfs, NULL,
    "Largest per-axis magnitude written so far, in dBFS (full scale = 0 dBFS, "
    "so a value above 0 means an integer capture clipped). Always tracked. It "
    "is also the remedy: back off by `ceil(peak_dbfs)` dB of `headroom` and "
    "the capture fits. Float wire types never clip but still report a peak. "
    "`-inf` before anything is written.\n",
    NULL },
  { "clipped", (getter)Writer_getprop_clipped, NULL,
    "True if an integer capture saturated -- `peak_dbfs > 0` and the wire "
    "type is one of `ci32`/`ci16`/`ci8`. Always False for `cf32`/`cf64`, "
    "which cannot clip: a float sample above full scale is merely loud.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
WriterObj_destroy (WriterObject *self, PyObject *Py_UNUSED (ignored))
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
      int _jm_errno;
      errno     = 0;
      int rc    = dp_wfm_writer_destroy (_jm_st);
      _jm_errno = errno;
      /* gh-541: the handle is already clear, so a second
         call is a no-op rather than a double free. */
      if (rc != 0)
        {
          if (_jm_errno)
            {
              jm_oserror (_jm_errno,
                          PyUnicode_FromString ("the capture is not complete"),
                          self->_jm_filename);
              return NULL;
            }
          PyErr_SetString (PyExc_OSError, "the capture is not complete");
          return NULL;
        }
    }
  Py_RETURN_NONE;
}

static PyObject *
WriterObj_enter (WriterObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
WriterObj_exit (WriterObject *self, PyObject *args)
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
      int _jm_errno;
      errno     = 0;
      int rc    = dp_wfm_writer_destroy (_jm_st);
      _jm_errno = errno;
      /* gh-541: the handle is already clear, so a second
         call is a no-op rather than a double free. */
      if (rc != 0)
        {
          if (_jm_errno)
            {
              jm_oserror (_jm_errno,
                          PyUnicode_FromString ("the capture is not complete"),
                          self->_jm_filename);
              goto _jm_close_failed;
            }
          PyErr_SetString (PyExc_OSError, "the capture is not complete");
          goto _jm_close_failed;
        }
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

static PyMethodDef WriterObj_methods[] = {

  { "write", (PyCFunction)(void *)WriterObj_write,
    METH_VARARGS | METH_KEYWORDS,
    "write(x) -> int\n"
    "\n"
    "Convert and write a block of samples.\n"
    "\n"
    "Takes `complex64` at unit scale and emits it in the writer's wire type.\n"
    "Call as many times as you like; the capture is the concatenation.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Samples at unit full scale (±1.0 per axis), times the gain set by\n"
    "    dp_wfm_writer_set_gain() / `headroom`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the number of samples the call took: x_len on success. Python\n"
    "    raises `OSError` when a write failed (a full disk, a quota), with\n"
    "    the system's reason, the file's name and how many samples the file\n"
    "    holds; that can be less than the calls took, by what was still in a\n"
    "    buffer. In C a failed write returns fewer, so the caller has to\n"
    "    check it: `errno` says why, dp_wfm_writer_error() what there is of\n"
    "    the capture. The failure is final: no later call takes a sample.\n"
    "\n"
    "Raises\n"
    "------\n"
    "OSError\n"
    "    If the C call takes fewer elements than `x` holds. The exception\n"
    "    message is the reason the C call gives, or ``write failed: took N\n"
    "    of M`` when it gives none. When the C call set ``errno``, the\n"
    "    exception carries it and the file's name, its text ends with the\n"
    "    system's reason, and its class is the ``OSError`` subclass for that\n"
    "    number (gh-3208).\n"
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
    "...     w.write(x)\n"
    "1024\n"
    ">>> r = Reader(p)\n"
    ">>> r.fs, r.fc, r.num_samples\n"
    "(2400000.0, 1200000000.0, 1024)\n"
    ">>> r.close()\n"
    ">>> tmp.cleanup()   # directory and contents removed\n" },
  { "flush", (PyCFunction)WriterObj_flush, METH_NOARGS,
    "flush() -> None\n"
    "\n"
    "Make every sample written so far durable and observable to a concurrent "
    "reader, without ending the capture. Leaves the file on a sample "
    "boundary, which is what lets a follower read it without meeting a "
    "partial sample. Raises OSError if this or any earlier write failed; a "
    "capture is not finished until close().\n"
    "\n"
    "Leaves the file on a sample boundary -- write() emits whole samples, so\n"
    "a flush BETWEEN write calls is what lets a follower read the capture\n"
    "without meeting a partial one. Raises `OSError` if this or any earlier\n"
    "write failed; a capture is not complete until close().\n"
    "\n"
    "Raises\n"
    "------\n"
    "OSError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``flush failed``, with the return code appended (gh-869). When the\n"
    "    C call set ``errno``, the exception carries it and the file's name,\n"
    "    its text ends with the system's reason, and its class is the\n"
    "    ``OSError`` subclass for that number (gh-3208).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Reader, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"live.blue\"\n"
    ">>> w = Writer(p, file_type=\"blue\", sample_type=\"ci16\", fs=2.4e6)\n"
    ">>> _ = w.write(np.zeros(16, dtype=np.complex64))\n"
    ">>> w.flush()                    # the samples are on disk now\n"
    ">>> Reader(p).read_follow(16).size\n"
    "16\n"
    ">>> w.close()\n"
    ">>> tmp.cleanup()\n" },
  { "annotate", (PyCFunction)(void *)WriterObj_annotate,
    METH_VARARGS | METH_KEYWORDS,
    "annotate(scene) -> None\n"
    "\n"
    "Annotate the capture with a scene's sources: the SigMF sidecar close() "
    "writes gets one annotation per source per instance, from the same "
    "builder Composer.to_sigmf() and wfmgen use, with this writer's own "
    "sample_type, fs, fc and t0, so every field has one source. Pass the "
    "Composer whose samples this capture holds, and write its samples from "
    "the capture's first sample. The scene is kept alive and read at close, "
    "so a data source's annotation is final. A second call replaces the "
    "scene. Raises ValueError where the rows would be dropped: a BLUE writer "
    "(its header has no annotations) or a raw/CSV writer opened with "
    "sidecar=False.\n"
    "\n"
    "The rows come from the same builder `wfmgen` and `Composer.to_sigmf()`\n"
    "use (dp_wfm_sigmf_meta_json()), with this writer's own sample type,\n"
    "rate, centre frequency and start, so the sidecar has one source for\n"
    "every field: a frequency edge is `fc + freq +- bandwidth/2` with THIS\n"
    "writer's `fc`. The scene is read at close, not here, because a data\n"
    "source's annotation is final only once it has been rendered. Its sample\n"
    "offsets index the scene's own samples, so write the scene's samples\n"
    "from the capture's first sample. A second call replaces the scene\n"
    "(doppler#2564).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "scene : object\n"
    "    the composer whose samples this capture holds. It is read at close,\n"
    "    so it must still be alive then: a C caller keeps it alive itself;\n"
    "    the Python binding keeps a reference for you.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``annotate failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> import numpy as np\n"
    "    >>> from doppler.wfm import Writer\n"
    "    >>> obj = Writer(path=..., fs=0.0)\n"
    "    >>> obj.annotate(0)\n" },
  { "track_clipping", (PyCFunction)(void *)WriterObj_track_clipping,
    METH_VARARGS | METH_KEYWORDS,
    "track_clipping(on) -> None\n"
    "\n"
    "Enable the per-component clip *counter* (off by default; peak is\n"
    "always on). Only writes made after enabling are counted.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "on : int, default 1\n"
    "    Non-zero to count clipped components, 0 to stop.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> import numpy as np\n"
    "    >>> from doppler.wfm import Writer\n"
    "    >>> obj = Writer(path=..., fs=0.0)\n"
    "    >>> obj.track_clipping(0)\n" },
  { "add_keyword", (PyCFunction)(void *)WriterObj_add_keyword,
    METH_VARARGS | METH_KEYWORDS,
    "Attach a BLUE extended-header keyword (BLUE captures only). `type` is a "
    "single character (B/I/L/X int, F/D float, A string, T deprecated int); "
    "`value` is a str for A, a single int/float, or a sequence of them. "
    "Keywords are buffered and written at close(). The read side is "
    "Reader.keywords.\n" },
  { "close", (PyCFunction)WriterObj_destroy, METH_NOARGS,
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
    "OSError\n"
    "    If the C destructor reports failure. Raised from an explicit call\n"
    "    and from ``__exit__`` alike, so a failing teardown propagates out\n"
    "    of a ``with`` block (gh-541). When the C call set ``errno``, the\n"
    "    exception carries it and the file's name, its text ends with the\n"
    "    system's reason, and its class is the ``OSError`` subclass for that\n"
    "    number (gh-3208).\n" },
  { "destroy", (PyCFunction)WriterObj_destroy, METH_NOARGS,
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
    "OSError\n"
    "    If the C destructor reports failure. Raised from an explicit call\n"
    "    and from ``__exit__`` alike, so a failing teardown propagates out\n"
    "    of a ``with`` block (gh-541). When the C call set ``errno``, the\n"
    "    exception carries it and the file's name, its text ends with the\n"
    "    system's reason, and its class is the ``OSError`` subclass for that\n"
    "    number (gh-3208).\n" },
  { "__enter__", (PyCFunction)WriterObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Writer be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Writer\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)WriterObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Writer.\n"
    "\n"
    "Equivalent to calling `close()`. Returns ``None``, so an exception\n"
    "raised inside the `with` body propagates normally; this never\n"
    "suppresses one.\n"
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
    "OSError\n"
    "    If the C destructor reports failure. Raised from an explicit call\n"
    "    and from ``__exit__`` alike, so a failing teardown propagates out\n"
    "    of a ``with`` block (gh-541). When the C call set ``errno``, the\n"
    "    exception carries it and the file's name, its text ends with the\n"
    "    system's reason, and its class is the ``OSError`` subclass for that\n"
    "    number (gh-3208).\n" },
  { NULL, NULL, 0, NULL }
};

static PyTypeObject WriterObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.Writer",
  .tp_basicsize                           = sizeof (WriterObject),
  .tp_dealloc                             = (destructor)WriterObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Open a capture for writing.\n"
    "\n"
    "Streams `complex64` blocks to disk in the chosen file type, wire sample\n"
    "type and byte order, quantising to full scale (±1.0) for the integer "
    "types.\n"
    "Finish with close(): a BLUE capture's `data_size` and extended header "
    "are\n"
    "only written there, so a capture that is never closed is incomplete.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str | os.PathLike\n"
    "    where to write -- a `str` or any `os.PathLike` from Python. For\n"
    "    `file_type=\"sigmf\"` this MUST end in `.sigmf-data`: a SigMF "
    "capture is\n"
    "    a `<base>.sigmf-data` + `<base>.sigmf-meta` pair found by name, and\n"
    "    close() writes the sidecar beside it.\n"
    "fs : float\n"
    "    sample rate (Hz), and REQUIRED -- there is no default. BLUE stores "
    "it\n"
    "    as `xdelta = 1/fs`, SigMF and the raw/CSV `sidecar` as\n"
    "    `core:sample_rate`. Pass 0.0 to say the rate is not known: that "
    "writes\n"
    "    `xdelta = 0` and omits `core:sample_rate`, where a defaulted value\n"
    "    would have written a rate nobody supplied into a file that outlives "
    "the\n"
    "    process.\n"
    "file_type : Literal[\"raw\", \"csv\", \"blue\", \"sigmf\"], default "
    "\"raw\"\n"
    "    The container: `raw` is headerless interleaved I/Q, `csv` one `I,Q`\n"
    "    line per sample, `blue` the self-describing X-Midas/REDHAWK "
    "type-1000\n"
    "    file, `sigmf` a SigMF recording. BLUE and SigMF record "
    "`fs`/`fc`/`t0`\n"
    "    in the capture itself; raw and CSV have nowhere to put them and "
    "keep\n"
    "    them in the `sidecar` instead.\n"
    "    One of ``\"raw\"``, ``\"csv\"``, ``\"blue\"``, ``\"sigmf\"``.\n"
    "sample_type : Literal[\"cf32\", \"cf64\", \"ci32\", \"ci16\", \"ci8\", "
    "\"f32\", \"f64\", \"i32\", \"i16\", \"i8\"], default \"cf32\"\n"
    "    The wire type. The integer types quantise +/-1.0 to full scale and "
    "can\n"
    "    clip: see track_clipping() and peak_dbfs.\n"
    "    One of ``\"cf32\"``, ``\"cf64\"``, ``\"ci32\"``, ``\"ci16\"``, "
    "``\"ci8\"``,\n"
    "    ``\"f32\"``, ``\"f64\"``, ``\"i32\"``, ``\"i16\"``, ``\"i8\"``.\n"
    "endian : Literal[\"le\", \"be\"], default \"le\"\n"
    "    Byte order of the samples on disk; CSV is text and ignores it.\n"
    "    One of ``\"le\"``, ``\"be\"``.\n"
    "fc : float, default 0.0\n"
    "    centre frequency (Hz). BLUE records it as a `FREQ` keyword, SigMF "
    "as\n"
    "    `captures[0][\"core:frequency\"]`, raw and CSV in the `sidecar`. "
    "0.0\n"
    "    writes nothing, in every one of them -- absent is how this library "
    "says\n"
    "    \"not stated\", which is what `Reader.fc_source` reports back.\n"
    "total : int, default 0\n"
    "    expected sample count, for the BLUE header; close() patches the "
    "real\n"
    "    count, so 0 is fine when unknown.\n"
    "headroom : float, default 0.0\n"
    "    dB of output backoff (gain = 10^(-H/20)) applied before "
    "quantisation. A\n"
    "    single scale, so it does not change any power ratio -- only the\n"
    "    absolute level. 0 is a bit-exact no-op.\n"
    "t0 : float, default 0.0\n"
    "    capture start, seconds since the UNIX epoch. Optional where `fs` is\n"
    "    required, because a capture with no wall-clock anchor is still "
    "readable\n"
    "    and one with no rate is not. BLUE stores it as a J1950 timecode, "
    "SigMF\n"
    "    as `captures[0][\"core:datetime\"]`, raw and CSV in the `sidecar`. "
    "0.0\n"
    "    means unset and stays unset -- it is never written as 1970. "
    "`Reader.t0`\n"
    "    / `Reader.t0_source` read it back.\n"
    "sidecar : bool, default True\n"
    "    write a `<path>.sigmf-meta` JSON beside a `\"raw\"` or `\"csv\"` "
    "capture,\n"
    "    recording the `fs`, `fc` and `t0` those containers have nowhere to\n"
    "    keep. On by default: the caller already supplied the values at\n"
    "    construction, and dropping them on the floor left a file nobody -- "
    "its\n"
    "    own author included -- could interpret. Only what was actually "
    "stated\n"
    "    is written; nothing is invented. It is SigMF-SHAPED, not a SigMF\n"
    "    capture: the spec pairs `.sigmf-data`, so the name is APPENDED "
    "rather\n"
    "    than swapped (`cap.raw` -> `cap.raw.sigmf-meta`), which keeps it "
    "1:1\n"
    "    with its data file and unable to collide with a real capture's\n"
    "    metadata. Ignored for `\"blue\"` (its header already carries all "
    "three)\n"
    "    and for `\"sigmf\"`, where the sidecar is half the capture and "
    "cannot be\n"
    "    turned off. Pass false when an extra file beside the capture would\n"
    "    break a downstream glob.\n"
    "\n"
    "Raises\n"
    "------\n"
    "OSError\n"
    "    If construction fails. The exception message is ``cannot open the\n"
    "    capture for writing: check the path, the directory, and permissions "
    "--\n"
    "    and note that file_type=\"sigmf\" requires a path ending in "
    ".sigmf-data,\n"
    "    since a SigMF capture is a <base>.sigmf-data + <base>.sigmf-meta "
    "pair\n"
    "    found by name``. When the C call set ``errno``, the exception "
    "carries\n"
    "    it and the file's name, its text ends with the system's reason, and "
    "its\n"
    "    class is the ``OSError`` subclass for that number (gh-3208).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import pathlib, tempfile\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Reader, Writer\n"
    ">>> tmp = tempfile.TemporaryDirectory()\n"
    ">>> p = pathlib.Path(tmp.name) / \"capture.blue\"\n"
    ">>> x = np.arange(1024, dtype=np.complex64) / 1024.0\n"
    ">>> with Writer(p, file_type=\"blue\", sample_type=\"cf32\",\n"
    "...             fs=2.4e6, fc=1.2e9) as w:\n"
    "...     w.write(x)                              # samples in\n"
    "...     w.add_keyword(\"COMMENT\", \"A\", \"demo\")   # tag the header\n"
    "1024\n"
    ">>> p.exists()\n"
    "True\n"
    ">>> with Reader(p) as r:                    # everything round-trips\n"
    "...     back = r.read(len(x))\n"
    "...     r.fs, r.fc, r.num_samples, r.keywords[\"COMMENT\"]\n"
    "(2400000.0, 1200000000.0, 1024, 'demo')\n"
    ">>> bool(np.array_equal(back, x))\n"
    "True\n"
    "\n"
    "A raw capture has nowhere to put `fs`/`fc`, so they go beside it:\n"
    "\n"
    ">>> q = pathlib.Path(tmp.name) / \"capture.raw\"\n"
    ">>> with Writer(q, fs=2.4e6, fc=1.2e9) as w:\n"
    "...     w.write(x)\n"
    "1024\n"
    ">>> (q.parent / \"capture.raw.sigmf-meta\").exists()\n"
    "True\n"
    ">>> tmp.cleanup()\n",
  .tp_methods = WriterObj_methods,
  .tp_getset  = Writer_getset,
  .tp_new     = WriterObj_new,
  .tp_init    = (initproc)WriterObj_init,
};
