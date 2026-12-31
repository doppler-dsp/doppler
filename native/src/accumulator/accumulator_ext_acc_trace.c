/* jm:generated accumulator_ext_acc_trace.c */
/*
 * accumulator_ext_acc_trace.c — AccTrace type for the accumulator module.
 *
 * Included by accumulator_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in accumulator_ext_acc_trace_extra.c.
 * Do NOT compile this file directly — only accumulator_ext.c is compiled.
 */
/* ======================================================== */
/* AccTraceObject — wraps dp_acc_trace_state_t *       */
/* ======================================================== */

#include "doppler/acc_trace/acc_trace_core.h"

typedef struct
{
  PyObject_HEAD dp_acc_trace_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} AccTraceObject;

static void
AccTraceObj_dealloc (AccTraceObject *self)
{
  if (self->handle)
    dp_acc_trace_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
AccTraceObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  AccTraceObject *self = (AccTraceObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
AccTraceObj_init (AccTraceObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[] = { "n", "mode", "alpha", NULL };
  PyObject          *n_obj    = NULL;
  unsigned long long n_raw    = 1024;
  const char        *mode_str = "mean";
  double             alpha    = 0.1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|Osd", kwlist, &n_obj,
                                    &mode_str, &alpha))
    return -1;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t n    = (size_t)n_raw;
  int    mode = 0;
  if (strcmp (mode_str, "mean") == 0)
    mode = DP_ACC_TRACE_MEAN;
  else if (strcmp (mode_str, "exp") == 0)
    mode = DP_ACC_TRACE_EXP;
  else if (strcmp (mode_str, "maxhold") == 0)
    mode = DP_ACC_TRACE_MAXHOLD;
  else if (strcmp (mode_str, "minhold") == 0)
    mode = DP_ACC_TRACE_MINHOLD;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "mode must be one of \"mean\", \"exp\", \"maxhold\", "
                    "\"minhold\", got '%s'",
                    mode_str);
      return -1;
    }
  self->handle = dp_acc_trace_create (n, mode, alpha);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "AccTrace: invalid parameter (need n >= 1 with n * 8 "
                       "bytes addressable, and in exp mode 0 < alpha <= 1)");
      return -1;
    }
  return 0;
}

static PyObject *
AccTraceObj_accumulate (AccTraceObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "p", NULL };
  PyObject    *p_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &p_obj))
    return NULL;
  PyArrayObject *p_arr
      = jm_array_arg (p_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "p");
  if (!p_arr)
    {
      return NULL;
    }
  const float *p     = (const float *)PyArray_DATA (p_arr);
  size_t       p_len = (size_t)PyArray_SIZE (p_arr);
  if (!self->handle)
    {
      Py_DECREF (p_arr);
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  void *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    dp_acc_trace_accumulate (_jm_h, p, p_len);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (p_arr);
      return NULL;
    }
  Py_DECREF (p_arr);
  Py_RETURN_NONE;
}

static PyObject *
AccTraceObj_reset (AccTraceObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  dp_acc_trace_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
AccTraceObj_value_max_out (AccTraceObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_acc_trace_value_max_out (self->handle));
}

static PyObject *
AccTraceObj_value (AccTraceObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_FLOAT
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_FLOAT,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
          return NULL;
        }
      size_t _omax    = dp_acc_trace_value_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
          return NULL;
        }
      size_t n_out = dp_acc_trace_value (
          self->handle, (size_t)n, (float *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "AccTrace.value: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          Py_RETURN_NONE;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_FLOAT,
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
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_acc_trace_value_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "AccTrace.value: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_FLOAT);
  if (!arr0)
    {
      return NULL;
    }
  float *_d0 = (float *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  size_t n_out = dp_acc_trace_value (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "AccTrace.value: wrote %zu elements into a buffer of %zu",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      Py_RETURN_NONE;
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
AccTraceObj_state_bytes (AccTraceObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_acc_trace_state_bytes (self->handle));
}

static PyObject *
AccTraceObj_get_state (AccTraceObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  size_t    _n = dp_acc_trace_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_acc_trace_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
AccTraceObj_set_state (AccTraceObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_acc_trace_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_acc_trace_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
AccTrace_getprop_n (AccTraceObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->n);
}
static PyObject *
AccTrace_getprop_alpha (AccTraceObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->alpha));
}
static int
AccTrace_setprop_alpha (AccTraceObject *self, PyObject *value,
                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return -1;
    }
  int _rc = dp_acc_trace_set_alpha (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "AccTrace: alpha must lie in (0, 1] in exp mode",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
AccTrace_getprop_count (AccTraceObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)((size_t)self->handle->count));
}
static PyObject *
AccTrace_getprop_mode (AccTraceObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AccTrace is destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)((int)self->handle->mode));
}

