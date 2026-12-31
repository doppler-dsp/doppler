/* jm:generated resample_ext_farrow.c */
/*
 * resample_ext_farrow.c — Farrow type for the resample module.
 *
 * Included by resample_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in resample_ext_farrow_extra.c.
 * Do NOT compile this file directly — only resample_ext.c is compiled.
 */
/* ======================================================== */
/* FarrowObject — wraps dp_farrow_state_t *       */
/* ======================================================== */

#include "doppler/farrow/farrow_core.h"

typedef struct
{
  PyObject_HEAD dp_farrow_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} FarrowObject;

static void
FarrowObj_dealloc (FarrowObject *self)
{
  if (self->handle)
    dp_farrow_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
FarrowObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  FarrowObject *self = (FarrowObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
FarrowObj_init (FarrowObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]  = { "order", NULL };
  const char  *order_str = "cubic";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|s", kwlist, &order_str))
    return -1;
  int order = 0;
  if (strcmp (order_str, "linear") == 0)
    order = 0;
  else if (strcmp (order_str, "parabolic") == 0)
    order = 1;
  else if (strcmp (order_str, "cubic") == 0)
    order = 2;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "order must be one of \"linear\", \"parabolic\", "
                    "\"cubic\", got '%s'",
                    order_str);
      return -1;
    }
  self->handle = dp_farrow_create (order);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_farrow_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
FarrowObj_delay_max_out (FarrowObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_farrow_delay_max_out (self->handle));
}

