/* jm:generated cellular_ext_cellular.c */
/*
 * cellular_ext_cellular.c — Downlink type for the cellular module.
 *
 * Included by cellular_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in cellular_ext_cellular_extra.c.
 * Do NOT compile this file directly — only cellular_ext.c is compiled.
 */
/* ======================================================== */
/* DownlinkObject — wraps dp_cellular_state_t *       */
/* ======================================================== */

#include "doppler/cellular/cellular_core.h"

typedef struct
{
  PyObject_HEAD dp_cellular_state_t *handle;
} DownlinkObject;

static void
DownlinkObj_dealloc (DownlinkObject *self)
{
  if (self->handle)
    dp_cellular_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DownlinkObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DownlinkObject *self = (DownlinkObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DownlinkObj_init (DownlinkObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "standard",        "n_rb",   "cell_id", "constellation", "n_fft",
          "control_symbols", "window", NULL };
  const char *standard_str        = "lte";
  long long   n_rb_raw            = 0;
  long long   cell_id_raw         = 0;
  const char *constellation_str   = "qam64";
  long long   n_fft_raw           = 0;
  long long   control_symbols_raw = 0;
  long long   window_raw          = 0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|sLLsLLL", kwlist,
                                    &standard_str, &n_rb_raw, &cell_id_raw,
                                    &constellation_str, &n_fft_raw,
                                    &control_symbols_raw, &window_raw))
    return -1;
  int standard = 0;
  if (strcmp (standard_str, "lte") == 0)
    standard = 0;
  else if (strcmp (standard_str, "nr") == 0)
    standard = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "standard must be one of \"lte\", \"nr\", got '%s'",
                    standard_str);
      return -1;
    }
  if (n_rb_raw < 0 || n_rb_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_rb: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_rb_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t n_rb = (uint32_t)n_rb_raw;
  if (cell_id_raw < 0 || cell_id_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "cell_id: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)cell_id_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t cell_id       = (uint32_t)cell_id_raw;
  int      constellation = 0;
  if (strcmp (constellation_str, "qpsk") == 0)
    constellation = 0;
  else if (strcmp (constellation_str, "qam16") == 0)
    constellation = 1;
  else if (strcmp (constellation_str, "qam64") == 0)
    constellation = 2;
  else if (strcmp (constellation_str, "qam256") == 0)
    constellation = 3;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "constellation must be one of \"qpsk\", \"qam16\", "
                    "\"qam64\", \"qam256\", got '%s'",
                    constellation_str);
      return -1;
    }
  if (n_fft_raw < 0 || n_fft_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_fft: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_fft_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t n_fft = (uint32_t)n_fft_raw;
  if (control_symbols_raw < 0 || control_symbols_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "control_symbols: %lld is out of range for uint32_t [%lld, %lld]",
          (long long)control_symbols_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t control_symbols = (uint32_t)control_symbols_raw;
  if (window_raw < 0 || window_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "window: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)window_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t    window = (uint32_t)window_raw;
  const char *_why   = NULL;
  self->handle = dp_cellular_create (standard, n_rb, cell_id, constellation,
                                     n_fft, control_symbols, window, &_why);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "the Downlink is refused");
      return -1;
    }
  return 0;
}

static PyObject *
DownlinkObj_reset (DownlinkObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  dp_cellular_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DownlinkObj_points_max_out (DownlinkObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  Py_ssize_t n_in = 0;
  if (!PyArg_ParseTuple (args, "n", &n_in))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_cellular_points_max_out (self->handle, (size_t)n_in));
}

