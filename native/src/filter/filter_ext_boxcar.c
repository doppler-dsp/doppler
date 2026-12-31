/* jm:generated filter_ext_boxcar.c */
/*
 * filter_ext_boxcar.c — MovingAverage type for the filter module.
 *
 * Included by filter_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in filter_ext_boxcar_extra.c.
 * Do NOT compile this file directly — only filter_ext.c is compiled.
 */
/* ======================================================== */
/* MovingAverageObject — wraps dp_boxcar_state_t *       */
/* ======================================================== */

#include "doppler/boxcar/boxcar_core.h"

typedef struct
{
  PyObject_HEAD dp_boxcar_state_t *handle;
} MovingAverageObject;

static void
MovingAverageObj_dealloc (MovingAverageObject *self)
{
  if (self->handle)
    dp_boxcar_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
MovingAverageObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  MovingAverageObject *self = (MovingAverageObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
MovingAverageObj_init (MovingAverageObject *self, PyObject *args,
                       PyObject *kwds)
{
  static char       *kwlist[] = { "len", "gain", NULL };
  PyObject          *len_obj  = NULL;
  unsigned long long len_raw  = 4;
  double             gain     = 1.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|Od", kwlist, &len_obj,
                                    &gain))
    return -1;
  if (len_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (len_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      len_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((len_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || len_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "len: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t len   = (size_t)len_raw;
  self->handle = dp_boxcar_create (len, gain);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "MovingAverage: len must be 1 to 64 samples");
      return -1;
    }
  return 0;
}

static PyObject *
MovingAverage_step (MovingAverageObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  Py_complex x_raw = { 0.0, 0.0 };
  if (!PyArg_ParseTuple (args, "D", &x_raw))
    return NULL;
  float _Complex x = (float)x_raw.real + (float)x_raw.imag * I;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  float _Complex y = dp_boxcar_step (self->handle, x);
  return PyComplex_FromDoubles ((double)crealf (y), (double)cimagf (y));
}

static PyObject *
MovingAverage_steps (MovingAverageObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj   = NULL;
  PyObject    *out_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", kwlist, &in_obj,
                                    &out_obj))
    return NULL;

  PyArrayObject *in_arr = (PyArrayObject *)jm_array_arg (
      in_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    return NULL;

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
      PyArrayObject *out_arr = (PyArrayObject *)jm_array_arg (
          out_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE,
          "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      if (PyArray_SIZE (out_arr) != n)
        {
          PyErr_Format (PyExc_ValueError, "out length %zd != input length %zd",
                        (Py_ssize_t)PyArray_SIZE (out_arr), (Py_ssize_t)n);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (in_arr);
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
          return NULL;
        }
      dp_boxcar_steps (self->handle,
                       (const float _Complex *)PyArray_DATA (in_arr),
                       (float _Complex *)PyArray_DATA (out_arr), (size_t)n);
      Py_DECREF (in_arr);
      return (PyObject *)out_arr;
    }

  npy_intp  dims[]  = { n };
  PyObject *out_arr = PyArray_SimpleNew (1, dims, NPY_COMPLEX64);
  if (!out_arr)
    {
      Py_DECREF (in_arr);
      return NULL;
    }

  if (!self->handle)
    {
      Py_DECREF (in_arr);
      Py_DECREF (out_arr);
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  dp_boxcar_steps (self->handle, (const float _Complex *)PyArray_DATA (in_arr),
                   (float _Complex *)PyArray_DATA ((PyArrayObject *)out_arr),
                   (size_t)n);

  Py_DECREF (in_arr);
  return out_arr;
}

static PyObject *
MovingAverageObj_reset (MovingAverageObject *self,
                        PyObject            *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  dp_boxcar_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
MovingAverageObj_state_bytes (MovingAverageObject *self,
                              PyObject            *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_boxcar_state_bytes (self->handle));
}

static PyObject *
MovingAverageObj_get_state (MovingAverageObject *self,
                            PyObject            *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  size_t    _n = dp_boxcar_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_boxcar_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
MovingAverageObj_set_state (MovingAverageObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_boxcar_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_boxcar_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
MovingAverage_getprop_len (MovingAverageObject *self,
                           void                *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->len);
}
static PyObject *
MovingAverage_getprop_gain (MovingAverageObject *self,
                            void                *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_boxcar_get_gain (self->handle));
}
static int
MovingAverage_setprop_gain (MovingAverageObject *self, PyObject *value,
                            void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MovingAverage is destroyed");
      return -1;
    }
  dp_boxcar_set_gain (self->handle, v);
  return 0;
}

static PyGetSetDef MovingAverage_getset[]
    = { { "len", (getter)MovingAverage_getprop_len, NULL,
          "window length (1 .. DP_BOXCAR_MAX_LEN).\n", NULL },
        { "gain", (getter)MovingAverage_getprop_gain,
          (setter)MovingAverage_setprop_gain, "Current output gain.\n", NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
MovingAverageObj_destroy (MovingAverageObject *self,
                          PyObject            *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_boxcar_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
MovingAverageObj_enter (MovingAverageObject *self,
                        PyObject            *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
MovingAverageObj_exit (MovingAverageObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_boxcar_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef MovingAverageObj_methods[] = {
  { "step", (PyCFunction)MovingAverage_step, METH_VARARGS,
    "step(x) -> float _Complex\n"
    "\n"
    "Slide the window by one sample; return the gained moving average.\n"
    "\n"
    "O(1): add x, drop the sample leaving the window, return `acc · scale`\n"
    "(= `gain · acc / len`) — one multiply.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : complex\n"
    "    One input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "complex\n"
    "    The gained window mean after admitting x.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.filter import MovingAverage\n"
    ">>> ma = MovingAverage(2)   # 2-sample sliding window, unit gain\n"
    ">>> [round(ma.step(v).real, 4) for v in (1 + 0j, 3 + 0j, 3 + 0j)]\n"
    "[0.5, 2.0, 3.0]\n"
    "\n" },
  { "steps", (PyCFunction)(void *)MovingAverage_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x[, out]) -> ndarray\n"
    "\n"
    "Filter a block: write the gained moving average of each sample.\n"
    "\n"
    "Applies dp_boxcar_step() to each input sample in turn, so the window\n"
    "sum and ring carry across the block exactly as they would sample by\n"
    "sample — a stream can be processed in frames of any size with no seam.\n"
    "Immediately after a reset the first len-1 outputs average over a\n"
    "partial (still filling) window and ramp in.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.filter import MovingAverage\n"
    ">>> ma = MovingAverage(3)                          # 3-sample window\n"
    ">>> x = np.ones(5, np.complex64)                   # unit step input\n"
    ">>> [round(v, 4) for v in ma.steps(x).real.tolist()]\n"
    "[0.3333, 0.6667, 1.0, 1.0, 1.0]\n"
    "\n" },

  { "reset", (PyCFunction)MovingAverageObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Clear the window (zero the ring and the running sum); keep the "
    "configured length and gain.\n"
    "\n"
    "Returns the filter to its just-constructed state: the delay ring and\n"
    "the running window sum are zeroed while len and gain are preserved, so\n"
    "the next len-1 outputs ramp in over a partial window exactly as they\n"
    "did on a fresh instance. Call it at a segment boundary so samples from\n"
    "one capture do not average into an unrelated next one.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.filter import MovingAverage\n"
    ">>> ma = MovingAverage(2)                         # 2-sample window\n"
    ">>> _ = ma.steps(np.ones(4, np.complex64))        # fill the window\n"
    ">>> ma.reset()                                    # clear it\n"
    ">>> round(ma.step(1 + 0j).real, 4)                # ramps in from empty\n"
    "0.5\n" },
  { "state_bytes", (PyCFunction)MovingAverageObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the MovingAverage has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)MovingAverageObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the MovingAverage has already been\n"
    "destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)MovingAverageObj_set_state, METH_O,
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
    "``RuntimeError`` if the MovingAverage has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)MovingAverageObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)MovingAverageObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a MovingAverage be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MovingAverage\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)MovingAverageObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the MovingAverage.\n"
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

static PyTypeObject MovingAverageObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.filter.MovingAverage",
  .tp_basicsize                           = sizeof (MovingAverageObject),
  .tp_dealloc = (destructor)MovingAverageObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc     = "MovingAverage component.\n"
                "\n"
                "Parameters\n"
                "----------\n"
                "len : int, default 4\n"
                "    len constructor parameter.\n"
                "gain : float, default 1.0\n"
                "    gain constructor parameter.\n"
                "\n"
                "Raises\n"
                "------\n"
                "ValueError\n"
                "    If construction fails. The exception message is "
                "``MovingAverage: len\n"
                "    must be 1 to 64 samples``.\n"
                "\n"
                "Examples\n"
                "--------\n"
                "Create with defaults:\n"
                "\n"
                ">>> from doppler.filter import MovingAverage\n"
                ">>> obj = MovingAverage()\n",
  .tp_methods = MovingAverageObj_methods,
  .tp_getset  = MovingAverage_getset,
  .tp_new     = MovingAverageObj_new,
  .tp_init    = (initproc)MovingAverageObj_init,
};
