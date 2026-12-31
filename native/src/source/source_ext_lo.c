/* jm:generated source_ext_lo.c */
/*
 * source_ext_lo.c — LO type for the source module.
 *
 * Included by source_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in source_ext_lo_extra.c.
 * Do NOT compile this file directly — only source_ext.c is compiled.
 */
/* ======================================================== */
/* LOObject — wraps dp_lo_state_t *       */
/* ======================================================== */

#include "doppler/lo/lo_core.h"

typedef struct
{
  PyObject_HEAD dp_lo_state_t *handle;
} LOObject;

static void
LOObj_dealloc (LOObject *self)
{
  if (self->handle)
    dp_lo_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
LOObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  LOObject *self = (LOObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
LOObj_init (LOObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "norm_freq", NULL };
  double       norm_freq = 0.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|d", kwlist, &norm_freq))
    return -1;
  self->handle = dp_lo_create (norm_freq);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_lo_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
LOObj_reset (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  dp_lo_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
LOObj_steps_max_out (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_lo_steps_max_out (self->handle));
}

static PyObject *
LOObj_steps (LOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_lo_steps_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_lo_steps (self->handle, (size_t)n,
                         (float _Complex *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "LO.steps: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_lo_steps_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "LO.steps: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t n_out = dp_lo_steps (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "LO.steps: wrote %zu elements into a buffer of %zu",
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
LOObj_steps_ctrl_max_out (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_lo_steps_ctrl_max_out (self->handle));
}

static PyObject *
LOObj_steps_ctrl (LOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "ctrl", "out", NULL };
  PyObject    *ctrl_obj  = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &ctrl_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *ctrl_arr
      = jm_array_arg (ctrl_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "ctrl");
  if (!ctrl_arr)
    {
      return NULL;
    }
  const double *ctrl     = (const double *)PyArray_DATA (ctrl_arr);
  size_t        ctrl_len = (size_t)PyArray_SIZE (ctrl_arr);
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
          Py_DECREF (ctrl_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (ctrl_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (ctrl_arr);
          PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_lo_steps_ctrl_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)PyArray_SIZE (ctrl_arr)
                            ? _omax
                            : ((size_t)PyArray_SIZE (ctrl_arr));
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (ctrl_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (ctrl_arr);
          PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_lo_steps_ctrl (self->handle, ctrl, ctrl_len,
                              (float _Complex *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (ctrl_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "LO.steps_ctrl: wrote %zu elements into a buffer of %zu",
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
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (ctrl_arr);
  size_t _cap  = dp_lo_steps_ctrl_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (ctrl_arr);
      PyErr_Format (PyExc_OverflowError,
                    "LO.steps_ctrl: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (ctrl_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t n_out = dp_lo_steps_ctrl (self->handle, ctrl, ctrl_len, _d0, _cap);
  Py_DECREF (ctrl_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "LO.steps_ctrl: wrote %zu elements into a buffer of %zu",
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
LOObj_mix_down_max_out (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_lo_mix_down_max_out (self->handle));
}

static PyObject *
LOObj_mix_down (LOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "ctrl", "out", NULL };
  PyObject    *x_obj     = NULL;
  double       ctrl      = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|dO", _kwlist, &x_obj, &ctrl,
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
          PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_lo_mix_down_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_lo_mix_down (self->handle, x, x_len, ctrl,
                            (float _Complex *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "LO.mix_down: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_lo_mix_down_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "LO.mix_down: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t n_out = dp_lo_mix_down (self->handle, x, x_len, ctrl, _d0, _cap);
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "LO.mix_down: wrote %zu elements into a buffer of %zu",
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
LOObj_state_bytes (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_lo_state_bytes (self->handle));
}

static PyObject *
LOObj_get_state (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  size_t    _n = dp_lo_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_lo_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
LOObj_set_state (LOObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_lo_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_lo_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
LO_getprop_norm_freq (LOObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_lo_get_norm_freq (self->handle));
}
static int
LO_setprop_norm_freq (LOObject *self, PyObject *value,
                      void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return -1;
    }
  dp_lo_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
LO_getprop_phase (LOObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_lo_get_phase (self->handle));
}
static int
LO_setprop_phase (LOObject *self, PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return -1;
    }
  long long v_raw = 0LL;
  if (!PyArg_Parse (value, "L", &v_raw))
    return -1;
  if (v_raw < 0 || v_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "phase: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)v_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t v = (uint32_t)v_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return -1;
    }
  dp_lo_set_phase (self->handle, v);
  return 0;
}
static PyObject *
LO_getprop_phase_inc (LOObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LO is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_lo_get_phase_inc (self->handle));
}

static PyGetSetDef LO_getset[]
    = { { "norm_freq", (getter)LO_getprop_norm_freq,
          (setter)LO_setprop_norm_freq,
          "Normalised frequency (read/write). Setting norm_freq recomputes "
          "phase_inc = floor(frac(v) × 2^32) and takes effect on the next "
          "dp_lo_steps call; phase is NOT reset.\n",
          NULL },
        { "phase", (getter)LO_getprop_phase, (setter)LO_setprop_phase,
          "Current phase accumulator value (read/write). Returns the current "
          "integer phase in `[0, 2^32)`.  Writing overrides the accumulator "
          "directly for phase-coherent frequency switching.\n",
          NULL },
        { "phase_inc", (getter)LO_getprop_phase_inc, NULL,
          "Per-sample phase increment (read-only). Derived from norm_freq as "
          "floor(frac(norm_freq) × 2^32).  A freq of 0.25 gives phase_inc = "
          "1073741824 (0x40000000).\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
LOObj_destroy (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_lo_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
LOObj_enter (LOObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
LOObj_exit (LOObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_lo_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef LOObj_methods[] = {
  { "reset", (PyCFunction)LOObj_reset, METH_NOARGS,
    "Zero the phase accumulator. Sets phase to 0 so the next dp_lo_steps\n"
    "call starts at angle 0 (1+0j). norm_freq and phase_inc are unchanged.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import LO\n"
    ">>> lo = LO(0.25)\n"
    ">>> _ = lo.steps(2)\n"
    ">>> lo.phase\n"
    "2147483648\n"
    ">>> lo.reset()\n"
    ">>> lo.phase\n"
    "0\n"
    ">>> lo.norm_freq\n"
    "0.25\n" },

  { "steps", (PyCFunction)(void *)LOObj_steps, METH_VARARGS | METH_KEYWORDS,
    "steps(count=1, out=None) -> ndarray\n"
    "\n"
    "Generate n CF32 phasors at the current norm_freq. Each sample is\n"
    "cos(θ) + j·sin(θ) where θ is the phase BEFORE the accumulator is\n"
    "advanced, giving a unit-magnitude complex sinusoid via the 65536-entry\n"
    "LUT. SFDR is ≥ 90 dBc at any frequency and ~96 dBc at a typical one —\n"
    "see the file header for why those are two different numbers. Returns n.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; must hold at least n float _Complex values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    min(n, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import LO\n"
    ">>> lo = LO(0.25)\n"
    ">>> out = lo.steps(4)\n"
    ">>> out.dtype\n"
    "dtype('complex64')\n"
    ">>> out.shape\n"
    "(4,)\n"
    ">>> [round(float(abs(c)), 4) for c in out]\n"
    "[1.0, 1.0, 1.0, 1.0]\n" },
  { "steps_max_out", (PyCFunction)LOObj_steps_max_out, METH_NOARGS,
    "steps_max_out() -> int\n"
    "\n"
    "Output buffer size the binding pre-allocates for dp_lo_steps().\n"
    "\n"
    "Not a ceiling on a call: dp_lo_steps() clamps to the capacity it is\n"
    "given and the binding grows its buffer on demand.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 65536.\n" },
  { "steps_ctrl", (PyCFunction)(void *)LOObj_steps_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "steps_ctrl(ctrl, out) -> ndarray\n"
    "\n"
    "Generate CF32 phasors with per-sample FM deviation. For each sample\n"
    "i, `ctrl[i]`'s fractional part is converted to a delta phase-increment\n"
    "(delta = floor(frac(`ctrl[i]`) × 2^32)) that is added on top of the\n"
    "base phase_inc for that one step only. The base norm_freq and phase_inc\n"
    "are NOT modified; the deviation is transient per sample, making this\n"
    "the natural API for FM synthesis and frequency-hopping. Output length\n"
    "equals ctrl_len. Returns ctrl_len.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    Per-sample normalised-frequency deviations in `double`. Only the\n"
    "    fractional part of each element contributes. See\n"
    "    dp_nco_steps_u32_ctrl() on why the port is `double` and not\n"
    "    float32.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; must hold at least ctrl_len float _Complex values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    min(ctrl_len, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.source import LO\n"
    ">>> lo = LO(0.25)\n"
    ">>> ctrl = np.zeros(4, dtype=np.float64)\n"
    ">>> out = lo.steps_ctrl(ctrl)\n"
    ">>> out.dtype\n"
    "dtype('complex64')\n"
    ">>> out.shape\n"
    "(4,)\n"
    ">>> [round(float(abs(c)), 4) for c in out]\n"
    "[1.0, 1.0, 1.0, 1.0]\n" },
  { "steps_ctrl_max_out", (PyCFunction)LOObj_steps_ctrl_max_out, METH_NOARGS,
    "steps_ctrl_max_out() -> int\n"
    "\n"
    "Output buffer size the binding pre-allocates for dp_lo_steps_ctrl();\n"
    "as dp_lo_steps_max_out().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 65536.\n" },
  { "mix_down", (PyCFunction)(void *)LOObj_mix_down,
    METH_VARARGS | METH_KEYWORDS,
    "mix_down(x, ctrl, out) -> ndarray\n"
    "\n"
    "Mix a block down: multiply it by the conjugate of the LO, at one\n"
    "frequency control for the whole block. The block form of multiplying\n"
    "each sample by the conjugate of the phasor steps() gives, for a carrier\n"
    "wipe-off or a loop that steers once a block. The LO ends on the same\n"
    "phase word as one that stepped sample by sample, so the two can be\n"
    "mixed freely. Each output is within one step of the phase table, 2 pi /\n"
    "65536 of the sample's magnitude, of the product with the exact phasor\n"
    "at the LO's phase word: the phase error of the per-sample form, so this\n"
    "one is no less accurate. The two forms are not bit-identical, and where\n"
    "a stream is split into calls moves the last bits of this one.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples. May be NULL when x_len is 0.\n"
    "ctrl : float, default 0.0\n"
    "    Frequency control, cycles per sample, added to the LO's own\n"
    "    frequency for every sample of the block and not kept; 0.0 for none.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output. Must not overlap x.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Samples written, the smaller of x_len and max_out.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.source import LO\n"
    ">>> x = LO(0.25).steps(1000)       # a tone at 0.25 cycles a sample\n"
    ">>> y = LO(0.25).mix_down(x)       # brought to zero frequency\n"
    ">>> bool(np.allclose(y, 1.0, atol=1e-4))\n"
    "True\n" },
  { "mix_down_max_out", (PyCFunction)LOObj_mix_down_max_out, METH_NOARGS,
    "mix_down_max_out() -> int\n"
    "\n"
    "Output buffer size the binding pre-allocates for dp_lo_mix_down();\n"
    "as dp_lo_steps_max_out().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 65536.\n" },
  { "state_bytes", (PyCFunction)LOObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the LO has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)LOObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the LO has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)LOObj_set_state, METH_O,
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
    "``RuntimeError`` if the LO has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)LOObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)LOObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a LO be used in a `with` statement so its C resources are released\n"
    "deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "LO\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)LOObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the LO.\n"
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

static PyTypeObject LOObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.source.LO",
  .tp_basicsize                           = sizeof (LOObject),
  .tp_dealloc                             = (destructor)LOObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an LO instance. Allocates state, sets phase to 0, and derives\n"
    "phase_inc from norm_freq. Initialises the shared 65536-entry float LUT "
    "on\n"
    "the first call (single-threaded concern: call dp_lo_create() before\n"
    "spawning threads that share LO instances).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "norm_freq : float, default 0.0\n"
    "    Normalised frequency in cycles per sample. Any real value; only the\n"
    "    fractional part matters.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import LO\n"
    ">>> lo = LO(norm_freq=0.25)\n"
    ">>> lo.phase_inc\n"
    "1073741824\n",
  .tp_methods = LOObj_methods,
  .tp_getset  = LO_getset,
  .tp_new     = LOObj_new,
  .tp_init    = (initproc)LOObj_init,
};