static PyObject *
FarrowObj_delay (FarrowObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "mu", "out", NULL };
  PyObject    *x_obj     = NULL;
  double       mu        = 0.0;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od|O", _kwlist, &x_obj, &mu,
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
          PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
          return NULL;
        }
      size_t _omax    = dp_farrow_delay_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
          return NULL;
        }
      /* nogil: GIL released across the pure-C kernel. Two calls on
       * one object may run at once only if its kernel allows it; a
       * teardown waits for a running call (gh-2272). */
      float _Complex *_ng0 = (float _Complex *)PyArray_DATA (out_arr);
      size_t          n_out;
      void           *_jm_h = self->handle;
      jm_inflight_enter (&self->_jm_inflight);
      Py_BEGIN_ALLOW_THREADS
        n_out = dp_farrow_delay (_jm_h, x, x_len, mu, _ng0, _cap);
      Py_END_ALLOW_THREADS
      jm_inflight_leave (&self->_jm_inflight);
      if (PyErr_Occurred ())
        {
          Py_DECREF (out_arr);
          Py_DECREF (x_arr);
          return NULL;
        }
      Py_DECREF (x_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Farrow.delay: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  size_t _need = (size_t)PyArray_SIZE (x_arr);
  size_t _cap  = dp_farrow_delay_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Farrow.delay: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t n_out;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = dp_farrow_delay (_jm_h, x, x_len, mu, _d0, _cap);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (arr0);
      Py_DECREF (x_arr);
      return NULL;
    }
  Py_DECREF (x_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Farrow.delay: wrote %zu elements into a buffer of %zu",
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
FarrowObj_reset (FarrowObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  dp_farrow_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
FarrowObj_state_bytes (FarrowObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_farrow_state_bytes (self->handle));
}

static PyObject *
FarrowObj_get_state (FarrowObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  size_t    _n = dp_farrow_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_farrow_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
FarrowObj_set_state (FarrowObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_farrow_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_farrow_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Farrow_getprop_group_delay (FarrowObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Farrow is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_farrow_get_group_delay (self->handle));
}

static PyGetSetDef Farrow_getset[]
    = { { "group_delay", (getter)Farrow_getprop_group_delay, NULL,
          "Group delay of the interpolator, in samples.\n", NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
FarrowObj_destroy (FarrowObject *self, PyObject *Py_UNUSED (ignored))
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
      dp_farrow_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
FarrowObj_enter (FarrowObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
FarrowObj_exit (FarrowObject *self, PyObject *args)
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
      dp_farrow_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef FarrowObj_methods[] = {

  { "delay", (PyCFunction)(void *)FarrowObj_delay,
    METH_VARARGS | METH_KEYWORDS,
    "delay(x, mu, out) -> ndarray\n"
    "\n"
    "Apply a constant fractional delay of `mu` samples to a cf32 block via "
    "the Farrow interpolator; output[i] is the input interpolated at i - "
    "group_delay + mu. The first group_delay samples are filling-transient.\n"
    "\n"
    "Pushes each input sample through the delay line and evaluates the\n"
    "interpolator at the same fixed offset, so the whole block is delayed by\n"
    "a constant, non-integer amount. Output sample i is the input\n"
    "interpolated at `i - group_delay + mu`, i.e. the stream shifted later\n"
    "by `group_delay - mu` samples; the first group_delay outputs are the\n"
    "delay-line filling transient and should be discarded. Because the\n"
    "offset is held constant this is the open-loop use of the interpolator —\n"
    "a timing loop instead steers mu per sample via\n"
    "dp_farrow_push()/dp_farrow_eval().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    CF32 input samples.\n"
    "mu : float\n"
    "    Fractional delay in samples; the offset in `[0,1)` into the\n"
    "    interpolation interval (values outside extrapolate).\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; one output per input sample.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Number of samples written to out, `min(x_len, max_out)`; from\n"
    "    Python, the CF32 output array (same length as x), each sample\n"
    "    delayed by `group_delay - mu`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Farrow\n"
    ">>> import numpy as np\n"
    ">>> f = Farrow(order=\"cubic\")\n"
    ">>> x = np.arange(8, dtype=np.complex64)   # a ramp: exact interp\n"
    ">>> y = f.delay(x, 0.5)                  # delay group_delay - 0.5\n"
    ">>> [round(float(v.real), 4) for v in y]  # first 2 are transient\n"
    "[0.0, -0.0625, 0.4375, 1.5, 2.5, 3.5, 4.5, 5.5]\n" },
  { "delay_max_out", (PyCFunction)FarrowObj_delay_max_out, METH_NOARGS,
    "delay_max_out() -> int\n"
    "\n"
    "Output capacity hint for dp_farrow_delay().\n"
    "\n"
    "delay() emits exactly one output per input sample, so the caller sizes\n"
    "out to the input length; this returns the \"caller sizes it\" sentinel.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0.\n" },
  { "reset", (PyCFunction)FarrowObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Clear the interpolator delay line.\n"
    "\n"
    "Zeroes the 4-tap delay line so the next block starts from a filling\n"
    "transient again, exactly as a freshly created interpolator would. The\n"
    "order (linear / parabolic / cubic) is preserved, so the same object can\n"
    "be reused across independent bursts without rebuilding the polynomial.\n"
    "Call it between unrelated signal segments to stop the tail of one\n"
    "leaking into the head of the next.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.resample import Farrow\n"
    ">>> import numpy as np\n"
    ">>> f = Farrow(order=\"cubic\")\n"
    ">>> _ = f.delay(np.ones(8, dtype=np.complex64), 0.25)  # leaves state\n"
    ">>> f.reset()                                 # back to pristine\n"
    ">>> x = np.arange(8, dtype=np.complex64)\n"
    ">>> f.delay(x, 0.5)[3:].real.tolist()   # steady part: ramp - 1.5\n"
    "[1.5, 2.5, 3.5, 4.5, 5.5]\n" },
  { "state_bytes", (PyCFunction)FarrowObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Farrow has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)FarrowObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the Farrow has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)FarrowObj_set_state, METH_O,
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
    "``RuntimeError`` if the Farrow has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)FarrowObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)FarrowObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Farrow be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Farrow\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)FarrowObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Farrow.\n"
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

static PyTypeObject FarrowObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.resample.Farrow",
  .tp_basicsize                           = sizeof (FarrowObject),
  .tp_dealloc                             = (destructor)FarrowObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc                                 = "Create a Farrow interpolator.\n"
                                            "\n"
                                            "Parameters\n"
                                            "----------\n"
                                            "order : Literal[\"linear\", \"parabolic\", \"cubic\"], default "
                                            "\"cubic\"\n"
                                            "    The polynomial order of the Farrow interpolator.\n"
                                            "    One of ``\"linear\"``, ``\"parabolic\"``, ``\"cubic\"``.\n"
                                            "\n"
                                            "Examples\n"
                                            "--------\n"
                                            "Create with defaults:\n"
                                            "\n"
                                            ">>> from doppler.resample import Farrow\n"
                                            ">>> obj = Farrow()\n",
  .tp_methods                             = FarrowObj_methods,
  .tp_getset                              = Farrow_getset,
  .tp_new                                 = FarrowObj_new,
  .tp_init                                = (initproc)FarrowObj_init,
};
