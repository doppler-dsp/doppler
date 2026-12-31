/* jm:generated source_ext_awgn.c */
/*
 * source_ext_awgn.c — AWGN type for the source module.
 *
 * Included by source_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in source_ext_awgn_extra.c.
 * Do NOT compile this file directly — only source_ext.c is compiled.
 */
/* ======================================================== */
/* AWGNObject — wraps dp_awgn_state_t *       */
/* ======================================================== */

#include "doppler/awgn/awgn_core.h"

typedef struct
{
  PyObject_HEAD dp_awgn_state_t *handle;
} AWGNObject;

static void
AWGNObj_dealloc (AWGNObject *self)
{
  if (self->handle)
    dp_awgn_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
AWGNObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  AWGNObject *self = (AWGNObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
AWGNObj_init (AWGNObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]  = { "seed", "amplitude", NULL };
  PyObject          *seed_obj  = NULL;
  unsigned long long seed_raw  = 0;
  float              amplitude = 1.0;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|Of", kwlist, &seed_obj,
                                    &amplitude))
    return -1;
  if (seed_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (seed_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      seed_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((seed_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || seed_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "seed: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t seed = (uint64_t)seed_raw;
  self->handle  = dp_awgn_create (seed, amplitude);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "AWGN: invalid parameter (need amplitude finite and "
                       ">= 0)");
      return -1;
    }
  return 0;
}

static PyObject *
AWGNObj_reset (AWGNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  dp_awgn_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
AWGNObj_generate_max_out (AWGNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_awgn_generate_max_out (self->handle));
}

static PyObject *
AWGNObj_generate (AWGNObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX64
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
          return NULL;
        }
      size_t _omax    = dp_awgn_generate_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
          return NULL;
        }
      size_t n_out
          = dp_awgn_generate (self->handle, (size_t)n,
                              (float _Complex *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "AWGN.generate: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_awgn_generate_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "AWGN.generate: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  size_t n_out = dp_awgn_generate (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "AWGN.generate: wrote %zu elements into a buffer of %zu",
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
AWGNObj_reseed (AWGNObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "seed", NULL };
  PyObject          *seed_obj  = NULL;
  unsigned long long seed_raw  = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &seed_obj))
    return NULL;
  if (seed_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (seed_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      seed_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((seed_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || seed_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "seed: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  uint64_t seed = (uint64_t)seed_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  dp_awgn_reseed (self->handle, seed);
  Py_RETURN_NONE;
}

static PyObject *
AWGNObj_state_bytes (AWGNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_awgn_state_bytes (self->handle));
}

static PyObject *
AWGNObj_get_state (AWGNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  size_t    _n = dp_awgn_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_awgn_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
AWGNObj_set_state (AWGNObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_awgn_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_awgn_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
AWGN_getprop_amplitude (AWGNObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((double)dp_awgn_get_amplitude (self->handle));
}
static int
AWGN_setprop_amplitude (AWGNObject *self, PyObject *value,
                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return -1;
    }
  float v = 0.0f;
  if (!PyArg_Parse (value, "f", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "AWGN is destroyed");
      return -1;
    }
  int _rc = dp_awgn_set_amplitude (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "AWGN: amplitude must be finite and >= 0", (long long)_rc);
      return -1;
    }
  return 0;
}

static PyGetSetDef AWGN_getset[] = {
  { "amplitude", (getter)AWGN_getprop_amplitude,
    (setter)AWGN_setprop_amplitude,
    "Per-component standard deviation. Assigning an invalid value (NaN, "
    "infinite or negative) raises ValueError, and the amplitude keeps its old "
    "value.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_awgn_set_amplitude`` refuses the value by\n"
    "    returning non-zero. The exception message is ``AWGN: amplitude must\n"
    "    be finite and >= 0``, with the return code appended.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
AWGNObj_destroy (AWGNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_awgn_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
AWGNObj_enter (AWGNObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
AWGNObj_exit (AWGNObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_awgn_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef AWGNObj_methods[] = {
  { "reset", (PyCFunction)AWGNObj_reset, METH_NOARGS,
    "Reset RNG to the current seed. The current seed is the one create\n"
    "took, or the last one dp_awgn_reseed() or a restored blob set. Re-runs\n"
    "the SplitMix64 seeding procedure with it, so the next\n"
    "dp_awgn_generate() call produces exactly the same samples as the first\n"
    "call after that seed was set. amplitude is not changed.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.source import AWGN\n"
    ">>> gen = AWGN(seed=0, amplitude=1.0)\n"
    ">>> first = gen.generate(4)\n"
    ">>> gen.reset()\n"
    ">>> second = gen.generate(4)\n"
    ">>> bool(np.all(first == second))\n"
    "True\n" },

  { "generate", (PyCFunction)(void *)AWGNObj_generate,
    METH_VARARGS | METH_KEYWORDS,
    "generate(count=1, out=None) -> ndarray\n"
    "\n"
    "Generate n complex CF32 AWGN samples. Uses Box-Muller with\n"
    "xoshiro256++ to fill `out` with independent complex Gaussians: Re and\n"
    "Im each have zero mean and standard deviation `amplitude`. Total\n"
    "complex power = 2 × amplitude².\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output buffer; must hold at least n float _Complex values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    min(n, max_out) samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.source import AWGN\n"
    ">>> gen = AWGN(seed=0, amplitude=1.0)\n"
    ">>> out = gen.generate(1024)\n"
    ">>> out.dtype\n"
    "dtype('complex64')\n"
    ">>> out.shape\n"
    "(1024,)\n"
    ">>> round(float(np.var(out.real)), 1)\n"
    "1.0\n"
    ">>> round(float(np.var(out.imag)), 1)\n"
    "1.0\n" },
  { "generate_max_out", (PyCFunction)AWGNObj_generate_max_out, METH_NOARGS,
    "generate_max_out() -> int\n"
    "\n"
    "Conservative upper bound on generate() output size.\n"
    "\n"
    "Returns 65536. The Python extension uses this for the initial buffer\n"
    "allocation; the buffer grows on demand if n > 65536.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    65536, always.\n" },
  { "reseed", (PyCFunction)(void *)AWGNObj_reseed,
    METH_VARARGS | METH_KEYWORDS,
    "reseed(seed) -> None\n"
    "\n"
    "Reseed the RNG and reset all xoshiro256++ state. Equivalent to\n"
    "calling dp_awgn_destroy() and dp_awgn_create(seed, amplitude) but\n"
    "reuses the existing allocation. amplitude is unchanged.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "seed : int\n"
    "    New 64-bit RNG seed.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.source import AWGN\n"
    ">>> gen = AWGN(seed=0, amplitude=1.0)\n"
    ">>> gen.reseed(42)\n"
    ">>> out1 = gen.generate(4)\n"
    ">>> gen2 = AWGN(seed=42, amplitude=1.0)\n"
    ">>> out2 = gen2.generate(4)\n"
    ">>> bool(np.all(out1 == out2))\n"
    "True\n" },
  { "state_bytes", (PyCFunction)AWGNObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the AWGN has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)AWGNObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the AWGN has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)AWGNObj_set_state, METH_O,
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
    "``RuntimeError`` if the AWGN has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)AWGNObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)AWGNObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a AWGN be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "AWGN\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)AWGNObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the AWGN.\n"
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

static PyTypeObject AWGNObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.source.AWGN",
  .tp_basicsize                           = sizeof (AWGNObject),
  .tp_dealloc                             = (destructor)AWGNObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an AWGN generator. Allocates state and seeds the xoshiro256++ "
    "RNG\n"
    "via SplitMix64. The seed is stored so dp_awgn_reset() can reproduce the\n"
    "exact same stream. There is one scalar generation path on every "
    "platform\n"
    "(no SIMD variant that would draw a different sequence), so a seed is "
    "one\n"
    "noise sequence everywhere.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "seed : int, default 0\n"
    "    64-bit RNG seed. Two generators with different seeds produce\n"
    "    statistically independent noise streams.\n"
    "amplitude : float, default 1.0\n"
    "    Per-component (Re, Im) standard deviation. Must be finite and ≥ 0\n"
    "    (dp_awgn_amplitude_ok()); total complex power = 2 × amplitude².\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``AWGN: invalid\n"
    "    parameter (need amplitude finite and >= 0)``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.source import AWGN\n"
    ">>> gen = AWGN(seed=0, amplitude=1.0)\n"
    ">>> gen.amplitude\n"
    "1.0\n",
  .tp_methods = AWGNObj_methods,
  .tp_getset  = AWGN_getset,
  .tp_new     = AWGNObj_new,
  .tp_init    = (initproc)AWGNObj_init,
};