static PyObject *
DownlinkObj_points (DownlinkObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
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
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
          return NULL;
        }
      size_t _omax    = dp_cellular_points_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
          return NULL;
        }
      const char *_why = NULL;
      int64_t     _rc  = dp_cellular_points (
          self->handle, (const uint8_t *)PyArray_DATA (in_arr), (size_t)n,
          (float _Complex *)PyArray_DATA (out_arr), _cap, &_why);
      Py_DECREF (in_arr);
      if (_rc < 0)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                          "the payload is not data_bits bits of 0 and 1",
                          (long long)_rc);
          return NULL;
        }
      size_t n_out = (size_t)_rc;
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Downlink.points: wrote %zu elements into a buffer of %zu",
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
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_cellular_points_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Downlink.points: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  int64_t     _rc = dp_cellular_points (self->handle,
                                        (const uint8_t *)PyArray_DATA (in_arr),
                                        (size_t)n, _d0, _cap, &_why);
  Py_DECREF (in_arr);
  if (_rc < 0)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                      "the payload is not data_bits bits of 0 and 1",
                      (long long)_rc);
      return NULL;
    }
  size_t n_out = (size_t)_rc;
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Downlink.points: wrote %zu elements into a buffer of %zu",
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
DownlinkObj_frame_max_out (DownlinkObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  Py_ssize_t n_in = 0;
  if (!PyArg_ParseTuple (args, "n", &n_in))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_cellular_frame_max_out (self->handle, (size_t)n_in));
}

static PyObject *
DownlinkObj_frame (DownlinkObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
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
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
          return NULL;
        }
      size_t _omax    = dp_cellular_frame_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
          return NULL;
        }
      const char *_why = NULL;
      int64_t     _rc  = dp_cellular_frame (
          self->handle, (const uint8_t *)PyArray_DATA (in_arr), (size_t)n,
          (float _Complex *)PyArray_DATA (out_arr), _cap, &_why);
      Py_DECREF (in_arr);
      if (_rc < 0)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                          "the payload is not data_bits bits of 0 and 1",
                          (long long)_rc);
          return NULL;
        }
      size_t n_out = (size_t)_rc;
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Downlink.frame: wrote %zu elements into a buffer of %zu",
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
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_cellular_frame_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Downlink.frame: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  const char *_why = NULL;
  int64_t     _rc  = dp_cellular_frame (self->handle,
                                        (const uint8_t *)PyArray_DATA (in_arr),
                                        (size_t)n, _d0, _cap, &_why);
  Py_DECREF (in_arr);
  if (_rc < 0)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                      "the payload is not data_bits bits of 0 and 1",
                      (long long)_rc);
      return NULL;
    }
  size_t n_out = (size_t)_rc;
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Downlink.frame: wrote %zu elements into a buffer of %zu",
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
Downlink_getprop_data_bits (DownlinkObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->data_bits);
}
static PyObject *
Downlink_getprop_frame_len (DownlinkObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->frame_len);
}
static PyObject *
Downlink_getprop_fs (DownlinkObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->fs);
}
static PyObject *
Downlink_getprop_n_rb (DownlinkObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong ((unsigned long)self->handle->n_rb);
}
static PyObject *
Downlink_getprop_n_fft (DownlinkObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong ((unsigned long)self->handle->n_fft);
}
static PyObject *
Downlink_getprop_control_symbols (DownlinkObject *self,
                                  void           *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)self->handle->control_symbols);
}
static PyObject *
Downlink_getprop_n_points (DownlinkObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Downlink is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->n_points);
}

