/* jm:generated wfm_ext_framedesc.c */
/*
 * wfm_ext_framedesc.c — FrameDesc type for the wfm module.
 *
 * Included by wfm_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_ext_framedesc_extra.c.
 * Do NOT compile this file directly — only wfm_ext.c is compiled.
 */
/* ======================================================== */
/* FrameDescObject — wraps dp_frame_state_t *       */
/* ======================================================== */

#include "doppler/frame/frame_core.h"

typedef struct
{
  PyObject_HEAD dp_frame_state_t *handle;
  dp_frame_state_t *_jm_parked;   /* gh-2187: freed by tp_dealloc */
  jm_inflight_t     _jm_inflight; /* gh-2272: GIL-free calls running */
} FrameDescObject;

static void
FrameDescObj_dealloc (FrameDescObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_frame_destroy (self->handle);
  if (self->_jm_parked)
    dp_frame_destroy (self->_jm_parked);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
FrameDescObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  FrameDescObject *self = (FrameDescObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
FrameDescObj_init (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]     = { "preamble", "sync", "payload", "crc", NULL };
  PyObject    *preamble_obj = NULL;
  PyObject    *sync_obj     = NULL;
  PyObject    *payload_obj  = NULL;
  const char  *crc_str      = "none";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OOOs", kwlist, &preamble_obj,
                                    &sync_obj, &payload_obj, &crc_str))
    return -1;
  int crc = 0;
  if (strcmp (crc_str, "none") == 0)
    crc = 0;
  else if (strcmp (crc_str, "crc16") == 0)
    crc = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "crc must be one of \"none\", \"crc16\", got '%s'",
                    crc_str);
      return -1;
    }
  PyArrayObject *preamble_arr = NULL;
  size_t         preamble_len = 0;
  if (preamble_obj && preamble_obj != Py_None
      && !(PyArray_Check (preamble_obj)
               ? PyArray_SIZE ((PyArrayObject *)preamble_obj) == 0
               : (PyList_Check (preamble_obj) || PyTuple_Check (preamble_obj))
                     && PySequence_Size (preamble_obj) == 0))
    {
      preamble_arr = jm_array_arg_hint (
          preamble_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "preamble",
          "a bit field takes bits (a uint8 array); build them from text with "
          "field_bits()");
      if (!preamble_arr)
        {
          return -1;
        }
      if (PyArray_SIZE (preamble_arr) == 0)
        {
          Py_DECREF (preamble_arr);
          preamble_arr = NULL;
        }
      else
        {
          preamble_len = (size_t)PyArray_SIZE (preamble_arr);
        }
    }
  PyArrayObject *sync_arr = NULL;
  size_t         sync_len = 0;
  if (sync_obj && sync_obj != Py_None
      && !(PyArray_Check (sync_obj)
               ? PyArray_SIZE ((PyArrayObject *)sync_obj) == 0
               : (PyList_Check (sync_obj) || PyTuple_Check (sync_obj))
                     && PySequence_Size (sync_obj) == 0))
    {
      sync_arr = jm_array_arg_hint (sync_obj, NPY_UINT8,
                                    NPY_ARRAY_C_CONTIGUOUS, "sync",
                                    "a bit field takes bits (a uint8 array); "
                                    "build them from text with field_bits()");
      if (!sync_arr)
        {
          Py_XDECREF (preamble_arr);
          return -1;
        }
      if (PyArray_SIZE (sync_arr) == 0)
        {
          Py_DECREF (sync_arr);
          sync_arr = NULL;
        }
      else
        {
          sync_len = (size_t)PyArray_SIZE (sync_arr);
        }
    }
  PyArrayObject *payload_arr = NULL;
  size_t         payload_len = 0;
  if (payload_obj && payload_obj != Py_None
      && !(PyArray_Check (payload_obj)
               ? PyArray_SIZE ((PyArrayObject *)payload_obj) == 0
               : (PyList_Check (payload_obj) || PyTuple_Check (payload_obj))
                     && PySequence_Size (payload_obj) == 0))
    {
      payload_arr = jm_array_arg_hint (
          payload_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "payload",
          "a bit field takes bits (a uint8 array); build them from text with "
          "field_bits()");
      if (!payload_arr)
        {
          Py_XDECREF (preamble_arr);
          Py_XDECREF (sync_arr);
          return -1;
        }
      if (PyArray_SIZE (payload_arr) == 0)
        {
          Py_DECREF (payload_arr);
          payload_arr = NULL;
        }
      else
        {
          payload_len = (size_t)PyArray_SIZE (payload_arr);
        }
    }
  self->handle = dp_frame_create_desc (
      preamble_arr ? (const uint8_t *)PyArray_DATA (preamble_arr) : NULL,
      preamble_len, sync_arr ? (const uint8_t *)PyArray_DATA (sync_arr) : NULL,
      sync_len,
      payload_arr ? (const uint8_t *)PyArray_DATA (payload_arr) : NULL,
      payload_len, crc);
  Py_XDECREF (preamble_arr);
  Py_XDECREF (sync_arr);
  Py_XDECREF (payload_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "frame geometry is empty, or a field holds an element "
                       "that is not a bit (0 or 1)");
      return -1;
    }
  return 0;
}

static PyObject *
FrameDescObj_crc_ok (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "rx_bits", NULL };
  PyObject    *rx_bits_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &rx_bits_obj))
    return NULL;
  PyArrayObject *rx_bits_arr = jm_array_arg_hint (
      rx_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "rx_bits",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!rx_bits_arr)
    {
      return NULL;
    }
  const uint8_t *rx_bits     = (const uint8_t *)PyArray_DATA (rx_bits_arr);
  size_t         rx_bits_len = (size_t)PyArray_SIZE (rx_bits_arr);
  if (!self->handle)
    {
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  int   y;
  void *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    y = dp_frame_crc_ok (_jm_h, rx_bits, rx_bits_len);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (rx_bits_arr);
      return NULL;
    }
  Py_DECREF (rx_bits_arr);
  return PyLong_FromLong ((long)y);
}

static PyObject *
FrameDescObj_add_field (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", "bits", NULL };
  const char  *name      = NULL;
  PyObject    *bits_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sO", _kwlist, &name,
                                    &bits_obj))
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_add_field (self->handle, name, bits, bits_len);
  Py_DECREF (bits_arr);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot append a field: the description is full or "
                    "already built, the name is taken, the bits are empty, "
                    "or an element is not a bit",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
