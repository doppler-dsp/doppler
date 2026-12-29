/* jm:generated wfm_ext_frame_reader.c */
/*
 * wfm_ext_frame_reader.c — FrameReader type for the wfm module.
 *
 * Included by wfm_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_ext_frame_reader_extra.c.
 * Do NOT compile this file directly — only wfm_ext.c is compiled.
 */
/* ======================================================== */
/* FrameReaderObject — wraps dp_frame_reader_state_t *       */
/* ======================================================== */

#include "doppler/frame_reader/frame_reader_core.h"

typedef struct
{
  PyObject_HEAD dp_frame_reader_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_frame_owner;
} FrameReaderObject;

static void
FrameReaderObj_dealloc (FrameReaderObject *self)
{
  if (self->handle)
    dp_frame_reader_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_frame_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
FrameReaderObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  FrameReaderObject *self = (FrameReaderObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
FrameReaderObj_init (FrameReaderObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "frame", "max_errors", "target_errors", "conf", NULL };
  PyObject          *frame_obj         = NULL;
  int                max_errors        = -1;
  PyObject          *target_errors_obj = NULL;
  unsigned long long target_errors_raw = 200;
  double             conf              = 0.99;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|iOd", kwlist, &frame_obj,
                                    &max_errors, &target_errors_obj, &conf))
    return -1;
  const dp_wfm_frame_desc_t *frame = NULL;
  if (frame_obj == Py_None || frame_obj == NULL)
    {
      PyErr_SetString (PyExc_TypeError,
                       "frame is required and cannot be None;"
                       " pass the doppler.wfm.frame_desc capsule or an object"
                       " exposing it as ._capsule");
      return -1;
    }
  PyObject *frame_cap = frame_obj;
  Py_INCREF (frame_cap);
  if (!PyCapsule_CheckExact (frame_cap))
    {
      Py_DECREF (frame_cap);
      frame_cap = PyObject_GetAttrString (frame_obj, "_capsule");
      if (!frame_cap)
        {
          if (!PyErr_ExceptionMatches (PyExc_AttributeError))
            return -1;
          PyErr_Clear ();
          PyErr_Format (PyExc_TypeError,
                        "frame must be the doppler.wfm.frame_desc capsule"
                        " or an object exposing it as ._capsule,"
                        " not %s",
                        Py_TYPE (frame_obj)->tp_name);
          return -1;
        }
    }
  frame = (const dp_wfm_frame_desc_t *)PyCapsule_GetPointer (
      frame_cap, "doppler.wfm.frame_desc");
  Py_DECREF (frame_cap);
  if (!frame)
    return -1;
  Py_INCREF (frame_obj);
  Py_XSETREF (self->_frame_owner, frame_obj);
  if (target_errors_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (target_errors_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      target_errors_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((target_errors_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || target_errors_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "target_errors: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t      target_errors = (size_t)target_errors_raw;
  const char *_why          = NULL;
  self->handle
      = dp_frame_reader_create (frame, max_errors, target_errors, conf, &_why);
  if (!self->handle)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError,
                         "FrameReader: the description was refused");
      return -1;
    }
  return 0;
}

static PyObject *
FrameReaderObj_push (FrameReaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "bits", NULL };
  PyObject    *bits_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &bits_obj))
    return NULL;
  PyArrayObject *bits_arr
      = jm_array_arg_hint (bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "bits",
                           "a bit field takes bits (a uint8 array); build "
                           "them from text with field_bits()");
  if (!bits_arr)
    {
      return NULL;
    }
  const uint8_t *bits     = (const uint8_t *)PyArray_DATA (bits_arr);
  size_t         bits_len = (size_t)PyArray_SIZE (bits_arr);
  if (!self->handle)
    {
      Py_DECREF (bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t y;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    y = dp_frame_reader_push (_jm_h, bits, bits_len);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  Py_DECREF (bits_arr);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameReaderObj_end (FrameReaderObject *self, PyObject *Py_UNUSED (ignored))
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
  dp_frame_reader_end (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
FrameReaderObj_frames_max_out (FrameReaderObject *self,
                               PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_frame_reader_frames_max_out (self->handle));
}

static PyArray_Descr *FrameReaderObj_frames_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
FrameReaderObj_frames_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (FrameReaderObj_frames_dtype)
    {
      Py_INCREF (FrameReaderObj_frames_dtype);
      return FrameReaderObj_frames_dtype;
    }
  names = Py_BuildValue ("[ssssssssss]", "at", "n_bits", "data_bits",
                         "checked", "units", "ok", "corrected", "symbols",
                         "inverted", "passed");
  if (!names)
    goto done;
  formats = PyList_New (10);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 4, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 5, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 6, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 7, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 8, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  PyList_SET_ITEM (formats, 9, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  offsets = Py_BuildValue (
      "[nnnnnnnnnn]", (Py_ssize_t)offsetof (dp_frame_reader_row_t, at),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, n_bits),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, data_bits),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, checked),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, units),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, ok),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, corrected),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, symbols),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, inverted),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, passed));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_frame_reader_row_t));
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
      FrameReaderObj_frames_dtype = out;
      Py_INCREF (FrameReaderObj_frames_dtype);
    }
  return out;
}

