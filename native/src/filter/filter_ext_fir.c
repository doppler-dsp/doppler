/* jm:generated filter_ext_fir.c */
/*
 * filter_ext_fir.c — FIR type for the filter module.
 *
 * Included by filter_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in filter_ext_fir_extra.c.
 * Do NOT compile this file directly — only filter_ext.c is compiled.
 */
/* ======================================================== */
/* FIRObject — wraps dp_fir_state_t *       */
/* ======================================================== */

#include "doppler/fir/fir_core.h"

typedef struct
{
  PyObject_HEAD dp_fir_state_t *handle;
} FIRObject;

static void
FIRObj_dealloc (FIRObject *self)
{
  if (self->handle)
    dp_fir_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
FIRObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  FIRObject *self = (FIRObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
FIRObj_init (FIRObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "taps", NULL };
  PyObject    *taps_obj = NULL;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", kwlist, &taps_obj))
    return -1;
  /* dtype dispatch: float -> dp_fir_create_real, float _Complex ->
   * dp_fir_create */
  int _taps_real = 0;
  {
    PyArrayObject *_taps_probe = (PyArrayObject *)PyArray_CheckFromAny (
        taps_obj, NULL, 1, 1, NPY_ARRAY_C_CONTIGUOUS, NULL);
    if (_taps_probe)
      {
        _taps_real = PyArray_TYPE (_taps_probe) == NPY_FLOAT;
        Py_DECREF (_taps_probe);
      }
    else
      {
        PyErr_Clear ();
      }
  }
  PyArrayObject *taps_arr
      = _taps_real ? jm_array_arg (taps_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS,
                                   "taps")
                   : jm_array_arg (taps_obj, NPY_COMPLEX64,
                                   NPY_ARRAY_C_CONTIGUOUS, "taps");
  if (!taps_arr)
    {
      return -1;
    }
  size_t taps_len = (size_t)PyArray_SIZE (taps_arr);
  if (_taps_real)
    self->handle = dp_fir_create_real ((const float *)PyArray_DATA (taps_arr),
                                       taps_len);
  else
    self->handle = dp_fir_create (
        (const float _Complex *)PyArray_DATA (taps_arr), taps_len);
  Py_DECREF (taps_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_fir_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
FIRObj_reset (FIRObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  dp_fir_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
FIRObj_execute_max_out (FIRObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_fir_execute_max_out (self->handle));
}

static PyObject *
FIRObj_execute (FIRObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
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
          PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
          return NULL;
        }
      size_t _omax    = dp_fir_execute_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
          return NULL;
        }
      size_t n_out = dp_fir_execute (
          self->handle, (const float _Complex *)PyArray_DATA (in_arr),
          (size_t)n, (float _Complex *)PyArray_DATA (out_arr));
      Py_DECREF (in_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "FIR.execute: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_fir_execute_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "FIR.execute: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  size_t n_out = dp_fir_execute (self->handle,
                                 (const float _Complex *)PyArray_DATA (in_arr),
                                 (size_t)n, _d0);
  Py_DECREF (in_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "FIR.execute: wrote %zu elements into a buffer of %zu",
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
FIRObj_state_bytes (FIRObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_fir_state_bytes (self->handle));
}

static PyObject *
FIRObj_get_state (FIRObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  size_t    _n = dp_fir_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_fir_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
FIRObj_set_state (FIRObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_fir_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_fir_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
FIR_getprop_num_taps (FIRObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->num_taps);
}
static PyObject *
FIR_getprop_is_real (FIRObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "FIR is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_fir_get_is_real (self->handle)));
}

static PyGetSetDef FIR_getset[]
    = { { "num_taps", (getter)FIR_getprop_num_taps, NULL,
          "Number of tap coefficients supplied at creation. The filter length "
          "M; the delay line holds M - 1 samples. For a linear-phase "
          "(symmetric) design the group delay is (M - 1) / 2 samples.\n",
          NULL },
        { "is_real", (getter)FIR_getprop_is_real, NULL,
          "True when the filter was created with real-valued tap "
          "coefficients. Real-tap filters (dp_fir_create_real) use a cheaper "
          "inner loop: 1 FMA/tap versus the 2 FMA + lane permute required for "
          "complex multiplication. Use this flag to confirm which constructor "
          "path was used at runtime.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
FIRObj_destroy (FIRObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_fir_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
FIRObj_enter (FIRObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
FIRObj_exit (FIRObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_fir_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef FIRObj_methods[] = {
  { "reset", (PyCFunction)FIRObj_reset, METH_NOARGS,
    "Zero the delay line; preserve taps and scratch capacity. After a\n"
    "reset the filter behaves identically to a freshly constructed instance\n"
    "of the same length, without paying the allocation cost again. Call this\n"
    "between unrelated signal segments to prevent inter-segment leakage\n"
    "through the delay line.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.filter import FIR\n"
    ">>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)\n"
    ">>> fir = FIR(taps)\n"
    ">>> x = np.array([1+0j, 0+0j, 0+0j], dtype=np.complex64)\n"
    ">>> _ = fir.execute(x)\n"
    ">>> fir.reset()\n"
    ">>> y = fir.execute(x)\n"
    ">>> [round(float(v.real), 4) for v in y]\n"
    "[0.25, 0.5, 0.25]\n" },

  { "execute", (PyCFunction)(void *)FIRObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, out) -> ndarray\n"
    "\n"
    "Filter n_in CF32 samples and write the results to out. Each output\n"
    "sample is the inner product of the tap vector with the current delay\n"
    "line. The delay line is updated with each input sample so state carries\n"
    "over across successive calls — process frames of any size without gaps\n"
    "or overlap. The scratch buffer is grown lazily on the first call and\n"
    "reused on subsequent calls of the same size.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input array of n_in CF32 samples.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; caller must provide space for n_in CF32 values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of output samples written: n_in on success; 0 if any pointer\n"
    "    is NULL, n_in is 0, or growing the scratch buffer fails (state is\n"
    "    then unchanged).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.filter import FIR\n"
    ">>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)\n"
    ">>> fir = FIR(taps)\n"
    ">>> x = np.array([1+0j, 0+0j, 0+0j], dtype=np.complex64)\n"
    ">>> y = fir.execute(x)\n"
    ">>> y.dtype\n"
    "dtype('complex64')\n"
    ">>> y.shape\n"
    "(3,)\n"
    ">>> [round(float(v.real), 4) for v in y]\n"
    "[0.25, 0.5, 0.25]\n" },
  { "execute_max_out", (PyCFunction)FIRObj_execute_max_out, METH_NOARGS,
    "execute_max_out() -> int\n"
    "\n"
    "Always 0 -- FIR is a 1:1 transform, not a bounded-capacity one.\n"
    "\n"
    "dp_fir_execute() always writes exactly n_in samples; there is no\n"
    "call-independent upper bound smaller than the input length for this\n"
    "function to report. An `out=` buffer must be sized to exactly `len(x)`,\n"
    "not to this function's return value.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0, always.\n" },
  { "state_bytes", (PyCFunction)FIRObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the FIR has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)FIRObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the FIR has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)FIRObj_set_state, METH_O,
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
    "``RuntimeError`` if the FIR has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)FIRObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)FIRObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a FIR be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "FIR\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)FIRObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the FIR.\n"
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

static PyTypeObject FIRObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.filter.FIR",
  .tp_basicsize                           = sizeof (FIRObject),
  .tp_dealloc                             = (destructor)FIRObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a FIR filter from complex CF32 tap coefficients. Implements a\n"
    "direct-form FIR convolution: `y[n]` = sum_k `h[k]`*`x[n-k]`. The tap "
    "array\n"
    "is copied at creation; the caller may free it afterward. Use\n"
    "dp_fir_create_real() instead when all imaginary parts are zero — that "
    "path\n"
    "costs 1 FMA/tap versus 2 FMA + permute + mul here.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "taps : NDArray[np.complex64]\n"
    "    Array of taps_len CF32 coefficients (I+jQ each), copied.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.filter import FIR\n"
    ">>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)\n"
    ">>> fir = FIR(taps)\n"
    ">>> fir.num_taps\n"
    "3\n"
    ">>> fir.is_real\n"
    "False\n",
  .tp_methods = FIRObj_methods,
  .tp_getset  = FIR_getset,
  .tp_new     = FIRObj_new,
  .tp_init    = (initproc)FIRObj_init,
};
