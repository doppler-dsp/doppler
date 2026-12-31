/* jm:generated cvt_ext_f32_to_i32.c */
/*
 * cvt_ext_f32_to_i32.c — F32ToI32 type for the cvt module.
 *
 * Included by cvt_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in cvt_ext_f32_to_i32_extra.c.
 * Do NOT compile this file directly — only cvt_ext.c is compiled.
 */
/* ======================================================== */
/* F32ToI32Object — wraps dp_f32_to_i32_state_t *       */
/* ======================================================== */

#include "doppler/f32_to_i32/f32_to_i32_core.h"

typedef struct
{
  PyObject_HEAD dp_f32_to_i32_state_t *handle;
} F32ToI32Object;

static void
F32ToI32Obj_dealloc (F32ToI32Object *self)
{
  if (self->handle)
    dp_f32_to_i32_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
F32ToI32Obj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  F32ToI32Object *self = (F32ToI32Object *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
F32ToI32Obj_init (F32ToI32Object *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "scale", NULL };
  float        scale    = 2147483648.0f;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|f", kwlist, &scale))
    return -1;
  self->handle = dp_f32_to_i32_create (scale);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "F32ToI32: scale must be positive and finite");
      return -1;
    }
  return 0;
}

static PyObject *
F32ToI32Obj_reset (F32ToI32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  dp_f32_to_i32_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
F32ToI32_step (F32ToI32Object *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  float x;
  if (!PyArg_ParseTuple (args, "f", &x))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  int32_t y = dp_f32_to_i32_step (self->handle, x);
  return PyLong_FromLong ((long)y);
}

static PyObject *
F32ToI32_steps (F32ToI32Object *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj   = NULL;
  PyObject    *out_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", kwlist, &in_obj,
                                    &out_obj))
    return NULL;

  PyArrayObject *in_arr = (PyArrayObject *)jm_array_arg (
      in_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    return NULL;

  Py_ssize_t n = PyArray_SIZE (in_arr);

  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_INT32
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
          out_obj, NPY_INT32, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE,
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
          PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
          return NULL;
        }
      dp_f32_to_i32_steps (self->handle, (const float *)PyArray_DATA (in_arr),
                           (int32_t *)PyArray_DATA (out_arr), (size_t)n);
      Py_DECREF (in_arr);
      return (PyObject *)out_arr;
    }

  npy_intp  dims[]  = { n };
  PyObject *out_arr = PyArray_SimpleNew (1, dims, NPY_INT32);
  if (!out_arr)
    {
      Py_DECREF (in_arr);
      return NULL;
    }

  if (!self->handle)
    {
      Py_DECREF (in_arr);
      Py_DECREF (out_arr);
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  dp_f32_to_i32_steps (self->handle, (const float *)PyArray_DATA (in_arr),
                       (int32_t *)PyArray_DATA ((PyArrayObject *)out_arr),
                       (size_t)n);

  Py_DECREF (in_arr);
  return out_arr;
}

static PyObject *
F32ToI32Obj_state_bytes (F32ToI32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_f32_to_i32_state_bytes (self->handle));
}