static PyObject *
FrameReaderObj_frames (FrameReaderObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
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
        PyArray_Descr *_want = FrameReaderObj_frames_get_dtype ();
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax    = dp_frame_reader_frames_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t n_out = dp_frame_reader_frames (
          self->handle, (size_t)n,
          (dp_frame_reader_row_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "FrameReader.frames: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = FrameReaderObj_frames_get_dtype ();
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_frame_reader_frames_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "FrameReader.frames: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = FrameReaderObj_frames_get_dtype ();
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
  dp_frame_reader_row_t *_d0
      = (dp_frame_reader_row_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t n_out = dp_frame_reader_frames (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FrameReader.frames: wrote %zu elements into a buffer of %zu",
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
FrameReaderObj_frame_data_max_out (FrameReaderObject *self,
                                   PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_frame_reader_frame_data_max_out (self->handle));
}

static PyObject *
FrameReaderObj_frame_data (FrameReaderObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "i", "out", NULL };
  PyObject          *i_obj     = NULL;
  unsigned long long i_raw     = 0ULL;
  PyObject          *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &i_obj,
                                    &out_obj))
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_frame_reader_frame_data_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_frame_reader_frame_data_max_out (self->handle)
                ? _omax
                : (dp_frame_reader_frame_data_max_out (self->handle));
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_frame_reader_frame_data (
          self->handle, i, (uint8_t *)PyArray_DATA (out_arr), _cap, &_why);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "FrameReader.frame_data: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "frame_data failed");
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_frame_reader_frame_data_max_out (self->handle);
  size_t _cap  = dp_frame_reader_frame_data_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "FrameReader.frame_data: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t      n_out
      = dp_frame_reader_frame_data (self->handle, i, _d0, _cap, &_why);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FrameReader.frame_data: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "frame_data failed");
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
FrameReaderObj_frame_bits_max_out (FrameReaderObject *self,
                                   PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_frame_reader_frame_bits_max_out (self->handle));
}

static PyObject *
FrameReaderObj_frame_bits (FrameReaderObject *self, PyObject *args,
                           PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "i", "out", NULL };
  PyObject          *i_obj     = NULL;
  unsigned long long i_raw     = 0ULL;
  PyObject          *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &i_obj,
                                    &out_obj))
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
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_frame_reader_frame_bits_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_frame_reader_frame_bits_max_out (self->handle)
                ? _omax
                : (dp_frame_reader_frame_bits_max_out (self->handle));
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
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_frame_reader_frame_bits (
          self->handle, i, (uint8_t *)PyArray_DATA (out_arr), _cap, &_why);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "FrameReader.frame_bits: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "frame_bits failed");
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
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_frame_reader_frame_bits_max_out (self->handle);
  size_t _cap  = dp_frame_reader_frame_bits_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "FrameReader.frame_bits: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t      n_out
      = dp_frame_reader_frame_bits (self->handle, i, _d0, _cap, &_why);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FrameReader.frame_bits: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "frame_bits failed");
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

static PyStructSequence_Field FrameReaderObj_fer_fields[] = {
  { "p_hat", "Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = "
             "1, 0 at r = 0, NAN when N = 0." },
  { "lo", "Lower confidence limit." },
  { "hi", "Upper confidence limit." },
  { "rel", "Relative standard error `1/sqrt(r)`." },
  { "conf", "Confidence level used." },
  { "errors", "`r`." },
  { "symbols", "`N` (or bits, for a BER)." },
  { NULL, NULL },
};
static PyStructSequence_Desc FrameReaderObj_fer_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        FrameReaderObj_fer_fields, 7 };
static PyTypeObject *FrameReaderObj_fer_type = NULL;

