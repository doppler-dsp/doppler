/* jm:generated cvt_ext_i16u64_to_f32.c */
/*
 * cvt_ext_i16u64_to_f32.c — I16U64ToF32 type for the cvt module.
 *
 * Included by cvt_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in cvt_ext_i16u64_to_f32_extra.c.
 * Do NOT compile this file directly — only cvt_ext.c is compiled.
 */
/* ======================================================== */
/* I16U64ToF32Object — wraps dp_i16u64_to_f32_state_t *       */
/* ======================================================== */

#include "doppler/i16u64_to_f32/i16u64_to_f32_core.h"

typedef struct
{
  PyObject_HEAD dp_i16u64_to_f32_state_t *handle;
} I16U64ToF32Object;

static void
I16U64ToF32Obj_dealloc (I16U64ToF32Object *self)
{
  if (self->handle)
    dp_i16u64_to_f32_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
I16U64ToF32Obj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  I16U64ToF32Object *self = (I16U64ToF32Object *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
I16U64ToF32Obj_init (I16U64ToF32Object *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "scale", NULL };
  float        scale    = 32768.0f;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|f", kwlist, &scale))
    return -1;
  self->handle = dp_i16u64_to_f32_create (scale);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "I16U64ToF32: scale must be positive and finite");
      return -1;
    }
  return 0;
}

static PyObject *
I16U64ToF32Obj_reset (I16U64ToF32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I16U64ToF32 is destroyed");
      return NULL;
    }
  dp_i16u64_to_f32_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
I16U64ToF32_step (I16U64ToF32Object *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I16U64ToF32 is destroyed");
      return NULL;
    }
  PyObject          *x_obj = NULL;
  unsigned long long x_raw = 0ULL;
  if (!PyArg_ParseTuple (args, "O", &x_obj))
    return NULL;
  if (x_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (x_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      x_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((x_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || x_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "x: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  uint64_t x = (uint64_t)x_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I16U64ToF32 is destroyed");
      return NULL;
    }
  float y = dp_i16u64_to_f32_step (self->handle, x);
  return PyFloat_FromDouble ((double)y);
}

static PyObject *
I16U64ToF32_steps (I16U64ToF32Object *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "I16U64ToF32 is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj   = NULL;
  PyObject    *out_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", kwlist, &in_obj,
                                    &out_obj))
    return NULL;

  PyArrayObject *in_arr = (PyArrayObject *)jm_array_arg (
      in_obj, NPY_UINT64, NPY_ARRAY_C_CONTIGUOUS, "x");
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
          PyErr_SetString (PyExc_RuntimeError, "I16U64ToF32 is destroyed");
          return NULL;
        }
      dp_i16u64_to_f32_steps (self->handle,
                              (const uint64_t *)PyArray_DATA (in_arr),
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
      PyErr_SetString (PyExc_RuntimeError, "I16U64ToF32 is destroyed");
      return NULL;
    }
  dp_i16u64_to_f32_steps (
      self->handle, (const uint64_t *)PyArray_DATA (in_arr),
      (float *)PyArray_DATA ((PyArrayObject *)out_arr), (size_t)n);

  Py_DECREF (in_arr);
  return out_arr;
}

static PyObject *
I16U64ToF32Obj_destroy (I16U64ToF32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_i16u64_to_f32_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
I16U64ToF32Obj_enter (I16U64ToF32Object *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
I16U64ToF32Obj_exit (I16U64ToF32Object *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_i16u64_to_f32_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef I16U64ToF32Obj_methods[] = {
  { "reset", (PyCFunction)I16U64ToF32Obj_reset, METH_NOARGS,
    "No-op reset, provided only for lifecycle symmetry.\n"
    "\n"
    "No mutable state exists beyond the immutable iscale, so there is\n"
    "nothing to clear; the method exists so every converter in the module\n"
    "presents the same create / step / reset / destroy lifecycle.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import I16U64ToF32\n"
    ">>> c = I16U64ToF32()\n"
    ">>> c.reset()           # stateless converter -> reset is a no-op\n"
    ">>> round(c.step(16384), 4)\n"
    "0.5\n" },
  { "step", (PyCFunction)I16U64ToF32_step, METH_VARARGS,
    "step(x) -> float\n"
    "\n"
    "Unpack a Q15 code from a uint64's low 16 bits to a normalised float.\n"
    "\n"
    "Masks off the lower 16 bits, reinterprets them as a signed int16 (two's\n"
    "complement), then multiplies by iscale — a single multiply after the\n"
    "extraction. The upper 48 bits (which may carry NCO phase-accumulator\n"
    "headroom) are ignored. Exact inverse of F32ToI16U64 at the same scale.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : int\n"
    "    uint64 carrying a Q15 code in its low 16 bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Normalised float recovered from the low-16 Q15 code.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import I16U64ToF32\n"
    ">>> c = I16U64ToF32(scale=32768.0)\n"
    ">>> round(c.step(16384), 4)         # low-16 Q15 16384 -> 0.5\n"
    "0.5\n"
    ">>> round(c.step(0x8000), 4)     # 0x8000 read as -32768 -> -1.0\n"
    "-1.0\n"
    "\n" },
  { "steps", (PyCFunction)(void *)I16U64ToF32_steps,
    METH_VARARGS | METH_KEYWORDS,
    "steps(x[, out]) -> ndarray\n"
    "\n"
    "Process a block of Q15-in-uint64 samples to float32.\n"
    "\n"
    "Applies step() to every element. In C, output must be a caller-owned\n"
    "array of at least n elements (NULL is not accepted). From Python it is\n"
    "the optional `out=` array; the binding allocates a fresh one when\n"
    "omitted.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.uint64]\n"
    "    Input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import I16U64ToF32\n"
    ">>> import numpy as np\n"
    ">>> I16U64ToF32().steps(np.array([0, 16384], dtype=np.uint64)).tolist()\n"
    "[0.0, 0.5]\n"
    "\n" },

  { "destroy", (PyCFunction)I16U64ToF32Obj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)I16U64ToF32Obj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a I16U64ToF32 be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "I16U64ToF32\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)I16U64ToF32Obj_exit, METH_VARARGS,
    "Exit a context manager, releasing the I16U64ToF32.\n"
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

static PyTypeObject I16U64ToF32ObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.cvt.I16U64ToF32",
  .tp_basicsize                           = sizeof (I16U64ToF32Object),
  .tp_dealloc                             = (destructor)I16U64ToF32Obj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an I16U64ToF32 converter (Q15-in-uint64 to float).\n"
    "\n"
    "Pre-computes iscale = 1.0f / scale so the hot step path is a single\n"
    "multiply after the lower-16-bit extraction.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "scale : float, default 32768.0\n"
    "    Denominator scale; 1/scale is applied after sign-extension "
    "(default:\n"
    "    32768.0f). Use 32768.0 to match F32ToI16U64 at its default scale. "
    "Must\n"
    "    be positive and finite.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``I16U64ToF32: "
    "scale\n"
    "    must be positive and finite``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.cvt import I16U64ToF32\n"
    ">>> obj = I16U64ToF32()\n",
  .tp_methods = I16U64ToF32Obj_methods,
  .tp_new     = I16U64ToF32Obj_new,
  .tp_init    = (initproc)I16U64ToF32Obj_init,
};