static PyObject *
F32ToI32Obj_get_state (F32ToI32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  size_t    _n = dp_f32_to_i32_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_f32_to_i32_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
F32ToI32Obj_set_state (F32ToI32Object *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_f32_to_i32_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_f32_to_i32_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
F32ToI32_getprop_clipped (F32ToI32Object *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "F32ToI32 is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(self->handle->clipped));
}

static PyGetSetDef F32ToI32_getset[]
    = { { "clipped", (getter)F32ToI32_getprop_clipped, NULL,
          "True if any sample has been saturated since the last reset().\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
F32ToI32Obj_destroy (F32ToI32Object *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_f32_to_i32_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
F32ToI32Obj_enter (F32ToI32Object *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
F32ToI32Obj_exit (F32ToI32Object *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_f32_to_i32_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef F32ToI32Obj_methods[] = {
  { "reset", (PyCFunction)F32ToI32Obj_reset, METH_NOARGS,
    "Clear the sticky clip flag, starting a fresh saturation history.\n"
    "\n"
    "Zeroes clipped so a subsequent clipped query reflects only samples seen\n"
    "after this call; scale is preserved. Call it at a buffer or segment\n"
    "boundary so a saturation on one block does not leak into the next.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import F32ToI32\n"
    ">>> c = F32ToI32()\n"
    ">>> c.step(9.0)          # out of range -> saturates, latches clipped\n"
    "2147483647\n"
    ">>> c.reset()            # forget the clip history\n"
    ">>> c.clipped\n"
    "False\n" },
  { "step", (PyCFunction)F32ToI32_step, METH_VARARGS,
    "step(x) -> int32_t\n"
    "\n"
    "Scale one float sample by scale, round, and saturate to int32.\n"
    "\n"
    "Computes round(x * scale), clamps to the int32 range `[-2147483648,\n"
    "2147483647]`, and latches the sticky clipped flag if the scaled value\n"
    "fell outside that range before clamping. At the default scale of 2^31 a\n"
    "normalised `[-1, +1]` input maps to the full 32-bit code range.\n"
    "\n"
    "Unlike its int8 and int16 siblings this works in double throughout.\n"
    "INT32_MAX is not representable as a float — 2147483647.0f rounds UP to\n"
    "2^31 — so a float `fminf(s, 2147483647.0f)` clamps to a value one past\n"
    "the range it is trying to enforce, and the following lround()\n"
    "overflows. The float32 input still bounds the useful precision at 24\n"
    "bits; the double is there to make the CLAMP exact, not to invent\n"
    "significance.\n"
    "\n"
    "A NaN input counts as clipped: it latches clipped and returns the\n"
    "negative full-scale code, -2147483648.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    Input sample, normally a normalised float in `[-1, +1]`.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Saturated int32 code in `[-2147483648, 2147483647]`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import F32ToI32\n"
    ">>> c = F32ToI32(scale=2147483648.0)  # normalised float -> full-scale\n"
    ">>> c.step(0.5)                       # 0.5 * 2**31\n"
    "1073741824\n"
    ">>> c.step(2.0)                       # beyond +1.0 -> saturates to max\n"
    "2147483647\n"
    ">>> c.clipped                         # sticky flag latched by the clip\n"
    "True\n"
    "\n" },
  { "steps", (PyCFunction)(void *)F32ToI32_steps, METH_VARARGS | METH_KEYWORDS,
    "steps(x[, out]) -> ndarray\n"
    "\n"
    "Process a block of float samples to int32.\n"
    "\n"
    "Applies step() to every element. The clipped flag is updated\n"
    "cumulatively across the block — a single saturating sample raises it\n"
    "for the entire call. In C, output must be a caller-owned array of at\n"
    "least n elements (NULL is not accepted). From Python it is the optional\n"
    "`out=` array; the binding allocates a fresh one when omitted.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float32]\n"
    "    Input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int32]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.cvt import F32ToI32\n"
    ">>> import numpy as np\n"
    ">>> x = np.array([0.0, 0.25, -1.0], dtype=np.float32)\n"
    ">>> F32ToI32().steps(x).tolist()   # scale=2**31 -> full-scale int32\n"
    "[0, 536870912, -2147483648]\n"
    "\n" },

  { "state_bytes", (PyCFunction)F32ToI32Obj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the F32ToI32 has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)F32ToI32Obj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the F32ToI32 has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)F32ToI32Obj_set_state, METH_O,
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
    "``RuntimeError`` if the F32ToI32 has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)F32ToI32Obj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)F32ToI32Obj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a F32ToI32 be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "F32ToI32\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)F32ToI32Obj_exit, METH_VARARGS,
    "Exit a context manager, releasing the F32ToI32.\n"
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

static PyTypeObject F32ToI32ObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.cvt.F32ToI32",
  .tp_basicsize                           = sizeof (F32ToI32Object),
  .tp_dealloc                             = (destructor)F32ToI32Obj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a f32_to_i32 instance.\n"
    "\n"
    "Allocates state and stores scale. The clipped flag is initialised to 0.\n"
    "Returns NULL for a scale that is not positive and finite, which is the "
    "only\n"
    "failure a caller can cause; the allocation itself aborts on exhaustion\n"
    "(dp_xcalloc) rather than handing back an unwind path no test can reach.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "scale : float, default 2147483648.0\n"
    "    Multiply factor applied before rounding and saturation (default:\n"
    "    2147483648.0f). Use 2^31 to convert a normalised `[-1, +1]` signal "
    "to\n"
    "    the full 32-bit range.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``F32ToI32: scale "
    "must\n"
    "    be positive and finite``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "Create with defaults:\n"
    "\n"
    ">>> from doppler.cvt import F32ToI32\n"
    ">>> obj = F32ToI32()\n",
  .tp_methods = F32ToI32Obj_methods,
  .tp_getset  = F32ToI32_getset,
  .tp_new     = F32ToI32Obj_new,
  .tp_init    = (initproc)F32ToI32Obj_init,
};