static PyGetSetDef AccTrace_getset[] = {
  { "n", (getter)AccTrace_getprop_n, NULL, "Trace length (bins).\n", NULL },
  { "alpha", (getter)AccTrace_getprop_alpha, (setter)AccTrace_setprop_alpha,
    "EMA smoothing factor (exp mode).\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_acc_trace_set_alpha`` refuses the value by\n"
    "    returning non-zero. The exception message is ``AccTrace: alpha must\n"
    "    lie in (0, 1] in exp mode``, with the return code appended.\n",
    NULL },
  { "count", (getter)AccTrace_getprop_count, NULL,
    "Frames folded in so far.\n", NULL },
  { "mode", (getter)AccTrace_getprop_mode, NULL, "Reduction mode.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
AccTraceObj_destroy (AccTraceObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      void *_jm_st = self->handle;
      self->handle = NULL;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->handle = _jm_st;
          return NULL;
        }
      dp_acc_trace_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
AccTraceObj_enter (AccTraceObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
AccTraceObj_exit (AccTraceObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      void *_jm_st = self->handle;
      self->handle = NULL;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->handle = _jm_st;
          return NULL;
        }
      dp_acc_trace_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef AccTraceObj_methods[] = {

  { "accumulate", (PyCFunction)(void *)AccTraceObj_accumulate,
    METH_VARARGS | METH_KEYWORDS,
    "accumulate(p) -> None\n"
    "\n"
    "Fold one length-n frame into the running trace.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "p : npt.NDArray[np.float32]\n"
    "    Input frame (float32).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.accumulator import AccTrace\n"
    ">>> acc = AccTrace(n=4, mode=\"mean\")\n"
    ">>> acc.accumulate(np.array([1, 3, 5, 7], dtype=np.float32))\n"
    ">>> acc.accumulate(np.array([3, 5, 7, 9], dtype=np.float32))\n"
    ">>> acc.value().tolist()\n"
    "[2.0, 4.0, 6.0, 8.0]\n" },
  { "reset", (PyCFunction)AccTraceObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Discard the running trace; the next accumulate re-seeds it.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.accumulator import AccTrace\n"
    ">>> acc = AccTrace(n=4, mode=\"mean\")\n"
    ">>> acc.accumulate(np.ones(4, dtype=np.float32))\n"
    ">>> acc.reset()\n"
    ">>> acc.count\n"
    "0\n" },
  { "value", (PyCFunction)(void *)AccTraceObj_value,
    METH_VARARGS | METH_KEYWORDS,
    "value(count=1, out=None) -> ndarray | None\n"
    "\n"
    "Copy the current averaged trace (None before any accumulate).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.float32] | None\n"
    "    Destination, at least n float32 elements.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32] | None\n"
    "    min(trace length, max_out) samples written, or 0 before the first\n"
    "    frame (or after reset()). None when the C call writes no output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.accumulator import AccTrace\n"
    ">>> acc = AccTrace(n=3, mode=\"maxhold\")\n"
    ">>> acc.value() is None            # empty until the first frame\n"
    "True\n"
    ">>> acc.accumulate(np.array([1, 5, 2], dtype=np.float32))\n"
    ">>> acc.accumulate(np.array([4, 3, 6], dtype=np.float32))\n"
    ">>> acc.value().tolist()           # per-bin running maximum\n"
    "[4.0, 5.0, 6.0]\n" },
  { "value_max_out", (PyCFunction)AccTraceObj_value_max_out, METH_NOARGS,
    "value_max_out() -> int\n"
    "\n"
    "Output capacity value() needs: the trace length n.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The trace length n (bins) given to create(); constant.\n" },
  { "state_bytes", (PyCFunction)AccTraceObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the AccTrace has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)AccTraceObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the AccTrace has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)AccTraceObj_set_state, METH_O,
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
    "``RuntimeError`` if the AccTrace has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)AccTraceObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)AccTraceObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a AccTrace be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "AccTrace\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)AccTraceObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the AccTrace.\n"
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

static PyTypeObject AccTraceObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.accumulator.AccTrace",
  .tp_basicsize                           = sizeof (AccTraceObject),
  .tp_dealloc                             = (destructor)AccTraceObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create a length-n trace accumulator.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, default 1024\n"
    "    Trace length in bins. Must be > 0, with n doubles a byte count a "
    "size_t\n"
    "    holds; returns NULL otherwise.\n"
    "mode : Literal[\"mean\", \"exp\", \"maxhold\", \"minhold\"], default "
    "\"mean\"\n"
    "    How successive traces are reduced: the running mean, an exponential\n"
    "    average, or a max or min hold.\n"
    "    One of ``\"mean\"``, ``\"exp\"``, ``\"maxhold\"``, ``\"minhold\"``.\n"
    "\n"
    "    - ``\"mean\"`` — Linear running mean of all frames.\n"
    "    - ``\"exp\"`` — Exponential moving average (alpha).\n"
    "    - ``\"maxhold\"`` — Per-bin running maximum.\n"
    "    - ``\"minhold\"`` — Per-bin running minimum.\n"
    "alpha : float, default 0.1\n"
    "    EMA smoothing factor, read only by exp mode, where it must lie in "
    "(0,\n"
    "    1]. Outside it the trace is not an average: 0 never leaves the "
    "first\n"
    "    frame, a negative alpha extrapolates away from the data (a power "
    "trace\n"
    "    goes negative), and above 1 the EMA step saturates to pass-through. "
    "A\n"
    "    NaN is refused too. Ignored, and so not checked, in the other "
    "modes.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``AccTrace: invalid\n"
    "    parameter (need n >= 1 with n * 8 bytes addressable, and in exp mode "
    "0\n"
    "    < alpha <= 1)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.accumulator import AccTrace\n"
    ">>> acc = AccTrace(n=8, mode=\"mean\")\n"
    ">>> acc.n, acc.count\n"
    "(8, 0)\n",
  .tp_methods = AccTraceObj_methods,
  .tp_getset  = AccTrace_getset,
  .tp_new     = AccTraceObj_new,
  .tp_init    = (initproc)AccTraceObj_init,
};
