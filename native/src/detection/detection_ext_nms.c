/* jm:generated detection_ext_nms.c */
/*
 * detection_ext_nms.c — NMS type for the detection module.
 *
 * Included by detection_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in detection_ext_nms_extra.c.
 * Do NOT compile this file directly — only detection_ext.c is compiled.
 */
/* ======================================================== */
/* NMSObject — wraps dp_nms_state_t *       */
/* ======================================================== */

#include "doppler/nms/nms_core.h"

typedef struct
{
  PyObject_HEAD dp_nms_state_t *handle;
} NMSObject;

static void
NMSObj_dealloc (NMSObject *self)
{
  if (self->handle)
    dp_nms_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
NMSObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  NMSObject *self = (NMSObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
NMSObj_init (NMSObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]       = { "half_width", "floor", NULL };
  PyObject          *half_width_obj = NULL;
  unsigned long long half_width_raw = 0;
  float              floor          = -INFINITY;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|Of", kwlist, &half_width_obj,
                                    &floor))
    return -1;
  if (half_width_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (half_width_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      half_width_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((half_width_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || half_width_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "half_width: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t half_width = (size_t)half_width_raw;
  self->handle      = dp_nms_create (half_width, floor);
  if (!self->handle)
    {
      PyErr_SetString (PyExc_MemoryError, "dp_nms_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
NMSObj_update (NMSObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  PyObject *in_obj = NULL;
  if (!PyArg_ParseTuple (args, "O", &in_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_nms_update_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "NMS.update: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT64);
  PyObject *arr1  = PyArray_SimpleNew (1, &_adim, NPY_FLOAT);
  if (!arr0 || !arr1)
    {
      Py_XDECREF (arr0);
      Py_XDECREF (arr1);
      Py_DECREF (in_arr);
      return NULL;
    }
  uint64_t *_d0 = (uint64_t *)PyArray_DATA ((PyArrayObject *)arr0);
  float    *_d1 = (float *)PyArray_DATA ((PyArrayObject *)arr1);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t n_out
      = dp_nms_update (self->handle, (const float *)PyArray_DATA (in_arr),
                       (size_t)n, _d0, _d1, _cap);
  Py_DECREF (in_arr);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_SetString (PyExc_ValueError, "update failed");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_Format (PyExc_RuntimeError,
                    "NMS.update: wrote %zu elements into a buffer of %zu",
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
NMSObj_flush (NMSObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_nms_flush_max_out (self->handle);
  size_t _cap  = dp_nms_flush_max_out (self->handle);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "NMS.flush: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT64);
  PyObject *arr1  = PyArray_SimpleNew (1, &_adim, NPY_FLOAT);
  if (!arr0 || !arr1)
    {
      Py_XDECREF (arr0);
      Py_XDECREF (arr1);
      return NULL;
    }
  uint64_t *_d0 = (uint64_t *)PyArray_DATA ((PyArrayObject *)arr0);
  float    *_d1 = (float *)PyArray_DATA ((PyArrayObject *)arr1);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t n_out = dp_nms_flush (self->handle, _d0, _d1, _cap);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_SetString (PyExc_ValueError, "flush failed");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      Py_DECREF (arr1);
      PyErr_Format (PyExc_RuntimeError,
                    "NMS.flush: wrote %zu elements into a buffer of %zu",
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
NMSObj_reset (NMSObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_nms_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
NMSObj_state_bytes (NMSObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_nms_state_bytes (self->handle));
}

static PyObject *
NMSObj_get_state (NMSObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t    _n = dp_nms_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_nms_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
NMSObj_set_state (NMSObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  if ((size_t)PyBytes_GET_SIZE (arg) != dp_nms_state_bytes (self->handle))
    {
      PyErr_SetString (PyExc_ValueError, "state blob size mismatch");
      return NULL;
    }
  if (dp_nms_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
NMS_getprop_floor (NMSObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((double)dp_nms_get_floor (self->handle));
}
static int
NMS_setprop_floor (NMSObject *self, PyObject *value, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return -1;
    }
  float v = 0.0f;
  if (!PyArg_Parse (value, "f", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return -1;
    }
  dp_nms_set_floor (self->handle, v);
  return 0;
}
static PyObject *
NMS_getprop_half_width (NMSObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_nms_get_half_width (self->handle));
}

static PyGetSetDef NMS_getset[]
    = { { "floor", (getter)NMS_getprop_floor, (setter)NMS_setprop_floor,
          "The floor: samples at or below it are never peaks. It applies to "
          "samples that arrive after the call; samples already consumed keep "
          "their decision. Saved in the state blob, so a restored object "
          "judges its next samples against the same floor.\n",
          NULL },
        { "half_width", (getter)NMS_getprop_half_width, NULL,
          "The half-width W the object was created with: a centre's decision "
          "sees W samples on each side.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
NMSObj_destroy (NMSObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_nms_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
NMSObj_enter (NMSObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
NMSObj_exit (NMSObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_nms_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef NMSObj_methods[] = {

  { "update", (PyCFunction)NMSObj_update, METH_VARARGS,
    "update(x) -> tuple[ndarray, ndarray]\n"
    "\n"
    "Feed a block of samples and return the peaks they confirm, as a "
    "(indices, values) pair. Peaks are confirmed half_width samples late; "
    "call flush() at the end of a stream.\n"
    "\n"
    "Each call decides n centres (or fewer, while the stream is shorter than\n"
    "W+1), so it emits at most ceil(n/(W+1)) peaks. Peaks are written in\n"
    "index order.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float32]\n"
    "    n samples; read once.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "tuple[NDArray[np.uint64], NDArray[np.float32]]\n"
    "    The peaks are written to out_idx and out_val. The return value is\n"
    "    their count, or SIZE_MAX if max_out is below ceil(n/(W+1)). A\n"
    "    refusal consumes nothing and writes nothing; retry with a larger\n"
    "    buffer and get the same output.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``update failed``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> import numpy as np\n"
    "    >>> from doppler.detection import NMS\n"
    "    >>> obj = NMS()\n"
    "    >>> y = obj.update(1.0)\n" },
  { "flush", (PyCFunction)NMSObj_flush, METH_NOARGS,
    "flush() -> tuple[ndarray, ndarray]\n"
    "\n"
    "Confirm the trailing centres with no samples to their right, as a "
    "(indices, values) pair, then leave the object open at the next index.\n"
    "\n"
    "Decides the last W centres (fewer if the stream is shorter), then\n"
    "leaves the object open: the window is empty, the index keeps running,\n"
    "and samples after the flush have no left neighbours, as at stream\n"
    "start. A second flush emits nothing.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "tuple[NDArray[np.uint64], NDArray[np.float32]]\n"
    "    The peaks are written to out_idx and out_val, at most one for W >=\n"
    "    1 and none for W = 0. The return value is their count, or SIZE_MAX\n"
    "    if max_out is below that bound.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``flush failed``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> import numpy as np\n"
    "    >>> from doppler.detection import NMS\n"
    "    >>> obj = NMS()\n"
    "    >>> y = obj.flush()\n" },
  { "reset", (PyCFunction)NMSObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Restart the stream at absolute index 0, keeping the floor and the "
    "half-width. Clears the window and forgets any NaN, as a new object "
    "would.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> nms = NMS(half_width=1, floor=4.0)\n"
    ">>> idx, val = nms.update((1.0, 9.0, 1.0))\n"
    ">>> idx.item(0)\n"
    "1\n"
    ">>> nms.reset()\n"
    ">>> idx, val = nms.update((1.0, 9.0, 1.0))\n"
    ">>> idx.item(0)\n"
    "1\n"
    "\n"
    "Clears the window, forgets any NaN, and resets the index counter.\n"
    "\n"
    "Examples -------- >>> nms = NMS(half_width=1, floor=4.0) >>> idx, val =\n"
    "nms.update((1.0, 9.0, 1.0)) >>> idx.item(0) 1 >>> nms.reset() >>> idx,\n"
    "val = nms.update((1.0, 9.0, 1.0)) >>> idx.item(0) 1\n"
    "\n"
    "Examples\n"
    "--------\n"
    "    >>> from doppler.detection import NMS\n"
    "    >>> obj = NMS()\n"
    "    >>> obj.reset()\n" },
  { "state_bytes", (PyCFunction)NMSObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the NMS has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)NMSObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the NMS has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)NMSObj_set_state, METH_O,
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
    "``RuntimeError`` if the NMS has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)NMSObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)NMSObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a NMS be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NMS\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)NMSObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the NMS.\n"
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

static PyTypeObject NMSObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.detection.NMS",
  .tp_basicsize                           = sizeof (NMSObject),
  .tp_dealloc                             = (destructor)NMSObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc     = "Create an NMS object with half-width half_width and floor.\n"
                "\n"
                "Parameters\n"
                "----------\n"
                "half_width : int, default 0\n"
                "    W, the number of samples on each side of a centre that take "
                "part in its\n"
                "    decision. Zero is valid: every above-floor sample is a peak, "
                "with no\n"
                "    latency.\n"
                "floor : float, default -INFINITY\n"
                "    Samples at or below this value are never peaks and are not "
                "compared.\n"
                "    Pass -INFINITY for pure NMS.\n"
                "\n"
                "Examples\n"
                "--------\n"
                "Create with defaults:\n"
                "\n"
                ">>> from doppler.detection import NMS\n"
                ">>> obj = NMS()\n",
  .tp_methods = NMSObj_methods,
  .tp_getset  = NMS_getset,
  .tp_new     = NMSObj_new,
  .tp_init    = (initproc)NMSObj_init,
};