static PyObject *
FrameReaderObj_fer (FrameReaderObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!FrameReaderObj_fer_type)
    {
      FrameReaderObj_fer_type
          = PyStructSequence_NewType (&FrameReaderObj_fer_desc);
      if (!FrameReaderObj_fer_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_rate_interval_t _r = dp_frame_reader_fer (self->handle);
  PyObject          *_o = PyStructSequence_New (FrameReaderObj_fer_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_hat));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.rel));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.conf));
  PyStructSequence_SET_ITEM (
      _o, 5, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  return _o;
}

static PyStructSequence_Field FrameReaderObj_ber_fields[] = {
  { "p_hat", "Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = "
             "1, 0 at r = 0, NAN when N = 0." },
  { "lo", "Lower confidence limit." },
  { "hi", "Upper confidence limit." },
  { "rel", "Relative standard error `1/sqrt(r)`." },
  { "conf", "Confidence level used." },
  { "errors", "`r`." },
  { "symbols", "`N` (or bits, for a BER)." },
  { NULL, NULL },
};
static PyStructSequence_Desc FrameReaderObj_ber_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        FrameReaderObj_ber_fields, 7 };
static PyTypeObject *FrameReaderObj_ber_type = NULL;

static PyObject *
FrameReaderObj_ber (FrameReaderObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!FrameReaderObj_ber_type)
    {
      FrameReaderObj_ber_type
          = PyStructSequence_NewType (&FrameReaderObj_ber_desc);
      if (!FrameReaderObj_ber_type)
        return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_rate_interval_t _r = dp_frame_reader_ber (self->handle);
  PyObject          *_o = PyStructSequence_New (FrameReaderObj_ber_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_hat));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.rel));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.conf));
  PyStructSequence_SET_ITEM (
      _o, 5, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  return _o;
}

static PyObject *
FrameReaderObj_reset (FrameReaderObject *self, PyObject *Py_UNUSED (ignored))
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
  dp_frame_reader_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
FrameReaderObj_state_bytes (FrameReaderObject *self,
                            PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_frame_reader_state_bytes (self->handle));
}

static PyObject *
FrameReaderObj_get_state (FrameReaderObject *self,
                          PyObject          *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t    _n = dp_frame_reader_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_frame_reader_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
FrameReaderObj_set_state (FrameReaderObject *self, PyObject *arg)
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
  size_t _need = dp_frame_reader_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_frame_reader_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
FrameReader_getprop_good_frames (FrameReaderObject *self,
                                 void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_frame_reader_get_good_frames (self->handle));
}
static PyObject *
FrameReader_getprop_bad_frames (FrameReaderObject *self,
                                void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_frame_reader_get_bad_frames (self->handle));
}
static PyObject *
FrameReader_getprop_enough (FrameReaderObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_frame_reader_get_enough (self->handle));
}
static PyObject *
FrameReader_getprop_max_errors (FrameReaderObject *self,
                                void              *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_frame_reader_get_max_errors (self->handle));
}

