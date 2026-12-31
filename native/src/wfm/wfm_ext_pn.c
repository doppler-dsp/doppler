/* jm:generated wfm_ext_pn.c */
/*
 * wfm_ext_pn.c — PN type for the wfm module.
 *
 * Included by wfm_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_ext_pn_extra.c.
 * Do NOT compile this file directly — only wfm_ext.c is compiled.
 */
/* ======================================================== */
/* PNObject — wraps dp_pn_state_t *       */
/* ======================================================== */

#include "doppler/pn/pn_core.h"

typedef struct
{
  PyObject_HEAD dp_pn_state_t *handle;
} PNObject;

static void
PNObj_dealloc (PNObject *self)
{
  if (self->handle)
    dp_pn_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
PNObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  PNObject *self = (PNObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
PNObj_init (PNObject *self, PyObject *args, PyObject *kwds)
{
  static char       *kwlist[]   = { "poly", "seed", "length", "lfsr", NULL };
  PyObject          *poly_obj   = NULL;
  unsigned long long poly_raw   = 0;
  PyObject          *seed_obj   = NULL;
  unsigned long long seed_raw   = 1;
  long long          length_raw = 0;
  const char        *lfsr_str   = "galois";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OOLs", kwlist, &poly_obj,
                                    &seed_obj, &length_raw, &lfsr_str))
    return -1;
  if (poly_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (poly_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      poly_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((poly_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || poly_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "poly: %S is out of range for uint64_t [0, %llu]", _ix,
                        (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t poly = (uint64_t)poly_raw;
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
  if (length_raw < 0 || length_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "length: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)length_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t length = (uint32_t)length_raw;
  int      lfsr   = 0;
  if (strcmp (lfsr_str, "galois") == 0)
    lfsr = 0;
  else if (strcmp (lfsr_str, "fibonacci") == 0)
    lfsr = 1;
  else
    {
      PyErr_Format (PyExc_ValueError,
                    "lfsr must be one of \"galois\", \"fibonacci\", got '%s'",
                    lfsr_str);
      return -1;
    }
  self->handle = dp_pn_create_mls (poly, seed, length, lfsr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "PN: give length, 1 to 64: PN(length=7) is a "
                       "maximal-length code of 127 chips. Leave seed out, or "
                       "give one with a bit set in its low `length` bits");
      return -1;
    }
  return 0;
}

static PyObject *
PNObj_reset (PNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  dp_pn_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
PNObj_generate_max_out (PNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_pn_generate_max_out (self->handle));
}

static PyObject *
PNObj_generate (PNObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT8
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
          return NULL;
        }
      size_t _omax    = dp_pn_generate_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
          return NULL;
        }
      size_t n_out = dp_pn_generate (self->handle, (size_t)n,
                                     (uint8_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "PN.generate: wrote %zu elements into a buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT8,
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
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_pn_generate_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "PN.generate: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  size_t n_out = dp_pn_generate (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "PN.generate: wrote %zu elements into a buffer of %zu",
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
PNObj_state_bytes (PNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_pn_state_bytes (self->handle));
}

static PyObject *
PNObj_get_state (PNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  size_t    _n = dp_pn_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_pn_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
PNObj_set_state (PNObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "PN is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_pn_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_pn_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
PNObj_destroy (PNObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_pn_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
PNObj_enter (PNObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
PNObj_exit (PNObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_pn_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef PNObj_methods[] = {
  { "reset", (PyCFunction)PNObj_reset, METH_NOARGS,
    "Reset PN to its post-create state. Reloads the LFSR register from\n"
    "the original seed so the sequence restarts from chip 0. Useful for\n"
    "reproducible captures without re-allocating.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import PN\n"
    ">>> import numpy as np\n"
    ">>> p = PN(poly=96, seed=1, length=7)\n"
    ">>> a = p.generate(8).copy()\n"
    ">>> p.reset()\n"
    ">>> np.array_equal(a, p.generate(8))\n"
    "True\n" },

  { "generate", (PyCFunction)(void *)PNObj_generate,
    METH_VARARGS | METH_KEYWORDS,
    "generate(count=1, out=None) -> ndarray\n"
    "\n"
    "Generate ``n`` chips into ``out`` and advance the LFSR by ``n``\n"
    "positions. Each element of ``out`` is 0 or 1. Requesting more than one\n"
    "MLS period is valid — the sequence simply wraps around. The Python\n"
    "binding returns a zero-copy NumPy uint8 view over a pre-allocated\n"
    "buffer; copy the result before calling generate again if you need a\n"
    "snapshot.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "count : int\n"
    "    How many output samples to ask for. The call may return fewer; size\n"
    "    an `out=` buffer with the matching `_max_out()` when you need the\n"
    "    worst case.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Output buffer of at least ``n`` uint8 elements; each element\n"
    "    receives 0 or 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    min(n, max_out) chips.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import PN\n"
    ">>> import numpy as np\n"
    ">>> p = PN(poly=96, seed=1, length=7)\n"
    ">>> chips = p.generate(127)\n"
    ">>> chips[:8].tolist()\n"
    "[1, 0, 0, 0, 0, 0, 1, 1]\n"
    ">>> int(chips.sum())   # 64 ones per MLS period\n"
    "64\n" },
  { "generate_max_out", (PyCFunction)PNObj_generate_max_out, METH_NOARGS,
    "generate_max_out() -> int\n"
    "\n"
    "Output capacity hint for dp_pn_generate(): always 0.\n"
    "\n"
    "The chip count is the caller's n, not a function of the state, so there\n"
    "is no state-derived bound; size out to n.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0.\n" },
  { "state_bytes", (PyCFunction)PNObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the PN has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)PNObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the PN has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)PNObj_set_state, METH_O,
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
    "``RuntimeError`` if the PN has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)PNObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)PNObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a PN be used in a `with` statement so its C resources are released\n"
    "deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "PN\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)PNObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the PN.\n"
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

static PyTypeObject PNObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.PN",
  .tp_basicsize                           = sizeof (PNObject),
  .tp_dealloc                             = (destructor)PNObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Allocate and initialise a maximal-length-sequence LFSR. The register is\n"
    "seeded from ``seed`` and will produce a pseudo-random binary sequence "
    "with\n"
    "period 2^length - 1 for any primitive ``poly``. Both Galois and "
    "Fibonacci\n"
    "realizations share the same primitive polynomial and therefore the same\n"
    "period; they differ only in chip ordering/phase. Leave ``poly`` at 0 "
    "and\n"
    "the maximal-length polynomial for ``length`` is used, so "
    "``PN(length=7)``\n"
    "is the 127-chip m-sequence.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "poly : int, default 0\n"
    "    Galois feedback tap polynomial (right-shift convention). The LSB is "
    "the\n"
    "    tap at position 0 (always 1 for a primitive poly); bit k=1 means tap "
    "at\n"
    "    position k. 0 (the default) selects the maximal-length polynomial "
    "for\n"
    "    ``length``. The Fibonacci taps are derived automatically so you "
    "only\n"
    "    supply one value.\n"
    "seed : int, default 1\n"
    "    Initial LFSR register state; must be non-zero WITHIN the register,\n"
    "    `seed & dp_pn_register_mask (length)` -- the all-zero state is a "
    "fixed\n"
    "    point, and a seed that masks to it (128 on 7 bits) is refused like "
    "0.\n"
    "    Python's default is 1.\n"
    "length : int, default 0\n"
    "    Register width in bits, 1..64. The sequence period is 2^length - 1 "
    "for\n"
    "    a primitive polynomial.\n"
    "lfsr : Literal[\"galois\", \"fibonacci\"], default \"galois\"\n"
    "    One of ``\"galois\"``, ``\"fibonacci\"``.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``PN: give length, 1 "
    "to\n"
    "    64: PN(length=7) is a maximal-length code of 127 chips. Leave seed "
    "out,\n"
    "    or give one with a bit set in its low `length` bits``.\n"
    "\n"
    "Notes\n"
    "-----\n"
    "A width with no m-sequence (anything outside 2..64) leaves ``poly`` at "
    "0,\n"
    "which dp_pn_create() takes verbatim: a register with no feedback.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import PN\n"
    ">>> p = PN(poly=96, seed=1, length=7)\n"
    ">>> chips = p.generate(127)\n"
    ">>> chips.dtype\n"
    "dtype('uint8')\n"
    ">>> int(chips.sum())   # 64 ones per MLS period (2^(n-1))\n"
    "64\n"
    ">>> int(PN(length=7).generate(127).sum())\n"
    "64\n",
  .tp_methods = PNObj_methods,
  .tp_new     = PNObj_new,
  .tp_init    = (initproc)PNObj_init,
};
