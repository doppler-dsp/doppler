/* jm:generated source_ext_nco.c */
/*
 * source_ext_nco.c — NCO type for the source module.
 *
 * Included by source_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in source_ext_nco_extra.c.
 * Do NOT compile this file directly — only source_ext.c is compiled.
 */
/* ======================================================== */
/* NCOObject — wraps dp_nco_state_t *       */
/* ======================================================== */

#include "doppler/nco/nco_core.h"

typedef struct
{
  PyObject_HEAD dp_nco_state_t *handle;
} NCOObject;

static void
NCOObj_dealloc (NCOObject *self)
{
  if (self->handle)
    dp_nco_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
NCOObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  NCOObject *self = (NCOObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
NCOObj_init (NCOObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "norm_freq", "nmax", NULL };
  double       norm_freq = 0.0;
  long long    nmax_raw  = 0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|dL", kwlist, &norm_freq,
                                    &nmax_raw))
    return -1;
  if (nmax_raw < 0 || nmax_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "nmax: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)nmax_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t nmax = (uint32_t)nmax_raw;
  self->handle  = dp_nco_create (norm_freq, nmax);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_nco_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
NCOObj_reset (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  dp_nco_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
NCOObj_steps_u32_max_out (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_nco_steps_u32_max_out (self->handle));
}

static PyObject *
NCOObj_steps_u32 (NCOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT32
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT32,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_nco_steps_u32_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t n_out = dp_nco_steps_u32 (
          self->handle, (size_t)n, (uint32_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "NCO.steps_u32: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT32,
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
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_nco_steps_u32_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "NCO.steps_u32: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  if (!arr0)
    {
      return NULL;
    }
  uint32_t *_d0 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t n_out = dp_nco_steps_u32 (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "NCO.steps_u32: wrote %zu elements into a buffer of %zu",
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
NCOObj_steps_u32_scaled_max_out (NCOObject *self,
                                 PyObject  *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_nco_steps_u32_scaled_max_out (self->handle));
}

static PyObject *
NCOObj_steps_u32_scaled (NCOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT32
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT32,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_nco_steps_u32_scaled_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t n_out = dp_nco_steps_u32_scaled (
          self->handle, (size_t)n, (uint32_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "NCO.steps_u32_scaled: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT32,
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
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_nco_steps_u32_scaled_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "NCO.steps_u32_scaled: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  if (!arr0)
    {
      return NULL;
    }
  uint32_t *_d0 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t n_out = dp_nco_steps_u32_scaled (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "NCO.steps_u32_scaled: wrote %zu elements into a buffer of %zu",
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
NCOObj_steps_u32_ovf (NCOObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  Py_ssize_t n = 1;
  if (!PyArg_ParseTuple (args, "|n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_nco_steps_u32_ovf_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "NCO.steps_u32_ovf: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  PyObject *arr1  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0 || !arr1)
    {
      Py_XDECREF (arr0);
      Py_XDECREF (arr1);
      return NULL;
    }
  uint32_t *_d0 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr0);
  uint8_t  *_d1 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr1);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_nco_steps_u32_ovf (self->handle, (size_t)n, _d0, _d1, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_Format (
          PyExc_RuntimeError,
          "NCO.steps_u32_ovf: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      PyObject *_exact = PyTuple_Pack (2, arr0, arr1);
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      return _exact;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      return NULL;
    }
  Py_DECREF (v0);
  PyArray_Dims _rs1 = { &_odim, 1 };
  PyObject *v1 = PyArray_Resize ((PyArrayObject *)arr1, &_rs1, 0, NPY_CORDER);
  if (!v1)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      return NULL;
    }
  Py_DECREF (v1);
  PyObject *result = PyTuple_Pack (2, arr0, arr1);
  Py_DECREF (arr0);
  Py_DECREF (arr1);
  return result;
}

static PyObject *
NCOObj_steps_u32_ctrl_max_out (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_nco_steps_u32_ctrl_max_out (self->handle));
}

static PyObject *
NCOObj_steps_u32_ctrl (NCOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT32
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
          = jm_array_arg (out_obj, NPY_UINT32,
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
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_nco_steps_u32_ctrl_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_nco_steps_u32_ctrl (self->handle, ctrl, ctrl_len,
                                   (uint32_t *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (ctrl_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "NCO.steps_u32_ctrl: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT32,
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
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (ctrl_arr);
  size_t _cap  = dp_nco_steps_u32_ctrl_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (ctrl_arr);
      PyErr_Format (PyExc_OverflowError,
                    "NCO.steps_u32_ctrl: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  if (!arr0)
    {
      Py_DECREF (ctrl_arr);
      return NULL;
    }
  uint32_t *_d0 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_nco_steps_u32_ctrl (self->handle, ctrl, ctrl_len, _d0, _cap);
  Py_DECREF (ctrl_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "NCO.steps_u32_ctrl: wrote %zu elements into a buffer of %zu",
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
NCOObj_steps_u32_scaled_ctrl_max_out (NCOObject *self,
                                      PyObject  *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_nco_steps_u32_scaled_ctrl_max_out (self->handle));
}

static PyObject *
NCOObj_steps_u32_scaled_ctrl (NCOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT32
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
          = jm_array_arg (out_obj, NPY_UINT32,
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
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t _omax    = dp_nco_steps_u32_scaled_ctrl_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
          return NULL;
        }
      size_t n_out = dp_nco_steps_u32_scaled_ctrl (
          self->handle, ctrl, ctrl_len, (uint32_t *)PyArray_DATA (out_arr),
          _cap);
      Py_DECREF (ctrl_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "NCO.steps_u32_scaled_ctrl: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT32,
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
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (ctrl_arr);
  size_t _cap  = dp_nco_steps_u32_scaled_ctrl_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (ctrl_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "NCO.steps_u32_scaled_ctrl: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  if (!arr0)
    {
      Py_DECREF (ctrl_arr);
      return NULL;
    }
  uint32_t *_d0 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t n_out
      = dp_nco_steps_u32_scaled_ctrl (self->handle, ctrl, ctrl_len, _d0, _cap);
  Py_DECREF (ctrl_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "NCO.steps_u32_scaled_ctrl: wrote %zu elements into a buffer of %zu",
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
NCOObj_steps_u32_ovf_ctrl (NCOObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "ctrl", NULL };
  PyObject    *ctrl_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &ctrl_obj))
    return NULL;
  PyArrayObject *ctrl_arr
      = jm_array_arg (ctrl_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "ctrl");
  if (!ctrl_arr)
    {
      return NULL;
    }
  const double *ctrl     = (const double *)PyArray_DATA (ctrl_arr);
  size_t        ctrl_len = (size_t)PyArray_SIZE (ctrl_arr);
  if (!self->handle)
    {
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (ctrl_arr);
  size_t _cap  = dp_nco_steps_u32_ovf_ctrl_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (ctrl_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "NCO.steps_u32_ovf_ctrl: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT32);
  PyObject *arr1  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0 || !arr1)
    {
      Py_XDECREF (arr0);
      Py_XDECREF (arr1);
      Py_DECREF (ctrl_arr);
      return NULL;
    }
  uint32_t *_d0 = (uint32_t *)PyArray_DATA ((PyArrayObject *)arr0);
  uint8_t  *_d1 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr1);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (ctrl_arr);
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t n_out = dp_nco_steps_u32_ovf_ctrl (self->handle, ctrl, ctrl_len, _d0,
                                            _d1, _cap);
  Py_DECREF (ctrl_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_Format (
          PyExc_RuntimeError,
          "NCO.steps_u32_ovf_ctrl: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      PyObject *_exact = PyTuple_Pack (2, arr0, arr1);
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      return _exact;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      return NULL;
    }
  Py_DECREF (v0);
  PyArray_Dims _rs1 = { &_odim, 1 };
  PyObject *v1 = PyArray_Resize ((PyArrayObject *)arr1, &_rs1, 0, NPY_CORDER);
  if (!v1)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      return NULL;
    }
  Py_DECREF (v1);
  PyObject *result = PyTuple_Pack (2, arr0, arr1);
  Py_DECREF (arr0);
  Py_DECREF (arr1);
  return result;
}

static PyObject *
NCOObj_state_bytes (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_nco_state_bytes (self->handle));
}

static PyObject *
NCOObj_get_state (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  size_t    _n = dp_nco_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_nco_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
NCOObj_set_state (NCOObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_nco_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_nco_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
NCO_getprop_norm_freq (NCOObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_nco_get_norm_freq (self->handle));
}
static int
NCO_setprop_norm_freq (NCOObject *self, PyObject *value,
                       void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return -1;
    }
  dp_nco_set_norm_freq (self->handle, v);
  return 0;
}
static PyObject *
NCO_getprop_phase (NCOObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_nco_get_phase (self->handle));
}
static int
NCO_setprop_phase (NCOObject *self, PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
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
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return -1;
    }
  dp_nco_set_phase (self->handle, v);
  return 0;
}
static PyObject *
NCO_getprop_phase_inc (NCOObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "NCO is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong (
      (unsigned long)dp_nco_get_phase_inc (self->handle));
}

static PyGetSetDef NCO_getset[] = {
  { "norm_freq", (getter)NCO_getprop_norm_freq, (setter)NCO_setprop_norm_freq,
    "Normalised frequency (read/write). Setting norm_freq recomputes "
    "phase_inc = floor(frac(v) × 2^32) and takes effect on the next "
    "nco_steps_* call; phase is NOT reset.\n",
    NULL },
  { "phase", (getter)NCO_getprop_phase, (setter)NCO_setprop_phase,
    "Current phase accumulator value (read/write). Reading returns the "
    "current integer phase in `[0, 2^32)`.  Writing overrides the accumulator "
    "directly, allowing arbitrary phase offsets without re-creating the "
    "NCO.\n",
    NULL },
  { "phase_inc", (getter)NCO_getprop_phase_inc, NULL,
    "Per-sample phase increment (read-only). Derived from norm_freq as "
    "floor(frac(norm_freq) × 2^32).  Updated automatically whenever norm_freq "
    "is written.  A freq of 0.25 gives phase_inc = 1073741824 (0x40000000).\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
NCOObj_destroy (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_nco_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
NCOObj_enter (NCOObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
NCOObj_exit (NCOObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_nco_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef NCOObj_methods[] = {
  { "reset", (PyCFunction)NCOObj_reset, METH_NOARGS,
    "Zero the phase accumulator. Sets phase to 0 so the next\n"
    "dp_nco_steps_u32 call starts from the beginning of the cycle.\n"
    "norm_freq, phase_inc, and nmax are unchanged; the NCO is ready to\n"
    "generate samples again immediately.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> nco = NCO(0.25, 0)\n"
    ">>> _ = nco.steps_u32(2)\n"
    ">>> nco.phase\n"
    "2147483648\n"
    ">>> nco.reset()\n"
    ">>> nco.phase\n"
    "0\n"
    ">>> nco.norm_freq\n"
    "0.25\n" },

  { "steps_u32", (PyCFunction)(void *)NCOObj_steps_u32,
    METH_VARARGS | METH_KEYWORDS,
    "steps_u32(count=1, out=None) -> ndarray\n"
    "\n"
    "Advance n samples; write raw uint32 accumulator values. Each element\n"
    "is the phase value BEFORE the increment fires, so `out[0]` is the phase\n"
    "at the moment of the call. The accumulator wraps silently at 2^32,\n"
    "giving the full-resolution integer ramp that the scaled and carry\n"
    "variants derive from.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.uint32] | None\n"
    "    Output buffer; must hold at least n uint32_t values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint32]\n"
    "    min(n, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> nco = NCO(0.25, 0)\n"
    ">>> out = nco.steps_u32(4)\n"
    ">>> out.dtype\n"
    "dtype('uint32')\n"
    ">>> out.tolist()\n"
    "[0, 1073741824, 2147483648, 3221225472]\n" },
  { "steps_u32_max_out", (PyCFunction)NCOObj_steps_u32_max_out, METH_NOARGS,
    "steps_u32_max_out() -> int\n"
    "\n"
    "Pre-allocation hint: the buffer size the binding starts with.\n"
    "\n"
    "NOT a limit on the call, and it used to say it was (\"requesting more\n"
    "samples per call is undefined behaviour\"). That was the contract "
    "before\n"
    "`pass_capacity` (jm gh-138) started telling the kernel the caller's\n"
    "capacity: every stepper now clamps to its own max_out argument and\n"
    "returns what it actually wrote, and the Python binding grows its buffer\n"
    "on demand. Measured: all three faces return 70000 correct samples for a\n"
    "70000-sample request. Size an out= buffer with this, or ignore it and\n"
    "let the binding allocate.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    65536, for every instance.\n" },
  { "steps_u32_scaled", (PyCFunction)(void *)NCOObj_steps_u32_scaled,
    METH_VARARGS | METH_KEYWORDS,
    "steps_u32_scaled(count=1, out=None) -> ndarray\n"
    "\n"
    "Advance n samples; values scaled to `[0, nmax)`. Uses the branchless\n"
    "fixed-point identity `out[i]` = (uint64_t)phase * nmax >> 32 to map the\n"
    "full accumulator range uniformly onto [0, nmax) without a modulo\n"
    "operation. When nmax == 0 falls back to the raw accumulator (identical\n"
    "to dp_nco_steps_u32). Useful for polyphase filter bank indexing and\n"
    "direct LUT addressing.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.uint32] | None\n"
    "    Output buffer; must hold at least n uint32_t values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint32]\n"
    "    min(n, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> nco = NCO(0.25, 4)\n"
    ">>> out = nco.steps_u32_scaled(4)\n"
    ">>> out.dtype\n"
    "dtype('uint32')\n"
    ">>> out.tolist()\n"
    "[0, 1, 2, 3]\n" },
  { "steps_u32_scaled_max_out", (PyCFunction)NCOObj_steps_u32_scaled_max_out,
    METH_NOARGS,
    "steps_u32_scaled_max_out() -> int\n"
    "\n"
    "Pre-allocation hint for dp_nco_steps_u32_scaled().\n"
    "\n"
    "Same contract as dp_nco_steps_u32_max_out(): a starting buffer size,\n"
    "not a per-call limit; the stepper clamps to its own max_out.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    65536, for every instance.\n" },
  { "steps_u32_ovf", (PyCFunction)NCOObj_steps_u32_ovf, METH_VARARGS,
    "steps_u32_ovf(count=1) -> tuple[ndarray, ndarray]\n"
    "\n"
    "Advance n samples; write raw phase values and per-sample carry.\n"
    "Identical to dp_nco_steps_u32 for the phase array, but simultaneously\n"
    "fills a parallel uint8 carry buffer: `out1[i]` is 1 if the add that\n"
    "produced `out[i]`'s post-increment phase wrapped past 2^32, else 0. The\n"
    "carry marks the exact boundary of one input period and is the primitive\n"
    "for polyphase sample-clock and rational resampling engines.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "tuple[NDArray[np.uint32], NDArray[np.uint8]]\n"
    "    min(n, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> nco = NCO(0.5, 0)\n"
    ">>> ph, carry = nco.steps_u32_ovf(4)\n"
    ">>> ph.tolist()\n"
    "[0, 2147483648, 0, 2147483648]\n"
    ">>> carry.tolist()\n"
    "[0, 1, 0, 1]\n"
    ">>> carry.dtype\n"
    "dtype('uint8')\n" },
  { "steps_u32_ctrl", (PyCFunction)(void *)NCOObj_steps_u32_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "steps_u32_ctrl(ctrl, out) -> ndarray\n"
    "\n"
    "Advance ctrl_len samples; raw phase, with a per-sample control\n"
    "offset added on top of the fixed phase_inc (not persisted).\n"
    "\n"
    "The NCO **control port** for a tracking loop: ctrl is a per-sample\n"
    "frequency control in normalised cycles/sample, added to the centre\n"
    "increment phase_inc for that step only. phase_inc / norm_freq are NEVER\n"
    "modified by this call -- only the running phase advances, by `phase_inc\n"
    "+ ctrl_inc` each sample -- so a loop filter can drive the NCO with its\n"
    "full per-sample output (integrator + proportional term) without the\n"
    "caller ever touching the NCO's own configured rate. Mirrors\n"
    "`dp_lo_step_ctrl`/`dp_lo_steps_ctrl` (native/inc/doppler/lo/lo_core.h),\n"
    "which does this for the CF32 phasor output; this is the same\n"
    "control-port pattern for NCO's raw phase output. With every `ctrl[i] ==\n"
    "0` this is bit-identical to dp_nco_steps_u32().\n"
    "\n"
    "Python's `out=` keyword writes into a caller-supplied buffer instead of\n"
    "allocating a fresh one. This used to claim it was \"essential for a hot\n"
    "per-epoch tracking loop\"; measured, it is worth 0-25% below 8192\n"
    "samples and nothing at or above it, so reach for it only if a profile\n"
    "says so.\n"
    "\n"
    "The buffer must be sized to `steps_u32_ctrl_max_out()`, NOT just\n"
    "`len(ctrl)` -- so a 64-sample call still needs a 65536-element buffer,\n"
    "which is most of what makes `out=` poor value here. That is this\n"
    "header's doing, not the binding's: `*_max_out(state)` takes only the\n"
    "state, so it is a bound over ALL calls and cannot say what THIS one\n"
    "needs. A generated binding may accept a request-sized buffer only where\n"
    "the bound is declared per-call (a `max_out(state, n)` prototype). The\n"
    "returned view is correctly sliced to `len(ctrl)` regardless of the\n"
    "buffer's size.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    Per-sample normalised-frequency control offsets in `double`, any\n"
    "    sign (the fractional cycle is taken, so it wraps correctly).\n"
    "    `double` because that is the width the conversion works in and\n"
    "    every scalar steer site already uses; a float32 port quantized the\n"
    "    request before the fold ever saw it, so the same commanded rate\n"
    "    landed on a different phase word depending on which face it entered\n"
    "    by.\n"
    "out : npt.NDArray[np.uint32] | None\n"
    "    Output buffer; must hold at least ctrl_len uint32_t values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint32]\n"
    "    min(ctrl_len, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> import numpy as np\n"
    ">>> nco = NCO(norm_freq=0.0, nmax=0)\n"
    ">>> ctrl = np.full(4, 0.25, dtype=np.float64)\n"
    ">>> out = nco.steps_u32_ctrl(ctrl)\n"
    ">>> out.tolist()\n"
    "[0, 1073741824, 2147483648, 3221225472]\n"
    ">>> nco.norm_freq\n"
    "0.0\n" },
  { "steps_u32_ctrl_max_out", (PyCFunction)NCOObj_steps_u32_ctrl_max_out,
    METH_NOARGS,
    "steps_u32_ctrl_max_out() -> int\n"
    "\n"
    "Pre-allocation hint for dp_nco_steps_u32_ctrl().\n"
    "\n"
    "Same contract as dp_nco_steps_u32_max_out(): a starting buffer size,\n"
    "not a per-call limit; the stepper clamps to its own max_out.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    65536, for every instance.\n" },
  { "steps_u32_scaled_ctrl", (PyCFunction)(void *)NCOObj_steps_u32_scaled_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "steps_u32_scaled_ctrl(ctrl, out) -> ndarray\n"
    "\n"
    "Advance ctrl_len samples; values scaled to `[0, nmax)`, with a\n"
    "per-sample control offset added on top of phase_inc.\n"
    "\n"
    "The dp_nco_steps_u32_scaled output mapping (nmax=0 falls back to the\n"
    "raw accumulator) driven by the dp_nco_steps_u32_ctrl control port --\n"
    "every stepper has a matching control-input counterpart, so a tracking\n"
    "loop can drive LUT-indexed output (nmax = table length) exactly as it\n"
    "would raw phase output, without ever touching phase_inc/norm_freq. With\n"
    "every `ctrl[i] == 0` this is bit-identical to\n"
    "dp_nco_steps_u32_scaled().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    Per-sample normalised-frequency control offsets in `double`, any\n"
    "    sign (the fractional cycle is taken, so it wraps correctly).\n"
    "    `double` because that is the width the conversion works in and\n"
    "    every scalar steer site already uses; a float32 port quantized the\n"
    "    request before the fold ever saw it, so the same commanded rate\n"
    "    landed on a different phase word depending on which face it entered\n"
    "    by.\n"
    "out : npt.NDArray[np.uint32] | None\n"
    "    Output buffer; must hold at least ctrl_len uint32_t values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint32]\n"
    "    min(ctrl_len, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> import numpy as np\n"
    ">>> nco = NCO(norm_freq=0.0, nmax=4)\n"
    ">>> ctrl = np.full(4, 0.25, dtype=np.float64)\n"
    ">>> out = nco.steps_u32_scaled_ctrl(ctrl)\n"
    ">>> out.tolist()\n"
    "[0, 1, 2, 3]\n" },
  { "steps_u32_scaled_ctrl_max_out",
    (PyCFunction)NCOObj_steps_u32_scaled_ctrl_max_out, METH_NOARGS,
    "steps_u32_scaled_ctrl_max_out() -> int\n"
    "\n"
    "Pre-allocation hint for dp_nco_steps_u32_scaled_ctrl().\n"
    "\n"
    "Same contract as dp_nco_steps_u32_max_out(): a starting buffer size,\n"
    "not a per-call limit; the stepper clamps to its own max_out.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    65536, for every instance.\n" },
  { "steps_u32_ovf_ctrl", (PyCFunction)(void *)NCOObj_steps_u32_ovf_ctrl,
    METH_VARARGS | METH_KEYWORDS,
    "steps_u32_ovf_ctrl(ctrl) -> tuple[ndarray, ndarray]\n"
    "\n"
    "Advance ctrl_len samples; raw phase + per-sample carry, with a\n"
    "per-sample control offset added on top of phase_inc.\n"
    "\n"
    "The dp_nco_steps_u32_ovf output mapping (raw phase plus a flag marking\n"
    "each sample whose advance crossed a cycle boundary) driven by the\n"
    "dp_nco_steps_u32_ctrl control port -- every stepper has a matching\n"
    "control-input counterpart. The flag reflects THIS sample's true SIGNED\n"
    "advance (`norm_freq + ctrl`, formed in cycles before either term is\n"
    "folded into the accumulator), not just phase_inc alone -- needed by any\n"
    "consumer (e.g. a coupled carrier/code tracker, or a resampler asking\n"
    "\"does this input produce an output\") that must detect a period "
    "boundary\n"
    "while the rate is being actively steered. A forward crossing is a carry\n"
    "(one EXTRA output/load), a backward one a borrow (one FEWER); see\n"
    "dp_nco_step_u32_ovf_ctrl for why the sign cannot be recovered after the\n"
    "fold, nor taken from `ctrl` alone. With every `ctrl[i] == 0` and\n"
    "`norm_freq` in [0, 1) this is bit-identical to dp_nco_steps_u32_ovf().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ctrl : npt.NDArray[np.float64]\n"
    "    Per-sample normalised-frequency control offsets in `double`, any\n"
    "    sign (the fractional cycle is taken, so it wraps correctly).\n"
    "    `double` because that is the width the conversion works in and\n"
    "    every scalar steer site already uses; a float32 port quantized the\n"
    "    request before the fold ever saw it, so the same commanded rate\n"
    "    landed on a different phase word depending on which face it entered\n"
    "    by.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "tuple[NDArray[np.uint32], NDArray[np.uint8]]\n"
    "    min(ctrl_len, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> import numpy as np\n"
    ">>> nco = NCO(norm_freq=0.25, nmax=0)\n"
    ">>> ctrl = np.zeros(4, dtype=np.float64)\n"
    ">>> ph, carry = nco.steps_u32_ovf_ctrl(ctrl)\n"
    ">>> ph.tolist()\n"
    "[0, 1073741824, 2147483648, 3221225472]\n"
    ">>> carry.tolist()\n"
    "[0, 0, 0, 1]\n" },
  { "state_bytes", (PyCFunction)NCOObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the NCO has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)NCOObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the NCO has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)NCOObj_set_state, METH_O,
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
    "``RuntimeError`` if the NCO has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)NCOObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)NCOObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a NCO be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NCO\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)NCOObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the NCO.\n"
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

static PyTypeObject NCOObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.source.NCO",
  .tp_basicsize                           = sizeof (NCOObject),
  .tp_dealloc                             = (destructor)NCOObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an NCO instance. Allocates and initialises the phase accumulator\n"
    "to zero, converts norm_freq to the integer phase_inc =\n"
    "floor(frac(norm_freq) × 2^32), and stores nmax for scaled output. The "
    "NCO\n"
    "is immediately ready to call dp_nco_steps_u32 / dp_nco_steps_u32_scaled "
    "/\n"
    "dp_nco_steps_u32_ovf.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "norm_freq : float, default 0.0\n"
    "    Normalised frequency in cycles per sample. Any real value; only the\n"
    "    fractional part matters. Negative values fold correctly (−0.25 →\n"
    "    3×2^30).\n"
    "nmax : int, default 0\n"
    "    Wrap target for dp_nco_steps_u32_scaled. Pass 0 to return the raw\n"
    "    32-bit accumulator.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import NCO\n"
    ">>> nco = NCO(norm_freq=0.25, nmax=0)\n"
    ">>> nco.phase_inc\n"
    "1073741824\n",
  .tp_methods = NCOObj_methods,
  .tp_getset  = NCO_getset,
  .tp_new     = NCOObj_new,
  .tp_init    = (initproc)NCOObj_init,
};