static PyGetSetDef FrameReader_getset[] = {
  { "good_frames", (getter)FrameReader_getprop_good_frames, NULL,
    "Frames given out whose check passed.\n", NULL },
  { "bad_frames", (getter)FrameReader_getprop_bad_frames, NULL,
    "Frames found whose check failed. A bad frame is counted once no good one "
    "can cover its start: at most one longest frame after it.\n",
    NULL },
  { "enough", (getter)FrameReader_getprop_enough, NULL,
    "Non-zero once `target_errors` bad frames have been counted.\n", NULL },
  { "max_errors", (getter)FrameReader_getprop_max_errors, NULL,
    "Errors allowed in the marker, as given or as worked out.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
FrameReaderObj_destroy (FrameReaderObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_frame_reader_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
FrameReaderObj_enter (FrameReaderObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
FrameReaderObj_exit (FrameReaderObject *self, PyObject *args)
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
      dp_frame_reader_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef FrameReaderObj_methods[] = {

  { "push", (PyCFunction)(void *)FrameReaderObj_push,
    METH_VARARGS | METH_KEYWORDS,
    "push(bits) -> int\n"
    "\n"
    "Push the next bits of the stream, any number of them.\n"
    "\n"
    "Every frame whose last bit is among them is ready afterwards:\n"
    "dp_frame_reader_frames() describes them, dp_frame_reader_frame_data()\n"
    "and dp_frame_reader_frame_bits() give their bits.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    hard bits, one per element; the lowest bit of each is read.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    frames given out by this call.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2)\n"
    ">>> bits = sent.bits(np.zeros(16, np.uint8))\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> reader.push(bits[:-1])             # its last bit is not in yet\n"
    "0\n"
    ">>> reader.push(1 - bits[-1:])         # the wrong one: a bad frame\n"
    "0\n"
    ">>> reader.push(1 - bits)              # complemented, and good\n"
    "1\n"
    ">>> reader.frames()[\"inverted\"].tolist()\n"
    "[1]\n" },
  { "end", (PyCFunction)FrameReaderObj_end, METH_NOARGS,
    "end() -> None\n"
    "\n"
    "The stream ends here, or a receiver has let go of it.\n"
    "\n"
    "A frame under way counts as bad, by the same rule as any other: its\n"
    "length has been read, or all frames have one length. What is pushed\n"
    "next is a new stream; `at` goes on counting. The rows of the last push\n"
    "stay.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2)\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> reader.push(sent.bits(np.zeros(16, np.uint8))[:-1])\n"
    "0\n"
    ">>> reader.end()                       # one bit short, for good\n"
    ">>> reader.bad_frames\n"
    "1\n" },
  { "frames", (PyCFunction)(void *)FrameReaderObj_frames,
    METH_VARARGS | METH_KEYWORDS,
    "frames(count=1, out=None) -> ndarray\n"
    "\n"
    "The frames the last push() gave out, one row each, in the order they\n"
    "ended.\n"
    "\n"
    "`corrected` and `symbols` say how much a block code (Reed-Solomon or\n"
    "BCH, which corrects one error a codeword) had to repair. They rise\n"
    "before frames are lost, which `passed` alone does not show.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[Any] | None\n"
    "    receives the rows.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    rows written. They are valid until the next push(), reset() or\n"
    "    set_state().\n"
    "\n"
    "    One row per `dp_frame_reader_row_t` record, with fields:\n"
    "\n"
    "    at : int\n"
    "        the marker's first bit, counted from creation or reset()\n"
    "    n_bits : int\n"
    "        bits in the frame as described, the fields ahead of the marker "
    "included\n"
    "    data_bits : int\n"
    "        bits in its data field, 0 without one\n"
    "    checked : int\n"
    "        stages undone, as FrameCheck has it\n"
    "    units : int\n"
    "        checks made: one a CRC, one a codeword; 0 when nothing in the "
    "frame can be checked\n"
    "    ok : int\n"
    "        checks that came out good\n"
    "    corrected : int\n"
    "        codewords that needed and received repair\n"
    "    symbols : int\n"
    "        symbol errors repaired: margin being spent\n"
    "    inverted : int\n"
    "        the stream was complemented there\n"
    "    passed : int\n"
    "        1 when its check passed; 0 when it has none\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2)\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> reader.push(np.tile(sent.bits(np.zeros(16, np.uint8)), 3))\n"
    "3\n"
    ">>> f = reader.frames()\n"
    ">>> f[\"passed\"].tolist()\n"
    "[1, 1, 1]\n"
    ">>> f[\"at\"].tolist()                   # 403 bits stand ahead of a "
    "marker\n"
    "[403, 894, 1385]\n"
    ">>> (f[\"at\"][1:] - (f[\"at\"] + f[\"n_bits\"])[:-1]).tolist()    # no "
    "slip\n"
    "[0, 0]\n" },
  { "frames_max_out", (PyCFunction)FrameReaderObj_frames_max_out, METH_NOARGS,
    "frames_max_out() -> int\n"
    "\n"
    "Rows dp_frame_reader_frames() has ready.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the number of rows.\n" },
  { "frame_data", (PyCFunction)(void *)FrameReaderObj_frame_data,
    METH_VARARGS | METH_KEYWORDS,
    "frame_data(i, out) -> ndarray\n"
    "\n"
    "A frame's payload: the bits of its data field, decoded.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    the frame's row in dp_frame_reader_frames().\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    receives the bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    bits written, or 0 with why set: the last push gave out no such\n"
    "    frame, the description has no data field, or out is too short.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or ``frame_data\n"
    "    failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(1)\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> reader.push(sent.bits(np.array([0, 1, 0, 0, 0, 0, 0, 1], "
    "np.uint8)))\n"
    "1\n"
    ">>> np.packbits(reader.frame_data(0)).tobytes()\n"
    "b'A'\n" },
  { "frame_data_max_out", (PyCFunction)FrameReaderObj_frame_data_max_out,
    METH_NOARGS,
    "frame_data_max_out() -> int\n"
    "\n"
    "Room for the data of any frame of the last push, in bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the length of the longest.\n" },
  { "frame_bits", (PyCFunction)(void *)FrameReaderObj_frame_bits,
    METH_VARARGS | METH_KEYWORDS,
    "frame_bits(i, out) -> ndarray\n"
    "\n"
    "The whole frame, decoded, in the description's own layout.\n"
    "\n"
    "In the described polarity, with its stages undone and its errors\n"
    "repaired, so it is ready for `read_field()` and must not go through\n"
    "`check()` or `deframe()` again. The fields ahead of the marker were not\n"
    "looked at: their bits are the description's, not the stream's.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    the frame's row in dp_frame_reader_frames().\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    receives the bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    bits written, or 0 with why set: the last push gave out no such\n"
    "    frame, or out is too short.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or ``frame_bits\n"
    "    failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2, scid=7)\n"
    ">>> reader = FrameReader(Ccsds415Frame(2))\n"
    ">>> reader.push(sent.bits(np.zeros(16, np.uint8)))\n"
    "1\n"
    ">>> sent.read_field(reader.frame_bits(0), \"scid\")\n"
    "7\n" },
  { "frame_bits_max_out", (PyCFunction)FrameReaderObj_frame_bits_max_out,
    METH_NOARGS,
    "frame_bits_max_out() -> int\n"
    "\n"
    "Room for any frame of the last push, in bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the length of the longest.\n" },
  { "fer", (PyCFunction)FrameReaderObj_fer, METH_NOARGS,
    "fer() -> RateInterval record (p_hat, lo, hi, rel, conf, errors, "
    "symbols)\n"
    "\n"
    "Frame error rate of the frames found, with its exact interval.\n"
    "\n"
    "Bad frames over all those counted, without knowing what was sent. A\n"
    "frame whose marker was missed, or whose length was damaged into one no\n"
    "frame has, is not among them, and a damaged length can cover bad frames\n"
    "behind it. So the true rate is higher, most of all for short frames on\n"
    "a weak signal: for CCSDS 415 frames of 8 octets one behind the other\n"
    "this reads 43 % low at an Es/N0 of 4 dB, for 64 octets or more at most\n"
    "2 % (`native/validation/frame_reader_rates.c`).\n"
    "\n"
    "The interval covers chance alone, not the frames the reader cannot see.\n"
    "For short frames on a weak signal take the rate as a lower bound: there\n"
    "it was 0.32 where 0.56 were lost. A frame with no check is not counted,\n"
    "so with a description that has none the interval stays 0 to 1. If you\n"
    "know how many frames were sent, that number less `good_frames` is the\n"
    "exact count of those lost.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    the rate with its interval, as dp_frame_meter_fer() gives it.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2)\n"
    ">>> stream = np.tile(sent.bits(np.zeros(16, np.uint8)), 50)\n"
    ">>> stream[-20] ^= 1                   # one bit wrong in the last "
    "frame\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> reader.push(stream)\n"
    "49\n"
    ">>> reader.end()\n"
    ">>> reader.fer().p_hat\n"
    "0.02\n" },
  { "ber", (PyCFunction)FrameReaderObj_ber, METH_NOARGS,
    "ber() -> RateInterval record (p_hat, lo, hi, rel, conf, errors, "
    "symbols)\n"
    "\n"
    "Bit error rate of the stream, from the bits everyone knows.\n"
    "\n"
    "Each frame that is given out or counted as bad has its known bits\n"
    "compared: those the description puts ahead of the marker. On a CCSDS\n"
    "415 link they are the gap and the acquisition sequence, 403 a frame. So\n"
    "it needs no truth and works on a live signal, and 100 errors take about\n"
    "30 frames at an Es/N0 of 4 dB and 1,300 at 8 dB.\n"
    "\n"
    "The bits are compared in pieces of 64, from the marker back. A piece\n"
    "with more errors than random bits have once in a million times (12 of\n"
    "64) ends the run, and the piece before it is left out too, since the\n"
    "run may begin inside it. Where a good frame ends inside the run or\n"
    "right ahead of it, the run begins with that frame's last bit and\n"
    "nothing is left out. So the bits compared differ from frame to frame: a\n"
    "415 frame gives 403 behind a good one, and 320 when it is the first or\n"
    "the one ahead of it was lost.\n"
    "\n"
    "- With fewer than 64 known bits ahead of the marker there is no\n"
    "  estimate: `symbols` stays 0 and `p_hat` is NaN, never 0.\n"
    "- It is the rate of the bits pushed. Behind a Viterbi that is the rate\n"
    "  after decoding, whose errors come in bursts, so the interval is too\n"
    "  narrow. With a Reed-Solomon code it is the rate before decoding.\n"
    "- It sees the frames that were found. In a fade those are the better\n"
    "  ones, so it reads low there. It also reads low when more than 1 bit\n"
    "  in 20 is wrong.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    the rate with its interval, at the `conf` the reader was made with:\n"
    "    `errors` known bits wrong of `symbols` compared.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2)\n"
    ">>> stream = np.tile(sent.bits(np.zeros(16, np.uint8)), 50)\n"
    ">>> stream[::97] ^= 1                  # one bit wrong in 97\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> _ = reader.push(stream)\n"
    ">>> reader.end()\n"
    ">>> r = reader.ber()\n"
    ">>> 1 / 110 < r.p_hat < 1 / 90\n"
    "True\n" },
  { "reset", (PyCFunction)FrameReaderObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Forget the stream and the counts; the description stays.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> sent = Ccsds415Frame(2)\n"
    ">>> reader = FrameReader(sent)\n"
    ">>> reader.push(sent.bits(np.zeros(16, np.uint8)))\n"
    "1\n"
    ">>> reader.reset()\n"
    ">>> reader.good_frames\n"
    "0\n" },
  { "state_bytes", (PyCFunction)FrameReaderObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the FrameReader has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)FrameReaderObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the FrameReader has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)FrameReaderObj_set_state, METH_O,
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
    "``RuntimeError`` if the FrameReader has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)FrameReaderObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)FrameReaderObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a FrameReader be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "FrameReader\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)FrameReaderObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the FrameReader.\n"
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

static PyTypeObject FrameReaderObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.FrameReader",
  .tp_basicsize                           = sizeof (FrameReaderObject),
  .tp_dealloc                             = (destructor)FrameReaderObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a reader for one frame description.\n"
    "\n"
    "Push bits, and each frame comes out with its last one: found by its "
    "marker\n"
    "in either polarity, cut to the length its own header gives, its stages\n"
    "undone and its check made. No block size to choose, and nothing to line "
    "up.\n"
    "\n"
    "The description is the transmitter's own. With a length field\n"
    "(dp_wfm_frame_set_count()) each frame may have another length; without "
    "one\n"
    "all have the described length. A description whose last stage is a\n"
    "convolutional code is taken without that stage: undo it first, with a\n"
    "`Viterbi`, and push what comes out. Its last stage is then not counted "
    "in\n"
    "`checked`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "frame : Any\n"
    "    the description; copied, so it need not outlive the call.\n"
    "max_errors : int, default -1\n"
    "    errors allowed in the marker. -1 works it out: the fewest at which "
    "the\n"
    "    marker is found as surely as CCSDS 231.0-B-4's, which may have one\n"
    "    error in 16 bits. It starts at most once in 1,928 bits of random "
    "data,\n"
    "    a longer marker far less often (dp_syncword_marker_errors()). The\n"
    "    property of the same name shows the number used.\n"
    "target_errors : int, default 200\n"
    "    bad frames to count before `enough`; 0 takes the `FrameMeter` "
    "default.\n"
    "conf : float, default 0.99\n"
    "    confidence of the interval; 0 takes its default.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is the reason the\n"
    "    constructor gives, or ``FrameReader: the description was refused`` "
    "when\n"
    "    it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Ccsds415Frame, FrameReader\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> data = [rng.integers(0, 2, 8 * k, np.uint8) for k in (3, 40, 7)]\n"
    ">>> sent = [Ccsds415Frame(d.size // 8).bits(d) for d in data]\n"
    ">>> reader = FrameReader(Ccsds415Frame(1))    # it reads every length\n"
    ">>> reader.push(np.concatenate(sent))\n"
    "3\n"
    ">>> reader.frames()[\"data_bits\"].tolist()\n"
    "[24, 320, 56]\n"
    ">>> bool(np.array_equal(reader.frame_data(1), data[1]))\n"
    "True\n",
  .tp_methods = FrameReaderObj_methods,
  .tp_getset  = FrameReader_getset,
  .tp_new     = FrameReaderObj_new,
  .tp_init    = (initproc)FrameReaderObj_init,
};