FrameDescObj_add_stage (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "kind",     "first_field", "n_fields",  "depth",
                             "emit_num", "emit_den",    "unit_bits", NULL };
  int          kind      = 0;
  long long    first_field_raw = 0;
  long long    n_fields_raw    = 0;
  long long    depth_raw       = 0;
  long long    emit_num_raw    = 0;
  long long    emit_den_raw    = 0;
  long long    unit_bits_raw   = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|iLLLLLL", _kwlist, &kind,
                                    &first_field_raw, &n_fields_raw,
                                    &depth_raw, &emit_num_raw, &emit_den_raw,
                                    &unit_bits_raw))
    return NULL;
  if (first_field_raw < 0 || first_field_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "first_field: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)first_field_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t first_field = (uint32_t)first_field_raw;
  if (n_fields_raw < 0 || n_fields_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_fields: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_fields_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_fields = (uint32_t)n_fields_raw;
  if (depth_raw < 0 || depth_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "depth: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)depth_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t depth = (uint32_t)depth_raw;
  if (emit_num_raw < 0 || emit_num_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "emit_num: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)emit_num_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t emit_num = (uint32_t)emit_num_raw;
  if (emit_den_raw < 0 || emit_den_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "emit_den: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)emit_den_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t emit_den = (uint32_t)emit_den_raw;
  if (unit_bits_raw < 0 || unit_bits_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "unit_bits: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)unit_bits_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t unit_bits = (uint32_t)unit_bits_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_add_stage (self->handle, kind, first_field, n_fields,
                                depth, emit_num, emit_den, unit_bits);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot append a stage: the description is full or "
                    "already built",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
FrameDescObj_field_index (FrameDescObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", NULL };
  const char  *name      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", _kwlist, &name))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int y = dp_frame_field_index (self->handle, name);
  return PyLong_FromLong ((long)y);
}

static PyObject *
FrameDescObj_name_field (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "index", "name", NULL };
  long long    index_raw = 0LL;
  const char  *name      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Ls", _kwlist, &index_raw,
                                    &name))
    return NULL;
  if (index_raw < 0 || index_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "index: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)index_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t index = (uint32_t)index_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_name_field (self->handle, index, name);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot name a field: the index is out of range, another "
                    "field already carries the name, or the frame is already "
                    "built",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
FrameDescObj_add_derived (FrameDescObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "name", "bits", NULL };
  const char        *name      = NULL;
  PyObject          *bits_obj  = NULL;
  unsigned long long bits_raw  = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sO", _kwlist, &name,
                                    &bits_obj))
    return NULL;
  if (bits_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (bits_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      bits_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((bits_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || bits_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "bits: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t bits = (size_t)bits_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_add_derived (self->handle, name, bits);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot append a derived field: the description is full "
                    "or already built",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
FrameDescObj_set_count (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "name", "first", "last", "unit_bits", "offset", NULL };
  const char *name          = NULL;
  const char *first         = NULL;
  const char *last          = NULL;
  long long   unit_bits_raw = 1;
  int         offset        = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sss|Li", _kwlist, &name,
                                    &first, &last, &unit_bits_raw, &offset))
    return NULL;
  if (unit_bits_raw < 0 || unit_bits_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "unit_bits: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)unit_bits_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t unit_bits = (uint32_t)unit_bits_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_set_count (self->handle, name, first, last, unit_bits,
                                offset);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot make the field a count: a name is not in the "
                    "description, last comes before first, the field has "
                    "bits of its own or a stage fills it, or the frame is "
                    "already built",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
FrameDescObj_set_marker (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", NULL };
  const char  *name      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", _kwlist, &name))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_set_marker (self->handle, name);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot be the marker: no field has the name, its bits "
                    "are not given (data, a count, a field a stage fills), "
                    "it is an alternating run, or the frame is already built",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
FrameDescObj_set_fixed (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "name", NULL };
  const char  *name      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", _kwlist, &name))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_set_fixed (self->handle, name);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot mark the field as fixed: no field has the name, "
                    "its bits are not given (data, a count, a field a stage "
                    "fills), or the frame is already built",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
FrameDescObj_add_data (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "name", "len", NULL };
  const char        *name      = NULL;
  PyObject          *len_obj   = NULL;
  unsigned long long len_raw   = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "sO", _kwlist, &name,
                                    &len_obj))
    return NULL;
  if (len_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (len_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      len_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((len_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || len_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "len: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t len = (size_t)len_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_add_data (self->handle, name, len);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot append a data field: len is 0 or past the Field "
                    "grammar's bound (DP_WFM_FIELD_MAX_BITS), or the "
                    "description is full, already built, or already carries "
                    "the name",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
FrameDescObj_add_stage_over (FrameDescObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]     = { "kind",      "first",    "last",     "depth",
                                 "unit_bits", "emit_num", "emit_den", NULL };
  int          kind          = 0;
  const char  *first         = NULL;
  const char  *last          = NULL;
  long long    depth_raw     = 0;
  long long    unit_bits_raw = 0;
  long long    emit_num_raw  = 0;
  long long    emit_den_raw  = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "iss|LLLL", _kwlist, &kind,
                                    &first, &last, &depth_raw, &unit_bits_raw,
                                    &emit_num_raw, &emit_den_raw))
    return NULL;
  if (depth_raw < 0 || depth_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "depth: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)depth_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t depth = (uint32_t)depth_raw;
  if (unit_bits_raw < 0 || unit_bits_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "unit_bits: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)unit_bits_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t unit_bits = (uint32_t)unit_bits_raw;
  if (emit_num_raw < 0 || emit_num_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "emit_num: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)emit_num_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t emit_num = (uint32_t)emit_num_raw;
  if (emit_den_raw < 0 || emit_den_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "emit_den: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)emit_den_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t emit_den = (uint32_t)emit_den_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_add_stage_over (self->handle, kind, first, last, depth,
                                     unit_bits, emit_num, emit_den);
  if (_rc < 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot append a stage: the description is full, already "
                    "built, or names a field the description does not carry "
                    "(and `last` must not precede `first`)",
                    (long long)_rc);
      return NULL;
    }
  return PyLong_FromLong ((long)_rc);
}

static PyObject *
FrameDescObj_build (FrameDescObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  int _rc = dp_frame_build (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "cannot build: the description is empty, unbuildable, "
                    "names a stage no kernel here covers, or was already "
                    "built",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
FrameDescObj_deframe_max_out (FrameDescObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  Py_ssize_t rx_bits_len = 0;
  if (!PyArg_ParseTuple (args, "n", &rx_bits_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_frame_deframe_max_out (self->handle, (size_t)rx_bits_len));
}

static PyObject *
FrameDescObj_deframe (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "rx_bits", "out", NULL };
  PyObject    *rx_bits_obj = NULL;
  PyObject    *out_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &rx_bits_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *rx_bits_arr = jm_array_arg_hint (
      rx_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "rx_bits",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!rx_bits_arr)
    {
      return NULL;
    }
  const uint8_t *rx_bits     = (const uint8_t *)PyArray_DATA (rx_bits_arr);
  size_t         rx_bits_len = (size_t)PyArray_SIZE (rx_bits_arr);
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
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (rx_bits_arr);
          PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
          return NULL;
        }
      size_t _omax = dp_frame_deframe_max_out (
          self->handle, (size_t)PyArray_SIZE (rx_bits_arr));
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (rx_bits_arr);
          PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_frame_deframe (self->handle, rx_bits, rx_bits_len,
                              (uint8_t *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (rx_bits_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "FrameDesc.deframe: wrote %zu elements into a buffer of %zu",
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
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (rx_bits_arr);
  size_t _cap  = dp_frame_deframe_max_out (self->handle,
                                           (size_t)PyArray_SIZE (rx_bits_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (rx_bits_arr);
      PyErr_Format (PyExc_OverflowError,
                    "FrameDesc.deframe: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      Py_DECREF (rx_bits_arr);
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_frame_deframe (self->handle, rx_bits, rx_bits_len, _d0, _cap);
  Py_DECREF (rx_bits_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FrameDesc.deframe: wrote %zu elements into a buffer of %zu",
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
FrameDescObj_read_field (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "rx_bits", "name", NULL };
  PyObject    *rx_bits_obj = NULL;
  const char  *name        = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Os", _kwlist, &rx_bits_obj,
                                    &name))
    return NULL;
  PyArrayObject *rx_bits_arr = jm_array_arg_hint (
      rx_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "rx_bits",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!rx_bits_arr)
    {
      return NULL;
    }
  const uint8_t *rx_bits     = (const uint8_t *)PyArray_DATA (rx_bits_arr);
  size_t         rx_bits_len = (size_t)PyArray_SIZE (rx_bits_arr);
  if (!self->handle)
    {
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  int64_t     _rc
      = dp_frame_read_field (self->handle, rx_bits, rx_bits_len, name, &_why);
  Py_DECREF (rx_bits_arr);
  if (_rc < 0)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "read_field failed",
                      (long long)_rc);
      return NULL;
    }
  return PyLong_FromLongLong ((long long)_rc);
}

static PyObject *
FrameDescObj_read_field_bits_max_out (FrameDescObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  Py_ssize_t rx_bits_len = 0;
  if (!PyArg_ParseTuple (args, "n", &rx_bits_len))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_frame_read_field_bits_max_out (self->handle, (size_t)rx_bits_len));
}

static PyObject *
FrameDescObj_read_field_bits (FrameDescObject *self, PyObject *args,
                              PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "rx_bits", "name", "out", NULL };
  PyObject    *rx_bits_obj = NULL;
  const char  *name        = NULL;
  PyObject    *out_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Os|O", _kwlist, &rx_bits_obj,
                                    &name, &out_obj))
    return NULL;
  PyArrayObject *rx_bits_arr = jm_array_arg_hint (
      rx_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "rx_bits",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!rx_bits_arr)
    {
      return NULL;
    }
  const uint8_t *rx_bits     = (const uint8_t *)PyArray_DATA (rx_bits_arr);
  size_t         rx_bits_len = (size_t)PyArray_SIZE (rx_bits_arr);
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
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (rx_bits_arr);
          PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
          return NULL;
        }
      size_t _omax = dp_frame_read_field_bits_max_out (
          self->handle, (size_t)PyArray_SIZE (rx_bits_arr));
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (rx_bits_arr);
          PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_frame_read_field_bits (
          self->handle, rx_bits, rx_bits_len, name,
          (uint8_t *)PyArray_DATA (out_arr), _cap, &_why);
      Py_DECREF (rx_bits_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "FrameDesc.read_field_bits: wrote %zu elements into a "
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
            PyErr_SetString (PyExc_ValueError, "read_field_bits failed");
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
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (rx_bits_arr);
  size_t _cap  = dp_frame_read_field_bits_max_out (
      self->handle, (size_t)PyArray_SIZE (rx_bits_arr));
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (rx_bits_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "FrameDesc.read_field_bits: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      Py_DECREF (rx_bits_arr);
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t n_out = dp_frame_read_field_bits (self->handle, rx_bits, rx_bits_len,
                                           name, _d0, _cap, &_why);
  Py_DECREF (rx_bits_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "FrameDesc.read_field_bits: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "read_field_bits failed");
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

static PyStructSequence_Field FrameDescObj_check_fields[] = {
  { "passed",
    "Every check good: 1 yes, 0 no. Also 0 when nothing verified the frame -- "
    "see `units`. Named `passed` rather than `pass` because the obvious name "
    "is a Python keyword and `r.pass` will not parse." },
  { "stages", "Stages in the description." },
  { "checked",
    "How many were reversed here. A randomizer or an interleaver counts and "
    "verifies nothing: `units` says whether the frame was checked." },
  { "units",
    "Checks performed: one for a CRC, one per codeword for an interleaved "
    "outer code, none for a randomizer or an interleaver. 0 means nothing "
    "verified the frame, and `passed` is then 0: carrying no check is not the "
    "same answer as passing one." },
  { "ok", "How many came out good -- clean or repaired." },
  { "corrected", "How many needed and received repair." },
  { "symbols", "Symbol errors repaired across the frame." },
  { NULL, NULL },
};
static PyStructSequence_Desc FrameDescObj_check_desc
    = { "doppler.wfm.FrameCheck",
        "What checking one received frame found. `passed` is the verdict and "
        "`units == 0` says nothing verified the frame; `symbols` is what it "
        "cost, which is margin being spent and is visible before it is lost.",
        FrameDescObj_check_fields, 7 };
static PyTypeObject *FrameDescObj_check_type = NULL;

static PyObject *
FrameDescObj_check (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "rx_bits", NULL };
  PyObject    *rx_bits_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &rx_bits_obj))
    return NULL;
  PyArrayObject *rx_bits_arr = jm_array_arg_hint (
      rx_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "rx_bits",
      "a bit field takes bits (a uint8 array); build them from text with "
      "field_bits()");
  if (!rx_bits_arr)
    {
      return NULL;
    }
  const uint8_t *rx_bits     = (const uint8_t *)PyArray_DATA (rx_bits_arr);
  size_t         rx_bits_len = (size_t)PyArray_SIZE (rx_bits_arr);
  if (!FrameDescObj_check_type)
    {
      FrameDescObj_check_type
          = PyStructSequence_NewType (&FrameDescObj_check_desc);
      if (!FrameDescObj_check_type)
        {
          Py_DECREF (rx_bits_arr);
          return NULL;
        }
    }
  if (!self->handle)
    {
      Py_DECREF (rx_bits_arr);
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  dp_frame_check_t _r;
  void            *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _r = dp_frame_check (_jm_h, rx_bits, rx_bits_len);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (rx_bits_arr);
      return NULL;
    }
  Py_DECREF (rx_bits_arr);
  PyObject *_o = PyStructSequence_New (FrameDescObj_check_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyLong_FromLong ((long)_r.passed));
  PyStructSequence_SET_ITEM (
      _o, 1, PyLong_FromUnsignedLong ((unsigned long)_r.stages));
  PyStructSequence_SET_ITEM (
      _o, 2, PyLong_FromUnsignedLong ((unsigned long)_r.checked));
  PyStructSequence_SET_ITEM (
      _o, 3, PyLong_FromUnsignedLong ((unsigned long)_r.units));
  PyStructSequence_SET_ITEM (_o, 4,
                             PyLong_FromUnsignedLong ((unsigned long)_r.ok));
  PyStructSequence_SET_ITEM (
      _o, 5, PyLong_FromUnsignedLong ((unsigned long)_r.corrected));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLong ((unsigned long)_r.symbols));
  return _o;
}

static PyObject *
FrameDescObj_n_fields (FrameDescObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t y = dp_frame_n_fields (self->handle);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameDescObj_n_stages (FrameDescObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t y = dp_frame_n_stages (self->handle);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameDescObj_field_off (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t y = dp_frame_field_off (self->handle, i);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameDescObj_field_bits (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t y = dp_frame_field_bits (self->handle, i);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameDescObj_stage_first (FrameDescObject *self, PyObject *args,
                          PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t y = dp_frame_stage_first (self->handle, i);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameDescObj_stage_bits (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t y = dp_frame_stage_bits (self->handle, i);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
FrameDescObj_bits_max_out (FrameDescObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_frame_bits_max_out (self->handle, (size_t)n));
}

static PyObject *
FrameDescObj_bits (FrameDescObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
          return NULL;
        }
      size_t _omax    = dp_frame_bits_max_out (self->handle, (size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
          return NULL;
        }
      const char *_why = NULL;
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      uint8_t *_ng0 = (uint8_t *)PyArray_DATA (out_arr);
      size_t   n_out;
      void    *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_frame_desc_bits (_jm_h, (size_t)n, _ng0, _cap, &_why);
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
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "bits failed");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "FrameDesc.bits: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_frame_bits_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "FrameDesc.bits: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_frame_desc_bits (_jm_h, (size_t)n, _d0, _cap, &_why);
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
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "bits failed");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "FrameDesc.bits: wrote %zu elements into a buffer of %zu",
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
FrameDesc_getprop_rx_ok (FrameDescObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)self->handle->rx_ok);
}
static PyObject *
FrameDesc_getprop_rx_units (FrameDescObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)self->handle->rx_units);
}
static PyObject *
FrameDesc_getprop_rx_checked (FrameDescObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)self->handle->rx_checked);
}
static PyObject *
FrameDesc_getprop_rx_symbols (FrameDescObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)self->handle->rx_symbols);
}
static PyObject *
FrameDesc_getprop_nbits (FrameDescObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->nbits);
}
static PyObject *
FrameDesc_getprop__capsule (FrameDescObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FrameDesc is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds FrameDesc, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(&self->handle->d), "doppler.wfm.frame_desc",
                          (PyObject *)self);
}

