/* jm:generated cvt_ext_i8_to_f32.c */
/*
 * cvt_ext_i8_to_f32.c — I8ToF32 type for the cvt module.
 *
 * Included by cvt_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in cvt_ext_i8_to_f32_extra.c.
 * Do NOT compile this file directly — only cvt_ext.c is compiled.
 */
/* ======================================================== */
/* I8ToF32Object — wraps dp_i8_to_f32_state_t *       */
/* ======================================================== */

#include "doppler/i8_to_f32/i8_to_f32_core.h"

typedef struct
{
  PyObject_HEAD dp_i8_to_f32_state_t *handle;
} I8ToF32Object;

static void
I8ToF32Obj_dealloc (I8ToF32Object *self)
{
  if (self->handle)
    dp_i8_to_f32_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
I8ToF32Obj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  I8ToF32Object *self = (I8ToF32Object *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
I8ToF32Obj_init (I8ToF32Object *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "scale", NULL };
  float        scale    = 128.0f;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|f", kwlist, &scale))
    return -1;
  self->handle = dp_i8_to_f32_create (scale);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "I8ToF32: scale must be positive and finite");
      return -1;
    }
  return 0;
}

static PyObject *
I8ToF32Obj_reset (I8ToF32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I8ToF32 is destroyed");
      return NULL;
    }
  dp_i8_to_f32_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
I8ToF32_step (I8ToF32Object *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I8ToF32 is destroyed");
      return NULL;
    }
  int x_raw = 0;
  if (!PyArg_ParseTuple (args, "i", &x_raw))
    return NULL;
  if (x_raw < (int)INT8_MIN || x_raw > (int)INT8_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "x: %lld is out of range for int8_t [%lld, %lld]",
                    (long long)x_raw, (long long)INT8_MIN,
                    (long long)INT8_MAX);
      return NULL;
    }
  int8_t x = (int8_t)x_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I8ToF32 is destroyed");
      return NULL;
    }
  float y = dp_i8_to_f32_step (self->handle, x);
  return PyFloat_FromDouble ((double)y);
}

static PyObject *
I8ToF32_steps (I8ToF32Object *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I8ToF32 is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj   = NULL;
  PyObject    *out_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", kwlist, &in_obj,
                                    &out_obj))
    return NULL;

  PyArrayObject *in_arr = (PyArrayObject *)jm_array_arg (
      in_obj, NPY_INT8, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    return NULL;

  Py_ssize_t n = PyArray_SIZE (in_arr);

  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_FLOAT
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
          out_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE,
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
          PyErr_SetString (PyExc_RuntimeError, "I8ToF32 is destroyed");
          return NULL;
        }
      dp_i8_to_f32_steps (self->handle, (const int8_t *)PyArray_DATA (in_arr),
                          (float *)PyArray_DATA (out_arr), (size_t)n);
      Py_DECREF (in_arr);
      return (PyObject *)out_arr;
    }

  npy_intp  dims[]  = { n };
  PyObject *out_arr = PyArray_SimpleNew (1, dims, NPY_FLOAT);
  if (!out_arr)
    {
      Py_DECREF (in_arr);
      return NULL;
    }

  if (!self->handle)
    {
      Py_DECREF (in_arr);
      Py_DECREF (out_arr);
      PyErr_SetString (PyExc_RuntimeError, "I8ToF32 is destroyed");
      return NULL;
    }
  dp_i8_to_f32_steps (self->handle, (const int8_t *)PyArray_DATA (in_arr),
                      (float *)PyArray_DATA ((PyArrayObject *)out_arr),
                      (size_t)n);

  Py_DECREF (in_arr);
  return out_arr;
}

