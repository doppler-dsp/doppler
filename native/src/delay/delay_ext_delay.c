/* jm:generated delay_ext_delay.c */
/*
 * delay_ext_delay.c — DelayCf64 type for the delay module.
 *
 * Included by delay_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in delay_ext_delay_extra.c.
 * Do NOT compile this file directly — only delay_ext.c is compiled.
 */
/* ======================================================== */
/* DelayCf64Object — wraps dp_delay_state_t *       */
/* ======================================================== */

#include "doppler/delay/delay_core.h"

typedef struct
{
  PyObject_HEAD dp_delay_state_t *handle;
} DelayCf64Object;

static void
DelayCf64Obj_dealloc (DelayCf64Object *self)
{
  if (self->handle)
    dp_delay_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
DelayCf64Obj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  DelayCf64Object *self = (DelayCf64Object *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
DelayCf64Obj_init (DelayCf64Object *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]     = { "num_taps", NULL };
  PyObject          *num_taps_obj = NULL;
  unsigned long long num_taps_raw = 1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|O", kwlist, &num_taps_obj))
    return -1;
  if (num_taps_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (num_taps_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      num_taps_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((num_taps_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || num_taps_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "num_taps: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t num_taps = (size_t)num_taps_raw;
  self->handle    = dp_delay_create (num_taps);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_delay_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
DelayCf64Obj_reset (DelayCf64Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  dp_delay_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
DelayCf64Obj_push (DelayCf64Object *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", NULL };
  Py_complex   x_raw     = { 0.0, 0.0 };
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "D", _kwlist, &x_raw))
    return NULL;
  double _Complex x = x_raw.real + x_raw.imag * I;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  dp_delay_push (self->handle, x);
  Py_RETURN_NONE;
}

static PyObject *
DelayCf64Obj_ptr_max_out (DelayCf64Object *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  Py_ssize_t n = 0;
  if (!PyArg_ParseTuple (args, "n", &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_delay_ptr_max_out (self->handle, (size_t)n));
}

static PyObject *
DelayCf64Obj_ptr (DelayCf64Object *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "count", "out", NULL };
  Py_ssize_t   n         = (Py_ssize_t)(self->handle->num_taps);
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|nO", _kwlist, &n, &out_obj))
    return NULL;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX128
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX128,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
          return NULL;
        }
      size_t _omax    = dp_delay_ptr_max_out (self->handle, (size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_delay_ptr (self->handle, (size_t)n,
                          (double _Complex *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "DelayCf64.ptr: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX128,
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
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_delay_ptr_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "DelayCf64.ptr: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX128);
  if (!arr0)
    {
      return NULL;
    }
  double _Complex *_d0
      = (double _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  size_t n_out = dp_delay_ptr (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "DelayCf64.ptr: wrote %zu elements into a buffer of %zu",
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
DelayCf64Obj_push_ptr_max_out (DelayCf64Object *self,
                               PyObject        *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_delay_push_ptr_max_out (self->handle));
}

static PyObject *
DelayCf64Obj_push_ptr (DelayCf64Object *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  Py_complex   x_raw     = { 0.0, 0.0 };
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "D|O", _kwlist, &x_raw,
                                    &out_obj))
    return NULL;
  double _Complex x = x_raw.real + x_raw.imag * I;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX128
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX128,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
          return NULL;
        }
      size_t _omax    = dp_delay_push_ptr_max_out (self->handle);
      size_t _min_cap = _omax > dp_delay_push_ptr_max_out (self->handle)
                            ? _omax
                            : (dp_delay_push_ptr_max_out (self->handle));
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
          PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
          return NULL;
        }
      size_t n_out = dp_delay_push_ptr (
          self->handle, x, (double _Complex *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "DelayCf64.push_ptr: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX128,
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
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  size_t _need = dp_delay_push_ptr_max_out (self->handle);
  size_t _cap  = dp_delay_push_ptr_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "DelayCf64.push_ptr: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX128);
  if (!arr0)
    {
      return NULL;
    }
  double _Complex *_d0
      = (double _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  size_t n_out = dp_delay_push_ptr (self->handle, x, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "DelayCf64.push_ptr: wrote %zu elements into a buffer of %zu",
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
DelayCf64Obj_write (DelayCf64Object *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  Py_complex x_raw = { 0.0, 0.0 };
  if (!PyArg_ParseTuple (args, "D", &x_raw))
    return NULL;
  double _Complex x = x_raw.real + x_raw.imag * I;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  dp_delay_write (self->handle, x);
  Py_RETURN_NONE;
}

static PyObject *
DelayCf64Obj_state_bytes (DelayCf64Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_delay_state_bytes (self->handle));
}

static PyObject *
DelayCf64Obj_get_state (DelayCf64Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  size_t    _n = dp_delay_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_delay_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
DelayCf64Obj_set_state (DelayCf64Object *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_delay_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_delay_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
DelayCf64_getprop_num_taps (DelayCf64Object *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->num_taps);
}
static PyObject *
DelayCf64_getprop_capacity (DelayCf64Object *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "DelayCf64 is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->capacity);
}

static PyGetSetDef DelayCf64_getset[]
    = { { "num_taps", (getter)DelayCf64_getprop_num_taps, NULL,
          "Window length requested at create(), samples (config).\n", NULL },
        { "capacity", (getter)DelayCf64_getprop_capacity, NULL,
          "Smallest power of two >= num_taps (1 when num_taps is 0), samples "
          "(config).\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
DelayCf64Obj_destroy (DelayCf64Object *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_delay_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
DelayCf64Obj_enter (DelayCf64Object *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
DelayCf64Obj_exit (DelayCf64Object *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_delay_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef DelayCf64Obj_methods[] = {
  { "reset", (PyCFunction)DelayCf64Obj_reset, METH_NOARGS,
    "Reset the delay line to its post-create state. Zeroes the entire\n"
    "dual buffer and resets the write pointer to 0, discarding all\n"
    "previously pushed samples. The num_taps and capacity are preserved;\n"
    "only the sample history is cleared.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.delay import DelayCf64\n"
    ">>> d = DelayCf64(num_taps=3)\n"
    ">>> d.push(1+2j)\n"
    ">>> d.push(3+4j)\n"
    ">>> d.ptr().tolist()\n"
    "[(3+4j), (1+2j), 0j]\n"
    ">>> d.reset()\n"
    ">>> d.ptr().tolist()\n"
    "[0j, 0j, 0j]\n" },

  { "push", (PyCFunction)(void *)DelayCf64Obj_push,
    METH_VARARGS | METH_KEYWORDS,
    "push(x) -> None\n"
    "\n"
    "Advance the write pointer and insert a new sample. The head pointer\n"
    "decrements (mod capacity) before the write so that `buf[head]` always\n"
    "holds the most recent sample. The same value is simultaneously written\n"
    "at `buf[head + capacity]` to keep the mirror half in sync; this ensures\n"
    "any num_taps-length window starting at head is contiguous without an\n"
    "extra copy.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    New complex sample to insert.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.delay import DelayCf64\n"
    ">>> d = DelayCf64(num_taps=3)\n"
    ">>> d.push(1+2j)\n"
    ">>> d.push(3+4j)\n"
    ">>> d.ptr().tolist()\n"
    "[(3+4j), (1+2j), 0j]\n" },
  { "ptr", (PyCFunction)(void *)DelayCf64Obj_ptr, METH_VARARGS | METH_KEYWORDS,
    "ptr(count=..., out=None) -> ndarray\n"
    "\n"
    "Snapshot the n most recent samples. Copies at most min(n, num_taps)\n"
    "samples starting from `buf[head]` into out. Because the dual-buffer\n"
    "layout guarantees contiguity, this is a single memcpy of up to num_taps\n"
    "elements; no wrap-around logic is needed. The Python binding returns an\n"
    "independent NumPy array per call, so an earlier snapshot is never\n"
    "overwritten by a later one; pass `out=` to fill a caller-owned buffer\n"
    "instead of allocating.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.complex128] | None\n"
    "    Output buffer; must hold at least max_out elements.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex128]\n"
    "    min(n, num_taps, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.delay import DelayCf64\n"
    ">>> d = DelayCf64(num_taps=3)\n"
    ">>> d.push(1+0j)\n"
    ">>> d.push(2+0j)\n"
    ">>> y = d.ptr()\n"
    ">>> y.tolist()\n"
    "[(2+0j), (1+0j), 0j]\n"
    ">>> y.dtype\n"
    "dtype('complex128')\n"
    ">>> y.shape\n"
    "(3,)\n" },
  { "ptr_max_out", (PyCFunction)DelayCf64Obj_ptr_max_out, METH_VARARGS,
    "ptr_max_out(n) -> int\n"
    "\n"
    "Maximum samples dp_delay_ptr() writes for a request of n. Returns\n"
    "min(n, num_taps) — the tight per-call bound (gh-607).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    Number of samples the matching dp_delay_ptr() call requests.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    min(n, num_taps).\n" },
  { "push_ptr", (PyCFunction)(void *)DelayCf64Obj_push_ptr,
    METH_VARARGS | METH_KEYWORDS,
    "push_ptr(x, out) -> ndarray\n"
    "\n"
    "Atomically push a sample and snapshot the current window. Equivalent\n"
    "to calling dp_delay_push() then dp_delay_ptr(num_taps), but avoids the\n"
    "overhead of a second function call. Always writes exactly num_taps\n"
    "samples to out. The Python binding returns an independent NumPy array\n"
    "per call; pass `out=` to reuse one buffer across pushes.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    New complex sample to insert.\n"
    "out : npt.NDArray[np.complex128] | None\n"
    "    Output buffer; must hold at least max_out elements.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex128]\n"
    "    min(num_taps, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.delay import DelayCf64\n"
    ">>> d = DelayCf64(num_taps=3)\n"
    ">>> d.push_ptr(1+0j).tolist()\n"
    "[(1+0j), 0j, 0j]\n"
    ">>> d.push_ptr(2+0j).tolist()\n"
    "[(2+0j), (1+0j), 0j]\n" },
  { "push_ptr_max_out", (PyCFunction)DelayCf64Obj_push_ptr_max_out,
    METH_NOARGS,
    "push_ptr_max_out() -> int\n"
    "\n"
    "Return the maximum output capacity for dp_delay_push_ptr(). Returns\n"
    "num_taps; the Python binding sizes each call's output array with it,\n"
    "and checks a caller's `out=` buffer against it.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    num_taps (number of samples dp_delay_push_ptr() will write).\n" },
  { "write", (PyCFunction)DelayCf64Obj_write, METH_VARARGS,
    "write(x) -> None\n"
    "\n"
    "Alias for dp_delay_push(); insert a sample without reading back.\n"
    "Provided for API symmetry with write-then-read patterns where the\n"
    "caller wants to decouple sample ingestion from window inspection.\n"
    "Internally delegates to dp_delay_push() with no additional overhead.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    New complex sample to insert.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.delay import DelayCf64\n"
    ">>> d = DelayCf64(num_taps=2)\n"
    ">>> d.write(5+6j)\n"
    ">>> d.ptr().tolist()\n"
    "[(5+6j), 0j]\n" },
  { "state_bytes", (PyCFunction)DelayCf64Obj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the DelayCf64 has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)DelayCf64Obj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the DelayCf64 has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)DelayCf64Obj_set_state, METH_O,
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
    "``RuntimeError`` if the DelayCf64 has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)DelayCf64Obj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)DelayCf64Obj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a DelayCf64 be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "DelayCf64\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)DelayCf64Obj_exit, METH_VARARGS,
    "Exit a context manager, releasing the DelayCf64.\n"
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

static PyTypeObject DelayCf64ObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.delay.DelayCf64",
  .tp_basicsize                           = sizeof (DelayCf64Object),
  .tp_dealloc                             = (destructor)DelayCf64Obj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a dual-buffer circular delay line of length num_taps. The\n"
    "internal capacity is rounded up to the next power of two so that "
    "modular\n"
    "indexing reduces to a single bitwise AND. Any window of num_taps\n"
    "consecutive samples is always contiguous in the backing store; no\n"
    "wrap-around copy is ever needed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "num_taps : int, default 1\n"
    "    Number of delay taps (window length, >= 1). Internally rounded up "
    "to\n"
    "    the next power of two.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.delay import DelayCf64\n"
    ">>> d = DelayCf64(num_taps=3)\n"
    ">>> d.num_taps\n"
    "3\n"
    ">>> d.capacity   # next power-of-two >= 3\n"
    "4\n",
  .tp_methods = DelayCf64Obj_methods,
  .tp_getset  = DelayCf64_getset,
  .tp_new     = DelayCf64Obj_new,
  .tp_init    = (initproc)DelayCf64Obj_init,
};