static PyGetSetDef Downlink_getset[] = {
  { "data_bits", (getter)Downlink_getprop_data_bits, NULL,
    "Payload bits a radio frame takes: every resource element that is not a "
    "reference or sync signal, at the constellation's bits, and stand-ins at "
    "QPSK's 2.\n",
    NULL },
  { "frame_len", (getter)Downlink_getprop_frame_len, NULL,
    "Samples in a radio frame, `fs * 10 ms`.\n", NULL },
  { "fs", (getter)Downlink_getprop_fs, NULL,
    "The sample rate in Hz, `n_fft * 15 kHz`.\n", NULL },
  { "n_rb", (getter)Downlink_getprop_n_rb, NULL,
    "Resource blocks, the default resolved: 100 for LTE and 106 for NR when 0 "
    "was given.\n",
    NULL },
  { "n_fft", (getter)Downlink_getprop_n_fft, NULL,
    "The transform length, the default resolved: the smallest power of two, "
    "at least 128, that holds the occupied subcarriers when 0 was given.\n",
    NULL },
  { "control_symbols", (getter)Downlink_getprop_control_symbols, NULL,
    "The control region's OFDM symbols, the default resolved: LTE's 2 or NR's "
    "1 when 0 was given.\n",
    NULL },
  { "n_points", (getter)Downlink_getprop_n_points, NULL,
    "Points a radio frame takes, the length `points` returns: the payload and "
    "stand-in resource elements.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
DownlinkObj_destroy (DownlinkObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_cellular_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DownlinkObj_enter (DownlinkObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DownlinkObj_exit (DownlinkObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_cellular_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef DownlinkObj_methods[] = {
  { "reset", (PyCFunction)DownlinkObj_reset, METH_NOARGS,
    "Nothing to reset: a Downlink holds no running state. Each\n"
    "dp_cellular_frame() starts its Ofdm at the frame's first symbol.\n" },

  { "points", (PyCFunction)(void *)DownlinkObj_points,
    METH_VARARGS | METH_KEYWORDS,
    "points(x, out) -> ndarray\n"
    "\n"
    "A radio frame's points in the order its layout takes them, symbol by "
    "symbol and by ascending subcarrier, fixed entries excluded: the points "
    "`Ofdm` modulates. From `data_bits` payload bits, one an element. Refuses "
    "with `ValueError` naming why.\n"
    "\n"
    "Symbol by symbol, by ascending subcarrier, every element that is not\n"
    "fixed: a payload element maps `bits` payload bits by 3GPP's mapper at\n"
    "`constellation`, a stand-in 2 bits as QPSK. Fixed entries are the\n"
    "modulator's and are not among them. These are exactly the points\n"
    "dp_ofdm_modulate() takes to render the frame through this object's\n"
    "layout.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    `data_bits` payload bits, one an element, each 0 or 1.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Receives `n_points` points.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    `n_points`, or -1 on a refusal: n_in is not `data_bits`, a bit is\n"
    "    not 0 or 1, or max_out is short.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    the reason the C call gives, or ``the payload is not data_bits bits\n"
    "    of 0 and 1``, with the return code appended (gh-869), when it gives\n"
    "    none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.cellular import Downlink\n"
    ">>> d = Downlink(n_rb=6, constellation=\"qpsk\")\n"
    ">>> p = d.points(np.zeros(d.data_bits, np.uint8))\n"
    ">>> len(p) * 2 == d.data_bits          # QPSK and stand-ins: 2 bits "
    "each\n"
    "True\n"
    ">>> bool(np.allclose(p, (1 + 1j) / np.sqrt(2)))   # 00 is (1 + j)/sqrt "
    "2\n"
    "True\n" },
  { "points_max_out", (PyCFunction)DownlinkObj_points_max_out, METH_VARARGS,
    "points_max_out(n_in) -> int\n"
    "\n"
    "The points dp_cellular_points() writes: `n_points`, whatever n_in\n"
    "is.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_in : int\n"
    "    Ignored: a frame's point count is the layout's.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The frame's payload and stand-in elements.\n" },
  { "frame", (PyCFunction)(void *)DownlinkObj_frame,
    METH_VARARGS | METH_KEYWORDS,
    "frame(x, out) -> ndarray\n"
    "\n"
    "A radio frame's samples, `frame_len` complex64 at `fs`, from `data_bits` "
    "payload bits (one per element). Refuses with `ValueError` naming why.\n"
    "\n"
    "Maps the bits as dp_cellular_points() does and modulates them through\n"
    "the layout from its first symbol: `frame_len` samples at `fs`, unit\n"
    "mean power over the occupied band. Each call is one frame on its own,\n"
    "so a window rises from silence at its start and the tail past its end\n"
    "is dropped. dp_cellular_frame_tail() keeps it, for frames played back\n"
    "to back.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    `data_bits` payload bits, one an element, each 0 or 1.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Receives `frame_len` samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    `frame_len`, or -1 on a refusal, as dp_cellular_points().\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a negative value. The exception message is\n"
    "    the reason the C call gives, or ``the payload is not data_bits bits\n"
    "    of 0 and 1``, with the return code appended (gh-869), when it gives\n"
    "    none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.cellular import Downlink\n"
    ">>> d = Downlink(standard=\"nr\", n_rb=24)\n"
    ">>> rng = np.random.default_rng(1)\n"
    ">>> x = d.frame(rng.integers(0, 2, d.data_bits, dtype=np.uint8))\n"
    ">>> len(x) == d.frame_len == round(d.fs / 100)\n"
    "True\n"
    ">>> round(float(np.mean(np.abs(x) ** 2)), 2)\n"
    "1.0\n" },
  { "frame_max_out", (PyCFunction)DownlinkObj_frame_max_out, METH_VARARGS,
    "frame_max_out(n_in) -> int\n"
    "\n"
    "The samples dp_cellular_frame() writes: `frame_len`, whatever n_in\n"
    "is.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_in : int\n"
    "    Ignored: a frame's length is the layout's.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `frame_len`.\n" },
  { "destroy", (PyCFunction)DownlinkObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)DownlinkObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Downlink be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Downlink\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DownlinkObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Downlink.\n"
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

static PyTypeObject DownlinkObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.cellular.Downlink",
  .tp_basicsize                           = sizeof (DownlinkObject),
  .tp_dealloc                             = (destructor)DownlinkObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a Downlink: one radio frame's layout for a standard and a cell,\n"
    "built onto its own Ofdm.\n"
    "\n"
    "Every argument has a standard default: `standard = DP_CELLULAR_LTE` and "
    "the\n"
    "zeros alone give LTE's 20 MHz carrier at 30.72 MHz.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "standard : Literal[\"lte\", \"nr\"], default \"lte\"\n"
    "    `lte` (TS 36.211) or `nr` (TS 38.211, 15 kHz, normal prefix).\n"
    "    One of ``\"lte\"``, ``\"nr\"``.\n"
    "n_rb : int, default 0\n"
    "    Resource blocks the carrier occupies: LTE 6 to 110; NR 20 to 270, "
    "from\n"
    "    the first carrier its 20-block SS/PBCH block fits. 0 (the default) "
    "is\n"
    "    the standard's 20 MHz carrier, 100 for LTE and 106 for NR.\n"
    "cell_id : int, default 0\n"
    "    N_ID^cell: LTE 0 to 503, NR 0 to 1007. Selects the reference "
    "signal's\n"
    "    sequence and shift and the primary sync signal's root.\n"
    "constellation : Literal[\"qpsk\", \"qam16\", \"qam64\", \"qam256\"], "
    "default \"qam64\"\n"
    "    The payload's constellation, the same on every resource block.\n"
    "    One of ``\"qpsk\"``, ``\"qam16\"``, ``\"qam64\"``, ``\"qam256\"``.\n"
    "n_fft : int, default 0\n"
    "    The transform length; the sample rate is `n_fft * 15 kHz`. A "
    "multiple\n"
    "    of 128 holding the occupied subcarriers. 0 (the default) is the\n"
    "    smallest power of two that holds them: 2048 (30.72 MHz) at 100 or "
    "106\n"
    "    resource blocks.\n"
    "control_symbols : int, default 0\n"
    "    OFDM symbols of control region at the start of each subframe, "
    "carried\n"
    "    as QPSK stand-ins: 1 to 3, or 2 to 4 for LTE at 10 resource blocks "
    "or\n"
    "    fewer (TS 36.211 Table 6.7-1; NR's CORESET, TS 38.211 7.3.2.2). 0 "
    "(the\n"
    "    default) is LTE's 2 or NR's 1.\n"
    "window : int, default 0\n"
    "    The cross-fade at each OFDM symbol boundary in samples, as `Ofdm`'s; "
    "no\n"
    "    longer than the shortest prefix. 0 (the default) is none.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is the reason the\n"
    "    constructor gives, or ``the Downlink is refused`` when it gives "
    "none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cellular import Downlink\n"
    ">>> d = Downlink()                      # LTE, 20 MHz\n"
    ">>> d.fs, d.frame_len, d.n_rb\n"
    "(30720000.0, 307200, 100)\n"
    ">>> Downlink(standard=\"nr\").n_rb        # NR's 20 MHz carrier\n"
    "106\n"
    ">>> Downlink(standard=\"nr\", n_rb=15)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: n_rb is 20 to 270 for nr\n",
  .tp_methods = DownlinkObj_methods,
  .tp_getset  = Downlink_getset,
  .tp_new     = DownlinkObj_new,
  .tp_init    = (initproc)DownlinkObj_init,
};