static PyObject *
I8ToF32Obj_destroy (I8ToF32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_i8_to_f32_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
I8ToF32Obj_enter (I8ToF32Object *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
I8ToF32Obj_exit (I8ToF32Object *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_i8_to_f32_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef I8ToF32Obj_methods[] = {
  { "reset", (PyCFunction)I8ToF32Obj_reset, METH_NOARGS,
    "No-op reset, provided only for lifecycle symmetry.\n"
    "\n"
    "No mutable state exists beyond the immutable iscale, so there is\n"
    "nothing to clear; the method exists so every converter in the module\n"
    "presents the same create / step / reset / destroy lifecycle.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import I8ToF32\n"
    ">>> c = I8ToF32()\n"
    ">>> c.reset()           # stateless converter -> reset is a no-op\n"
    ">>> round(c.step(-128), 4)\n"
    "-1.0\n" },
  { "step", (PyCFunction)I8ToF32_step, METH_VARARGS,
    "step(x) -> float\n"
    "\n"
    "Convert one signed int8 sample to a normalised float via 1/scale.\n"
    "\n"
    "Returns (float)x * iscale, a single multiply on the hot path. At the\n"
    "default scale of 128 the full int8 range recovers `[-1.0, ~+1.0)` — the\n"
    "front end of a signed 8-bit IQ path (e.g. a HackRF `cs8` stream) into\n"
    "normalised floats.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : int\n"
    "    Signed int8 code in `[-128, 127]`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Normalised float, `x / scale`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import I8ToF32\n"
    ">>> c = I8ToF32(scale=128.0)   # signed 8-bit -> normalised float\n"
    ">>> round(c.step(64), 4)        # 64 / 128\n"
    "0.5\n"
    ">>> round(c.step(-128), 4)      # full-negative code -> -1.0\n"
    "-1.0\n"
    "\n" },
  { "steps", (PyCFunction)(void *)I8ToF32_steps, METH_VARARGS | METH_KEYWORDS,
    "steps(x[, out]) -> ndarray\n"
    "\n"
    "Process a block of int8 samples to float32.\n"
    "\n"
    "Applies step() to every element. In C, output must be non-NULL; the\n"
    "Python binding allocates a fresh array when no `out=` is passed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.int8] | bytes | bytearray | memoryview\n"
    "    Input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import I8ToF32\n"
    ">>> import numpy as np\n"
    ">>> I8ToF32().steps(np.array([0, 64, -128], dtype=np.int8)).tolist()\n"
    "[0.0, 0.5, -1.0]\n"
    "\n" },

  { "destroy", (PyCFunction)I8ToF32Obj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)I8ToF32Obj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a I8ToF32 be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "I8ToF32\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)I8ToF32Obj_exit, METH_VARARGS,
    "Exit a context manager, releasing the I8ToF32.\n"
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

static PyTypeObject I8ToF32ObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.cvt.I8ToF32",
  .tp_basicsize                           = sizeof (I8ToF32Object),
  .tp_dealloc                             = (destructor)I8ToF32Obj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc                                 = "Create a i8_to_f32 instance.\n"
                                            "\n"
                                            "Pre-computes iscale = 1.0f / scale.\n"
                                            "\n"
                                            "Parameters\n"
                                            "----------\n"
                                            "scale : float, default 128.0\n"
                                            "    Denominator scale; 1/scale is applied to each sample "
                                            "(default: 128.0f).\n"
                                            "    Use 128.0 to recover normalised floats from a signed 8-bit "
                                            "stream. Must\n"
                                            "    be positive and finite.\n"
                                            "\n"
                                            "Raises\n"
                                            "------\n"
                                            "ValueError\n"
                                            "    If construction fails. The exception message is ``I8ToF32: "
                                            "scale must\n"
                                            "    be positive and finite``.\n"
                                            "\n"
                                            "Examples\n"
                                            "--------\n"
                                            "Create with defaults:\n"
                                            "\n"
                                            ">>> from doppler.cvt import I8ToF32\n"
                                            ">>> obj = I8ToF32()\n",
  .tp_methods                             = I8ToF32Obj_methods,
  .tp_new                                 = I8ToF32Obj_new,
  .tp_init                                = (initproc)I8ToF32Obj_init,
};