static PyGetSetDef FrameDesc_getset[] = {
  { "rx_ok", (getter)FrameDesc_getprop_rx_ok, NULL,
    "Checks that came out good in the last deframe() -- one per CRC, one per "
    "outer-code codeword. The frame is good when `rx_units` is not 0 and "
    "`rx_ok == rx_units`.\n",
    NULL },
  { "rx_units", (getter)FrameDesc_getprop_rx_units, NULL,
    "Checks the last deframe() performed across every stage it reversed: one "
    "per CRC, one per outer-code codeword, none for a randomizer or an "
    "interleaver. 0 means nothing verified the frame, which is a different "
    "fact from a check that failed.\n",
    NULL },
  { "rx_checked", (getter)FrameDesc_getprop_rx_checked, NULL,
    "Stages the last deframe() actually reversed. A randomizer counts here "
    "and verifies nothing, so read `rx_units` to know whether the frame was "
    "checked.\n",
    NULL },
  { "rx_symbols", (getter)FrameDesc_getprop_rx_symbols, NULL,
    "Symbol errors the last deframe() repaired. Margin being spent, visible "
    "before it is lost -- what an outer code reports and a CRC cannot.\n",
    NULL },
  { "nbits", (getter)FrameDesc_getprop_nbits, NULL,
    "Bits in one frame as transmitted: the assembled frame's length for "
    "dp_frame_create(), and the last emitting stage's output length "
    "(`out_bits`) after dp_frame_build(). 0 until a description is built, or "
    "if building fails.\n",
    NULL },
  { "_capsule", (getter)FrameDesc_getprop__capsule, NULL,
    "The description as a `doppler.wfm.frame_desc` capsule (a borrowed "
    "`dp_wfm_frame_desc_t *`), the handle a composer source's `frame=` copies "
    "from. Valid while this object lives.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
FrameDescObj_destroy (FrameDescObject *self, PyObject *Py_UNUSED (ignored))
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
FrameDescObj_enter (FrameDescObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
FrameDescObj_exit (FrameDescObject *self, PyObject *args)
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

static PyMethodDef FrameDescObj_methods[] = {

  { "crc_ok", (PyCFunction)(void *)FrameDescObj_crc_ok,
    METH_VARARGS | METH_KEYWORDS,
    "crc_ok(rx_bits) -> int\n"
    "\n"
    "Check one received frame's CRC.\n"
    "\n"
    "**This is what makes a truth-free frame error rate possible.** It needs\n"
    "no payload truth at all, so it works on a real capture, and unlike a\n"
    "self-referenced EVM or a blind M2M4 it still catches a false lock — a\n"
    "rotated constellation fails the check rather than looking clean.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Received bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    1 pass, 0 fail, -1 if the frame carries no CRC or rx_bits is\n"
    "    shorter than one frame.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.crc_ok(d.bits())           # its own bits are its own truth\n"
    "1\n"
    ">>> rx = np.asarray(d.bits()).copy()\n"
    ">>> rx[d.field_off(d.field_index(\"payload\"))] ^= 1   # one payload "
    "bit\n"
    ">>> d.crc_ok(rx)\n"
    "0\n" },
  { "add_field", (PyCFunction)(void *)FrameDescObj_add_field,
    METH_VARARGS | METH_KEYWORDS,
    "add_field(name, bits) -> int\n"
    "\n"
    "Append one named field to a description (see `FrameDesc`): bits and "
    "nothing else, one per element, each 0 or 1. Text reaches it through "
    "`field_bits()`, hex and packed octets through `cvt`. A field a STAGE "
    "fills is `add_derived` instead, because the caller has no bits for it. "
    "`name` may be empty for an anonymous field; a name another field carries "
    "is refused. Returns the new field's index. Refuses once the frame is "
    "built.\n"
    "\n"
    "The field is bits and nothing else, copied here so the description\n"
    "outlives the call. A field a STAGE fills is appended with\n"
    "dp_frame_add_derived instead, because the caller has no bits for it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    The field's name, or NULL/\"\" for anonymous; a name another field\n"
    "    carries is refused.\n"
    "bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    The bits, one per element, each 0 or 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The new field's index, or -1 if the description is full or already\n"
    "    built, the name is taken, or an element is not a bit.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``cannot append a field: the description is full or already built,\n"
    "    the name is taken, the bits are empty, or an element is not a\n"
    "    bit``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> from doppler.ccsds import asm_bits\n"
    ">>> octets = np.array([(i * 29 + 5) & 0xFF for i in range(223)],\n"
    "...                   np.uint8)\n"
    ">>> d = FrameDesc()                      # begin from nothing\n"
    ">>> d.add_field(\"asm\", asm_bits())       # the attached sync marker\n"
    "0\n"
    ">>> d.add_field(\"data\", np.unpackbits(octets))   # the transfer frame\n"
    "1\n"
    ">>> d.field_index(\"data\")\n"
    "1\n" },
  { "add_stage", (PyCFunction)(void *)FrameDescObj_add_stage,
    METH_VARARGS | METH_KEYWORDS,
    "add_stage(kind, first_field, n_fields, depth, emit_num, emit_den, "
    "unit_bits) -> int\n"
    "\n"
    "Append one transform and -- the load-bearing part -- the span of fields "
    "it covers. `kind` is a stage kind: `STAGE_CRC16`, `STAGE_RS`, "
    "`STAGE_RANDOMISE`, `STAGE_CONV`, `STAGE_INTERLEAVE`, `STAGE_BCH` from "
    "`doppler.wfm`, or a caller's own from `STAGE_USER` up. It stays an INT "
    "rather than a name because the kind is an open `uint32_t` a caller "
    "extends -- the constants are generated from the C enum, so there is "
    "nothing to transcribe. `n_fields = 0` means the stage does not run. A "
    "stage that inherited whatever ran before it is the representation that "
    "cannot express a CCSDS CADU, where the marker is covered by the inner "
    "code and by neither the outer code nor the randomiser. `unit_bits` "
    "applies to `interleave` alone and is the bits per permuted unit (0 reads "
    "as 1); its ROW count is `depth` and its column count is derived from the "
    "span the stage covers.\n"
    "\n"
    "n_fields is the load-bearing part and 0 means the stage does not run. A\n"
    "stage that inherited \"everything before me\" instead of declaring its\n"
    "cover is the representation that cannot express a CCSDS CADU — see\n"
    "`wfm/wfm_frame.h`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "kind : int, default 0\n"
    "    stage kind: a dp_wfm_stage_kind_t value (0=crc16…5=bch), or a\n"
    "    caller's own from `DP_WFM_STAGE_USER` (0x1000) up, whose kernel\n"
    "    then has to reach the assembler through its ops table.\n"
    "first_field : int, default 0\n"
    "    First field covered.\n"
    "n_fields : int, default 0\n"
    "    Fields covered; 0 = the stage does not run.\n"
    "depth : int, default 0\n"
    "    Interleaving depth, for an outer code.\n"
    "emit_num : int, default 0\n"
    "    Expansion numerator for a stage that emits a NEW stream; 0 when the\n"
    "    stage stays inside the frame.\n"
    "emit_den : int, default 0\n"
    "    Expansion denominator.\n"
    "unit_bits : int, default 0\n"
    "    INTERLEAVE only: bits per interleaved unit; 0 reads as 1. Match it\n"
    "    to the outer code's symbol — permuting octets is what spreads a\n"
    "    burst across the codewords of a code over GF(256), and permuting\n"
    "    bits inside one spreads a burst within a symbol that is already\n"
    "    wrong.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The new stage's index, or -1 if the description is full or already\n"
    "    built. The Python binding raises `ValueError` rather than handing\n"
    "    back the -1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``cannot append a stage: the description is full or already\n"
    "    built``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> from doppler.ccsds import asm_bits\n"
    ">>> octets = np.array([(i * 29 + 5) & 0xFF for i in range(223)],\n"
    "...                   np.uint8)\n"
    ">>> d = FrameDesc()\n"
    ">>> _ = d.add_field(\"asm\", asm_bits())\n"
    ">>> _ = d.add_field(\"data\", np.unpackbits(octets))\n"
    ">>> _ = d.add_derived(\"parity\", 32 * 8)   # the outer code fills it\n"
    ">>> d.add_stage(1, first_field=1, n_fields=2, depth=1)   # RS(255,223)\n"
    "0\n"
    ">>> d.add_stage(2, first_field=1, n_fields=2)            # randomiser\n"
    "1\n"
    "\n"
    "Both start at field 1, so both skip the marker -- the cover is "
    "DECLARED,\n"
    "which is the whole reason a CADU is describable here:\n"
    "\n"
    ">>> d.build()\n"
    ">>> d.stage_first(0), d.stage_bits(0)\n"
    "(32, 2040)\n" },
  { "field_index", (PyCFunction)(void *)FrameDescObj_field_index,
    METH_VARARGS | METH_KEYWORDS,
    "field_index(name) -> int\n"
    "\n"
    "Index of the field called `name`, or -1 -- the one verb whose sentinel "
    "survives into Python, because a name that matches nothing is an ANSWER "
    "rather than a refusal. The one lookup that resolves a name, so every "
    "index-taking method keeps working and a rename can only be wrong once. "
    "An unnamed field is ANONYMOUS rather than named \"\", so the empty name "
    "matches nothing.\n"
    "\n"
    "The one lookup that resolves a name, so every index-taking entry point\n"
    "keeps working unchanged and a rename can only be wrong once. An unnamed\n"
    "field is ANONYMOUS rather than named `\"\"`, so the empty name matches\n"
    "nothing — including a field that has no name.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    the field name.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the index, or -1 on NULL or a name no field carries. This is the\n"
    "    one verb whose -1 survives into Python: a name that matches nothing\n"
    "    is an ANSWER, not a refusal, so there is nothing to raise about.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"sync\", np.array([1,0,1,0,1,0,1,1,1,1,0,0], "
    "np.uint8))\n"
    "0\n"
    ">>> d.field_index(\"sync\")\n"
    "0\n"
    ">>> d.field_index(\"absent\")\n"
    "-1\n" },
  { "name_field", (PyCFunction)(void *)FrameDescObj_name_field,
    METH_VARARGS | METH_KEYWORDS,
    "name_field(index, name) -> None\n"
    "\n"
    "Give an already-appended field a name, or clear it with \"\". Refuses a "
    "name another field already carries, because `field_index` would then "
    "answer with whichever it reached first. Refuses once the frame is "
    "built.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "index : int\n"
    "    the field to name.\n"
    "name : str\n"
    "    the new name; truncated at `DP_WFM_FRAME_NAME_MAX - 1`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``cannot name a field: the index is out of range, another field\n"
    "    already carries the name, or the frame is already built``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"\", np.array([1, 0, 1, 0], np.uint8))   # anonymous\n"
    "0\n"
    ">>> d.name_field(0, \"payload\")\n"
    ">>> d.field_index(\"payload\")\n"
    "0\n" },
  { "add_derived", (PyCFunction)(void *)FrameDescObj_add_derived,
    METH_VARARGS | METH_KEYWORDS,
    "add_derived(name, bits) -> int\n"
    "\n"
    "Append a named field a STAGE will fill -- a CRC trailer, a block of "
    "check symbols. Its producer is not named here because no stage exists "
    "yet when the field it derives is appended; `add_stage_over` wires it. "
    "Returns the new field's index; a refusal raises `ValueError`.\n"
    "\n"
    "A field with a declared length and no source: a CRC trailer, a block of\n"
    "check symbols. Its producer is wired by dp_frame_add_stage_over rather\n"
    "than named here, because no stage exists yet when the field it derives\n"
    "is appended — fields are ordered by POSITION and stages by APPLICATION.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    the field's name, or NULL for anonymous.\n"
    "bits : int\n"
    "    its length, which its stage decides and the caller states.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The new field's index, or -1 on NULL state, a built frame, a zero\n"
    "    bits, a full description (`DP_WFM_FRAME_MAX_FIELDS`) or a name\n"
    "    another field already carries.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``cannot append a derived field: the description is full or already\n"
    "    built``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"payload\", np.array([1, 0, 1, 0], np.uint8))\n"
    "0\n"
    ">>> d.add_derived(\"crc\", 16)          # a stage will fill it\n"
    "1\n" },
  { "set_count", (PyCFunction)(void *)FrameDescObj_set_count,
    METH_VARARGS | METH_KEYWORDS,
    "set_count(name, first, last, unit_bits, offset) -> None\n"
    "\n"
    "Make a field the count of others: a length in the frame itself.\n"
    "\n"
    "The field is appended first, with dp_frame_add_derived, which gives its\n"
    "width. This says what it counts, once the counted fields are there. The\n"
    "value is the bits from first to last over unit_bits, plus offset, and\n"
    "is filled in before a CRC covers it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    the field that holds the count.\n"
    "first : str\n"
    "    name of the first field counted.\n"
    "last : str\n"
    "    name of the last field counted; may equal first.\n"
    "unit_bits : int, default 1\n"
    "    bits in one unit: 8 counts octets.\n"
    "offset : int, default 0\n"
    "    added to the units: -1 for a length sent minus one.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``cannot make the field a count: a name is not in the description,\n"
    "    last comes before first, the field has bits of its own or a stage\n"
    "    fills it, or the frame is already built``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_derived(\"length\", 8)\n"
    "0\n"
    ">>> d.add_field(\"payload\", np.ones(24, np.uint8))\n"
    "1\n"
    ">>> d.set_count(\"length\", \"length\", \"payload\", unit_bits=8, "
    "offset=-1)\n"
    ">>> d.build()\n"
    ">>> d.read_field(d.bits(), \"length\")     # four octets, minus one\n"
    "3\n" },
  { "set_marker", (PyCFunction)(void *)FrameDescObj_set_marker,
    METH_VARARGS | METH_KEYWORDS,
    "set_marker(name) -> None\n"
    "\n"
    "Name the field a receiver finds the frame by.\n"
    "\n"
    "Needed only where no stage tells it. With a stage, the marker is the\n"
    "last given field ahead of what the stages cover. Without one, a\n"
    "header's given bits look like a marker too, and a reader refuses the\n"
    "description until the marker is named. Naming a second field moves the\n"
    "mark. Nothing that is sent changes.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    a field whose bits are given, and not an alternating run, which\n"
    "    looks the same two bits later.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``cannot be the marker: no field has the name, its bits are not\n"
    "    given (data, a count, a field a stage fills), it is an alternating\n"
    "    run, or the frame is already built``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc, field_bits\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"sync\", field_bits(\"0x1ACFFC1D\"))\n"
    "0\n"
    ">>> d.add_field(\"id\", np.array([0, 1, 1, 0], np.uint8))\n"
    "1\n"
    ">>> d.add_data(\"payload\", 64)\n"
    "2\n"
    ">>> d.set_marker(\"sync\")        # not the id behind it\n"
    ">>> d.build()\n" },
  { "set_fixed", (PyCFunction)(void *)FrameDescObj_set_fixed,
    METH_VARARGS | METH_KEYWORDS,
    "set_fixed(name) -> None\n"
    "\n"
    "Say that a field holds the described bits in every frame.\n"
    "\n"
    "For a receiver: a start with other bits there is no frame. Mark a\n"
    "version or a spare field so. Do not mark an identifier or a sequence\n"
    "number, although the description gives bits for them as well: the next\n"
    "frame has others, and would be thrown away. Nothing is checked unless\n"
    "it is said here, and nothing that is sent changes.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    a field whose bits are given.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``cannot mark the field as fixed: no field has the name, its bits\n"
    "    are not given (data, a count, a field a stage fills), or the frame\n"
    "    is already built``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"version\", np.zeros(2, np.uint8))\n"
    "0\n"
    ">>> d.add_data(\"payload\", 64)\n"
    "1\n"
    ">>> d.set_fixed(\"version\")\n"
    ">>> d.build()\n" },
  { "add_data", (PyCFunction)(void *)FrameDescObj_add_data,
    METH_VARARGS | METH_KEYWORDS,
    "add_data(name, len) -> int\n"
    "\n"
    "Append a named DATA field: len bits a data source fills, one chunk\n"
    "per frame. Returns its index; -1 in C, `ValueError` from Python.\n"
    "\n"
    "The object spelling of the Field text `data:LEN`, and the same field: a\n"
    "DP_WFM_SEQ_DATA sequence of length len, which is exactly what\n"
    "`dp_wfm_field_parse(\"data:LEN\")` produces for a scene's or the CLI's\n"
    "frame. The description knows the field's length and never its bits: a\n"
    "transmitter draws them from its data source at each frame (a source's\n"
    "`data=`), and a CRC or outer code covering the field covers that\n"
    "frame's chunk. It is a method rather than Field text in\n"
    "dp_frame_add_field because an object takes bits, and a data field has\n"
    "none (docs/design/frames.md, \"Fields\").\n"
    "\n"
    "A frame draws from one data source, so a description carries at most\n"
    "one data field; a second is refused where geometry is judged, by the\n"
    "layout, as it is for every other face.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "name : str\n"
    "    The field's name, or NULL/\"\" for anonymous; a name another field\n"
    "    carries is refused.\n"
    "len : int\n"
    "    Bits per frame, `LEN` in `data:LEN`: from 1 to\n"
    "    DP_WFM_FIELD_MAX_BITS, the bound the Field grammar puts on the text\n"
    "    form.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The new field's index, or -1 if len is out of range, the\n"
    "    description is full or already built, or the name is taken.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``cannot append a data field: len is 0 or past the Field grammar's\n"
    "    bound (DP_WFM_FIELD_MAX_BITS), or the description is full, already\n"
    "    built, or already carries the name``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc, STAGE_CRC16, Segment, Composer\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"sync\", np.array([1, 1, 1, 0, 0, 1, 0], np.uint8))\n"
    "0\n"
    ">>> d.add_data(\"payload\", 8)          # 8 bits of the data source a "
    "frame\n"
    "1\n"
    ">>> d.add_derived(\"crc\", 16)\n"
    "2\n"
    ">>> d.add_stage_over(STAGE_CRC16, \"payload\", \"crc\")\n"
    "0\n"
    ">>> seg = Segment(type=\"bits\", sps=1, modulation=\"bpsk\", frame=d,\n"
    "...               data=np.unpackbits(np.array([0xA5, 0x3C], np.uint8)))\n"
    ">>> len(Composer([seg]).compose())    # two frames of 7 + 8 + 16 bits\n"
    "62\n" },
  { "add_stage_over", (PyCFunction)(void *)FrameDescObj_add_stage_over,
    METH_VARARGS | METH_KEYWORDS,
    "add_stage_over(kind, first, last, depth, unit_bits, emit_num, emit_den) "
    "-> int\n"
    "\n"
    "Append a stage covering `[first .. last]` BY NAME -- "
    "`add_stage_over(STAGE_CRC16, \"payload\", \"crc\")` says what three "
    "integers used to. It wires a derived field's producer for you, which "
    "applies the invariant the layout already enforces: a field with a "
    "declared length and no source sitting at the end of a cover has exactly "
    "one possible producer. `kind` is a stage kind, as for `add_stage`. "
    "Returns the new stage's index; a refusal raises `ValueError`.\n"
    "\n"
    "The cover is the load-bearing part of the representation and this is\n"
    "the form that reads. It wires a derived field's producer for you, which\n"
    "applies the invariant the layout already enforces rather than adding\n"
    "one.\n"
    "\n"
    "A convolutional code covers the whole frame, and sends more than it\n"
    "takes:\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "kind : int\n"
    "    a stage kind — `doppler.wfm.STAGE_CRC16` and its siblings, or a\n"
    "    caller's own from `STAGE_USER` up.\n"
    "first : str\n"
    "    name of the first field covered.\n"
    "last : str\n"
    "    name of the last field covered; may equal first.\n"
    "depth : int, default 0\n"
    "    RS / interleave depth; 0 when unused.\n"
    "unit_bits : int, default 0\n"
    "    interleave unit; 0 reads as 1.\n"
    "emit_num : int, default 0\n"
    "    with emit_den, the bits a convolutional stage sends for each bit it\n"
    "    takes: 2 and 1 for rate 1/2. 0 and 0 when unused.\n"
    "emit_den : int, default 0\n"
    "    see emit_num.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the new stage's index, or -1 on NULL, a full description, a name\n"
    "    neither field carries, last before first, or once built. The Python\n"
    "    binding raises `ValueError` rather than handing back the -1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    ``cannot append a stage: the description is full, already built, or\n"
    "    names a field the description does not carry (and `last` must not\n"
    "    precede `first`)``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"payload\", np.array([0, 1, 1, 0, 1, 0, 0, 1], "
    "np.uint8))\n"
    "0\n"
    ">>> d.add_derived(\"crc\", 16)\n"
    "1\n"
    ">>> d.add_stage_over(0, \"payload\", \"crc\")   # 0 = crc16\n"
    "0\n"
    ">>> d.build()\n"
    ">>> d.crc_ok(d.bits())                # its own bits are its own truth\n"
    "1\n"
    "\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc, STAGE_CONV\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"sync\", np.array([1, 1, 1, 0, 0, 1, 0, 1], np.uint8))\n"
    "0\n"
    ">>> d.add_field(\"payload\", np.array([0, 1, 1, 0, 1, 0, 0, 1], "
    "np.uint8))\n"
    "1\n"
    ">>> d.add_stage_over(STAGE_CONV, \"sync\", \"payload\", emit_num=2, "
    "emit_den=1)\n"
    "0\n"
    ">>> d.build()\n"
    ">>> d.nbits                           # 16 bits in, 32 symbols out\n"
    "32\n" },
  { "build", (PyCFunction)FrameDescObj_build, METH_NOARGS,
    "build() -> None\n"
    "\n"
    "Lay out and materialise a description. Where a description is checked: "
    "one that cannot produce its own bits is not a frame. Separate from the "
    "constructor only because the description arrives over several calls and "
    "there is no earlier moment at which it is complete. A description with a "
    "data field builds too, laid out from its lengths with its stages proved "
    "runnable over a discarded chunk: it has no single frame, so bits() "
    "refuses, while deframe() and check() work. Raises if it is empty, "
    "unbuildable, names a stage no kernel here covers, or was already built.\n"
    "\n"
    "The point at which a description is checked, which for dp_frame_create\n"
    "happens inside the constructor: a description that cannot produce its\n"
    "own bits is not a frame. It is separate here only because the\n"
    "description arrives over several calls and there is no earlier moment\n"
    "at which it is complete.\n"
    "\n"
    "The CRC, the outer code, the randomiser and the inner code are all\n"
    "runnable: `ccsds_tm` has no Python binding and is not getting one, so\n"
    "this object is where a caller meets them. A stage naming a kernel\n"
    "nothing here carries is refused rather than skipped, because a stage\n"
    "that quietly did not run produces a frame that still assembles and\n"
    "syncs to nothing.\n"
    "\n"
    "A description with a data field (dp_frame_add_data) builds too: the\n"
    "field has no bits until a source draws them, so the description is laid\n"
    "out from its lengths and its stages are proved runnable over a chunk\n"
    "that is thrown away. It then has no single frame, so dp_frame_bits\n"
    "writes none and dp_frame_desc_bits refuses, while dp_frame_deframe and\n"
    "dp_frame_check work as for any other -- a receiver needs the data\n"
    "field's length and nothing else.\n"
    "\n"
    "The inner encoder starts from the all-zero register on every build: a\n"
    "description describes ONE frame. A stream of CADUs sharing one register\n"
    "is a transmitter's job, and in C it hands its encoder to\n"
    "`dp_ccsds_tm_frame_ops`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``cannot build: the description is empty, unbuildable, names a\n"
    "    stage no kernel here covers, or was already built``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.nbits                     # 13 + 16 + 16, laid out by build()\n"
    "45\n"
    "\n"
    "A description that cannot produce bits is not a frame, and is refused\n"
    "rather than half-built:\n"
    "\n"
    ">>> FrameDesc().build()\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: cannot build: the description is empty, unbuildable, ...\n" },
  { "deframe", (PyCFunction)(void *)FrameDescObj_deframe,
    METH_VARARGS | METH_KEYWORDS,
    "deframe(rx_bits, out) -> ndarray\n"
    "\n"
    "Undo the description's stages over a received frame and hand back the "
    "CORRECTED bits — the layer a receiver stops short of (doppler#1022).\n"
    "\n"
    "The receive counterpart of building one, and the layer a receiver stops\n"
    "short of: `DsssBurstReceiver` and friends hand back hard and soft\n"
    "decisions for a frame's symbols and make no claim about what they mean,\n"
    "because knowing that needs a description — this one (doppler#1022).\n"
    "\n"
    "Returns the frame with every reversible stage undone, in place order: a\n"
    "randomiser XORed back, an outer code's repairs APPLIED, a CRC checked.\n"
    "The payload is then a slice, at dp_frame_field_off of the payload field\n"
    "— which is the caller's arithmetic because a description does not\n"
    "privilege one field over another.\n"
    "\n"
    "The verdict comes back as read-backs (`ok`, `units`, `checked`,\n"
    "`symbols`), not as a return value, since the return is the bits. Read\n"
    "them exactly as dp_frame_check_t's, including the distinction that\n"
    "matters most: `units == 0` says nothing in the description verifies the\n"
    "frame, which is a different fact from a check that failed.\n"
    "\n"
    "A stage with no `undo` kernel — a convolutional inner code, which a\n"
    "receiver cannot even frame-sync through — is reported as not checked\n"
    "rather than as passed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Received bits, `frame_bits` of them; treated as a capture and never\n"
    "    modified.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Receives the corrected frame.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written — the frame's length — or 0 if the description is\n"
    "    empty or either buffer is too small.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import Frame\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], dtype=np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], "
    "dtype=np.uint8)\n"
    ">>> f = Frame(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> rx = np.asarray(f.bits())          # a clean capture of its own "
    "frame\n"
    ">>> got = np.asarray(f.deframe(rx))\n"
    ">>> f.rx_ok, f.rx_units, f.rx_checked  # one CRC, and it passed\n"
    "(1, 1, 1)\n"
    ">>> off = f.field_off(f.field_index(\"payload\"))   # a SLICE\n"
    ">>> bool(np.array_equal(got[off:off + 16], payload))\n"
    "True\n"
    ">>> rx[off] ^= 1                       # one bit flipped in flight\n"
    ">>> _ = f.deframe(rx)\n"
    ">>> f.rx_ok, f.rx_units                # the check notices\n"
    "(0, 1)\n" },
  { "deframe_max_out", (PyCFunction)FrameDescObj_deframe_max_out, METH_VARARGS,
    "deframe_max_out(rx_bits_len) -> int\n"
    "\n"
    "Max bits dp_frame_deframe() writes: the frame's own length.\n"
    "\n"
    "Size a `deframe()` buffer with this. The bound is the DESCRIPTION's,\n"
    "not the input's: a frame is as long as its fields say, so how many bits\n"
    "were received does not change how many come back.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits_len : int\n"
    "    How many bits are on offer. Ignored, for the reason above; it is in\n"
    "    the signature because the binding's capacity call passes the\n"
    "    input's length.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The frame's length in bits, or 0 for an empty description.\n" },
  { "read_field", (PyCFunction)(void *)FrameDescObj_read_field,
    METH_VARARGS | METH_KEYWORDS,
    "read_field(rx_bits, name) -> int\n"
    "\n"
    "A named field's received value as an int, most significant bit first -- "
    "the order the assembler writes a field in, so a field reads back as the "
    "integer whose bits it was given. Read from `rx_bits` at the place the "
    "description gives the field; a derived field (a CRC trailer) reads as "
    "received, not recomputed, and the read checks nothing, so a header is "
    "readable on a frame whose CRC failed. `rx_bits` are in the frame's "
    "layout, the bits `check()` and `crc_ok()` read: for a coded frame, after "
    "the Viterbi. Refused for a field longer than 63 bits (read it with "
    "`read_field_bits`), a name the description lacks, or `rx_bits` shorter "
    "than the frame.\n"
    "\n"
    "Read from rx_bits at the place the description gives the field, most\n"
    "significant bit first, so a field reads back as the integer its bits\n"
    "were given. A derived field reads as received; the read checks nothing.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    received bits, one per byte.\n"
    "name : str\n"
    "    the field's name.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the value, or -1 with why set: no such field, a field longer than\n"
    "    64 bits or a 64-bit one with its top bit set (read it with\n"
    "    dp_frame_read_field_bits()), or too few bits.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    the reason the C call gives, or ``read_field failed``, with the\n"
    "    return code appended (gh-869), when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"scid\", np.array([0, 0, 0, 0, 1, 0, 1, 0, 1, 0], "
    "np.uint8))\n"
    "0\n"
    ">>> d.build()\n"
    ">>> d.read_field(d.bits(), \"scid\")\n"
    "42\n" },
  { "read_field_bits", (PyCFunction)(void *)FrameDescObj_read_field_bits,
    METH_VARARGS | METH_KEYWORDS,
    "read_field_bits(rx_bits, name, out) -> ndarray\n"
    "\n"
    "A named field's received bits, one per element, for a field of any "
    "length: `read_field`'s read, unpacked.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    received bits, one per byte.\n"
    "name : str\n"
    "    the field's name.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    receives the field's bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    the field's length in bits, or 0 with why set on\n"
    "    dp_frame_read_field()'s refusals, bar the 64-bit limit.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or\n"
    "    ``read_field_bits failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc()\n"
    ">>> d.add_field(\"vcid\", np.array([0, 0, 0, 0, 0, 1], np.uint8))\n"
    "0\n"
    ">>> rx = np.array([0, 0, 0, 0, 0, 1], np.uint8)\n"
    ">>> d.read_field_bits(rx, \"vcid\").tolist()       # before build() or "
    "after\n"
    "[0, 0, 0, 0, 0, 1]\n" },
  { "read_field_bits_max_out",
    (PyCFunction)FrameDescObj_read_field_bits_max_out, METH_VARARGS,
    "read_field_bits_max_out(rx_bits_len) -> int\n"
    "\n"
    "Capacity dp_frame_read_field_bits() needs: the frame's bits, since a\n"
    "field is at most the whole frame.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits_len : int\n"
    "    how many bits will be read from; at least the frame's.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    the frame's length in bits; before dp_frame_build(), "
    "rx_bits_len.\n" },
  { "check", (PyCFunction)(void *)FrameDescObj_check,
    METH_VARARGS | METH_KEYWORDS,
    "check(rx_bits) -> FrameCheck record (passed, stages, checked, units, ok, "
    "corrected, symbols)\n"
    "\n"
    "Undo the description's stages over a received frame and report what was "
    "found -- the receive mirror of `bits()`, reading the same description, "
    "so a transmitter and a receiver holding the same `Frame` cannot disagree "
    "about which stage covered what. This is the truth-free frame error rate "
    "on a CODED link: it needs no payload truth, so it works on a real "
    "capture, and an outer code is a strictly better detector than a CRC "
    "because it reports how much repair it took rather than one bit of "
    "right-or-wrong. `checked` is smaller than `stages` when the description "
    "names a stage the receiver does not reverse here -- the inner code is "
    "the case, being undone before frame synchronisation -- and such a stage "
    "is reported as not checked, never as passed.\n"
    "\n"
    "The receive mirror of dp_frame_bits, reading the same description — so\n"
    "a transmitter and a receiver holding the same `Frame` cannot disagree\n"
    "about which stage covered what.\n"
    "\n"
    "**This is the truth-free frame error rate on a coded link.** It needs\n"
    "the description and the received bits and no payload truth at all, so\n"
    "it works on a real capture, and unlike a self-referenced EVM it still\n"
    "catches a false lock.\n"
    "\n"
    "checked is smaller than stages when the description names a stage the\n"
    "receiver does not reverse here — the inner code is the case, since it\n"
    "is undone before frame synchronisation and a frame checker never sees\n"
    "channel symbols. Such a stage is reported as not checked, never as\n"
    "passed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "rx_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Received bits, one per byte. Copied, not modified.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "FrameCheck\n"
    "    The outcome. passed is 0 and units is 0 when nothing in the\n"
    "    description verifies the frame — \"carries no check\" is not \"the\n"
    "    check passed\", and an FER conflating them would score every\n"
    "    unprotected frame as perfect. A randomizer or an interleaver is\n"
    "    undone and counted in checked, and verifies nothing.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> r = d.check(d.bits(1))\n"
    ">>> r.passed, r.ok, r.units\n"
    "(1, 1, 1)\n"
    "\n"
    "Flip a bit the CRC covers and the verdict turns over:\n"
    "\n"
    ">>> rx = np.asarray(d.bits(1)).copy()\n"
    ">>> rx[d.field_off(d.field_index(\"payload\"))] ^= 1\n"
    ">>> d.check(rx).passed\n"
    "0\n"
    "\n"
    "Carrying no check is NOT passing one -- both are reported, separately:\n"
    "\n"
    ">>> n = FrameDesc(sync=sync, payload=payload, crc=\"none\")\n"
    ">>> n.build()\n"
    ">>> c = n.check(n.bits(1))\n"
    ">>> c.passed, c.units\n"
    "(0, 0)\n" },
  { "n_fields", (PyCFunction)FrameDescObj_n_fields, METH_NOARGS,
    "n_fields() -> int\n"
    "\n"
    "Fields in the description. A `Frame` counts only the fields it was given "
    "-- `Frame(sync=..., payload=..., crc=\"crc16\")` is 3 -- so read a field "
    "by name with `field_index`, not by position.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    How many fields the description carries.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.n_fields()          # sync, payload, crc -- no preamble was given\n"
    "3\n" },
  { "n_stages", (PyCFunction)FrameDescObj_n_stages, METH_NOARGS,
    "n_stages() -> int\n"
    "\n"
    "Stages in the description.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    How many stages the description carries.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.n_stages()         # the CRC is a stage like any other\n"
    "1\n" },
  { "field_off", (PyCFunction)(void *)FrameDescObj_field_off,
    METH_VARARGS | METH_KEYWORDS,
    "field_off(i) -> int\n"
    "\n"
    "Bit offset of field `i`, or 0 if there is no such field.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    Field index.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Bits from the start of the frame.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.field_off(0), d.field_off(1), d.field_off(2)\n"
    "(0, 13, 29)\n"
    "\n"
    "An absent field has no index: no preamble was given, so field 0 is the\n"
    "sync word. Ask for a field by name rather than by position, and an "
    "index\n"
    "past the end is 0.\n"
    "\n"
    ">>> d.field_off(d.field_index(\"crc\")), d.field_off(7)\n"
    "(29, 0)\n" },
  { "field_bits", (PyCFunction)(void *)FrameDescObj_field_bits,
    METH_VARARGS | METH_KEYWORDS,
    "field_bits(i) -> int\n"
    "\n"
    "Bits in field `i`, or 0 if there is no such field.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    Field index.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The field's length in bits.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.field_bits(0), d.field_bits(1), d.field_bits(2)\n"
    "(13, 16, 16)\n" },
  { "stage_first", (PyCFunction)(void *)FrameDescObj_stage_first,
    METH_VARARGS | METH_KEYWORDS,
    "stage_first(i) -> int\n"
    "\n"
    "First frame bit stage `i` covers; 0 for a stage that did not run.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    Stage index.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Bits from the start of the frame.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.stage_first(0)     # the CRC starts at the payload, not at bit 0\n"
    "13\n" },
  { "stage_bits", (PyCFunction)(void *)FrameDescObj_stage_bits,
    METH_VARARGS | METH_KEYWORDS,
    "stage_bits(i) -> int\n"
    "\n"
    "Bits stage `i` covers; 0 for a stage that did not run -- which is how an "
    "optional stage is spelled, and why `first` is 0 there too.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "i : int\n"
    "    Stage index.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The covered span, in bits.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d = FrameDesc(sync=sync, payload=payload, crc=\"crc16\")\n"
    ">>> d.build()\n"
    ">>> d.stage_bits(0)      # payload+CRC: what crc16 covered\n"
    "32\n" },
  { "bits", (PyCFunction)(void *)FrameDescObj_bits,
    METH_VARARGS | METH_KEYWORDS,
    "bits(count=1, out=None) -> ndarray\n"
    "\n"
    "Materialise n consecutive frames, or say why there are none.\n"
    "\n"
    "dp_frame_bits for a description being built: it writes the same bits,\n"
    "and where that returns 0 because there is no frame to repeat, this\n"
    "refuses with a reason. A frame with an open data field has no bits of\n"
    "its own; the source that sends it gives each frame its data.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Output, one bit per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written, or SIZE_MAX with why set for a description not built\n"
    "    or with an open data field.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is the reason the C call gives, or\n"
    "    ``bits failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc\n"
    ">>> d = FrameDesc(sync=np.array([1, 0, 1, 1], np.uint8))\n"
    ">>> d.build()\n"
    ">>> d.bits(2).tolist()       # counts FRAMES, tiled the way a capture "
    "is\n"
    "[1, 0, 1, 1, 1, 0, 1, 1]\n"
    ">>> d = FrameDesc(sync=np.array([1, 0, 1, 1], np.uint8))\n"
    ">>> d.add_data(\"data\", 8)\n"
    "2\n"
    ">>> d.build()\n"
    ">>> d.bits()\n"
    "Traceback (most recent call last):\n"
    "...\n"
    "ValueError: the frame has a data field: give its data to the source, "
    "data=\n" },
  { "bits_max_out", (PyCFunction)FrameDescObj_bits_max_out, METH_VARARGS,
    "bits_max_out(n) -> int\n"
    "\n"
    "Bits dp_frame_bits will write for n frames — `n * nbits`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Frame repetitions.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `n * nbits`, the output capacity in bits (one per byte) that\n"
    "    dp_frame_bits() needs; 0 for a NULL state or an unbuilt\n"
    "    description.\n" },
  { "destroy", (PyCFunction)FrameDescObj_destroy, METH_NOARGS,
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
  { "__enter__", (PyCFunction)FrameDescObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a FrameDesc be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "FrameDesc\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)FrameDescObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the FrameDesc.\n"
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

static PyTypeObject FrameDescObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.FrameDesc",
  .tp_basicsize                           = sizeof (FrameDescObject),
  .tp_dealloc                             = (destructor)FrameDescObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "The same frame, DEFERRED — a description a caller can extend.\n"
    "\n"
    "Every argument dp_frame_create takes, and the flavor is what it does "
    "with\n"
    "them: this one stops before materialising, so the fields are a STARTING\n"
    "POINT rather than a finished frame. Append with dp_frame_add_field,\n"
    "dp_frame_add_derived and dp_frame_add_stage_over, then dp_frame_build. "
    "Omit\n"
    "all three fields to begin from nothing.\n"
    "\n"
    "That is what makes a frame doppler has never heard of describable — a "
    "CCSDS\n"
    "CADU among them — without a constructor argument per field of a fixed "
    "list:\n"
    "appending is how a fifth field is added without a signature change.\n"
    "\n"
    "It is also what makes the CCSDS coding reachable from Python at all.\n"
    "`ccsds_tm` has no binding and is not getting one, so a caller meets the\n"
    "outer code, the randomiser and the inner code by DESCRIBING a CADU "
    "rather\n"
    "than through a CCSDS entry point added here.\n"
    "\n"
    "An empty description is legal here and refused by dp_frame_create, and "
    "the\n"
    "difference is where completeness can be judged: that constructor's\n"
    "description is complete when it returns, and this one is not complete "
    "until\n"
    "dp_frame_build is called.\n"
    "\n"
    "Read either one through dp_frame_field_index and the indexed accessors\n"
    "beside it, dp_frame_field_off and its siblings.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "preamble : NDArray[np.uint8], default None\n"
    "    Preamble bits, one per element, each 0 or 1. Omitted, there is no\n"
    "    preamble. A repeated preamble is repeated in its bits:\n"
    "    `field_bits(\"pn:31:5*4\")`.\n"
    "sync : NDArray[np.uint8], default None\n"
    "    Sync-word bits, one per element, each 0 or 1. Omitted, the frame is\n"
    "    unsynced.\n"
    "payload : NDArray[np.uint8], default None\n"
    "    Payload bits, one per element, each 0 or 1. Omitted, the frame "
    "carries\n"
    "    none.\n"
    "crc : Literal[\"none\", \"crc16\"], default \"none\"\n"
    "    `crc16` covers the payload with a CRC-16; `none` adds no check.\n"
    "    One of ``\"none\"``, ``\"crc16\"``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``frame geometry is\n"
    "    empty, or a field holds an element that is not a bit (0 or 1)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import FrameDesc, STAGE_CRC16\n"
    ">>> d = FrameDesc()                             # begin from nothing\n"
    ">>> sync = np.array([1,1,1,1,1,0,0,1,1,0,1,0,1], np.uint8)  # Barker-13\n"
    ">>> payload = np.array([0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1], np.uint8)\n"
    ">>> d.add_field(\"sync\", sync)                   # returns its index\n"
    "0\n"
    ">>> d.add_field(\"payload\", payload)\n"
    "1\n"
    ">>> d.add_derived(\"crc\", 16)                    # a stage will fill "
    "it\n"
    "2\n"
    ">>> d.add_stage_over(STAGE_CRC16, \"payload\", \"crc\")\n"
    "0\n"
    ">>> d.build()\n"
    ">>> d.nbits                                     # 13 + 16 + 16\n"
    "45\n"
    ">>> d.crc_ok(d.bits())        # its own bits are its own truth\n"
    "1\n",
  .tp_methods = FrameDescObj_methods,
  .tp_getset  = FrameDesc_getset,
  .tp_new     = FrameDescObj_new,
  .tp_init    = (initproc)FrameDescObj_init,
};
