/* jm:generated wfm_ext_gold.c */
/*
 * wfm_ext_gold.c — Gold type for the wfm module.
 *
 * Included by wfm_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in wfm_ext_gold_extra.c.
 * Do NOT compile this file directly — only wfm_ext.c is compiled.
 */
/* ======================================================== */
/* GoldObject — wraps dp_gold_state_t *       */
/* ======================================================== */

#include "doppler/gold/gold_core.h"

typedef struct
{
  PyObject_HEAD dp_gold_state_t *handle;
} GoldObject;

static void
GoldObj_dealloc (GoldObject *self)
{
  if (self->handle)
    dp_gold_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
GoldObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  GoldObject *self = (GoldObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
GoldObj_init (GoldObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "taps_a", "seed_a", "taps_b", "seed_b", "length", NULL };
  PyObject          *taps_a_obj = NULL;
  unsigned long long taps_a_raw = 934;
  PyObject          *seed_a_obj = NULL;
  unsigned long long seed_a_raw = 350;
  PyObject          *taps_b_obj = NULL;
  unsigned long long taps_b_raw = 567;
  PyObject          *seed_b_obj = NULL;
  unsigned long long seed_b_raw = 73;
  long long          length_raw = 10;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OOOOL", kwlist, &taps_a_obj,
                                    &seed_a_obj, &taps_b_obj, &seed_b_obj,
                                    &length_raw))
    return -1;
  if (taps_a_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (taps_a_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      taps_a_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((taps_a_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || taps_a_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "taps_a: %S is out of range for uint64_t [0, %llu]",
                        _ix, (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t taps_a = (uint64_t)taps_a_raw;
  if (seed_a_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (seed_a_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      seed_a_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((seed_a_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || seed_a_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "seed_a: %S is out of range for uint64_t [0, %llu]",
                        _ix, (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t seed_a = (uint64_t)seed_a_raw;
  if (taps_b_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (taps_b_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      taps_b_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((taps_b_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || taps_b_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "taps_b: %S is out of range for uint64_t [0, %llu]",
                        _ix, (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t taps_b = (uint64_t)taps_b_raw;
  if (seed_b_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (seed_b_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      seed_b_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((seed_b_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || seed_b_raw > (unsigned long long)UINT64_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "seed_b: %S is out of range for uint64_t [0, %llu]",
                        _ix, (unsigned long long)UINT64_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  uint64_t seed_b = (uint64_t)seed_b_raw;
  if (length_raw < 0 || length_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "length: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)length_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t length = (uint32_t)length_raw;
  self->handle    = dp_gold_create (taps_a, seed_a, taps_b, seed_b, length);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Gold: length must be 1 to 64, and seed_a and seed_b "
                       "must each have a bit set in their low `length` bits; "
                       "Gold() is the CCSDS command link's code");
      return -1;
    }
  return 0;
}

static PyObject *
GoldObj_reset (GoldObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  dp_gold_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
GoldObj_generate_max_out (GoldObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_gold_generate_max_out (self->handle));
}

static PyObject *
GoldObj_generate (GoldObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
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
          PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
          return NULL;
        }
      size_t _omax    = dp_gold_generate_max_out (self->handle);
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
          PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
          return NULL;
        }
      size_t n_out = dp_gold_generate (
          self->handle, (size_t)n, (uint8_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Gold.generate: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_gold_generate_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Gold.generate: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  size_t n_out = dp_gold_generate (self->handle, (size_t)n, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Gold.generate: wrote %zu elements into a buffer of %zu",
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
GoldObj_state_bytes (GoldObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_gold_state_bytes (self->handle));
}

static PyObject *
GoldObj_get_state (GoldObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  size_t    _n = dp_gold_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_gold_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
GoldObj_set_state (GoldObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Gold is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_gold_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_gold_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
GoldObj_destroy (GoldObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_gold_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
GoldObj_enter (GoldObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
GoldObj_exit (GoldObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_gold_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef GoldObj_methods[] = {
  { "reset", (PyCFunction)GoldObj_reset, METH_NOARGS,
    "Reset Gold to its post-create state. Reloads both LFSR registers\n"
    "from their original seeds so the sequence restarts from chip 0. Useful\n"
    "for reproducible captures without re-allocating.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> import numpy as np\n"
    ">>> g = Gold()\n"
    ">>> a = g.generate(8).copy()\n"
    ">>> g.reset()\n"
    ">>> np.array_equal(a, g.generate(8))\n"
    "True\n" },

  { "generate", (PyCFunction)(void *)GoldObj_generate,
    METH_VARARGS | METH_KEYWORDS,
    "generate(count=1, out=None) -> ndarray\n"
    "\n"
    "Generate ``n`` chips into ``out`` and advance both LFSRs by ``n``\n"
    "positions. Each element of ``out`` is 0 or 1. Requesting more than one\n"
    "period is valid — the sequence simply wraps around. The Python binding\n"
    "returns a zero-copy NumPy uint8 view over a pre-allocated buffer; copy\n"
    "the result before calling generate again if you need a snapshot.\n"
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
    ">>> from doppler.wfm import Gold\n"
    ">>> import numpy as np\n"
    ">>> g = Gold()\n"
    ">>> chips = g.generate(1023)\n"
    ">>> len(chips)\n"
    "1023\n" },
  { "generate_max_out", (PyCFunction)GoldObj_generate_max_out, METH_NOARGS,
    "generate_max_out() -> int\n"
    "\n"
    "Output capacity hint for dp_gold_generate(): always 0.\n"
    "\n"
    "The chip count is the caller-requested n of dp_gold_generate(), so\n"
    "there is no fixed per-call maximum; size the output buffer to n.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0, meaning \"no fixed bound; the output length is n\".\n" },
  { "state_bytes", (PyCFunction)GoldObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Gold has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)GoldObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the Gold has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)GoldObj_set_state, METH_O,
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
    "``RuntimeError`` if the Gold has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)GoldObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)GoldObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Gold be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Gold\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)GoldObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Gold.\n"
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

static PyTypeObject GoldObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.Gold",
  .tp_basicsize                           = sizeof (GoldObject),
  .tp_dealloc                             = (destructor)GoldObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Allocate and initialise a CCSDS-style Gold code generator. Two\n"
    "independent Fibonacci LFSRs of the same ``length`` free-run in "
    "lock-step;\n"
    "each output chip is the XOR of both registers' current top-bit (stage\n"
    "``length``, i.e. bit ``length-1``). Both registers shift left one bit "
    "per\n"
    "chip: the new bit (parity of the tapped stages, read *before* the "
    "shift)\n"
    "enters at stage 1 (bit 0), and the old stage-``length`` bit is "
    "discarded\n"
    "after being XORed into the output. The sequence period is ``2^length - "
    "1``\n"
    "for primitive ``taps_a``/``taps_b``. With the CCSDS default polynomials "
    "the\n"
    "two m-sequences form a genuine \"preferred pair\" — their XOR family has "
    "a\n"
    "strict three-valued periodic autocorrelation/cross-correlation set "
    "``{-1,\n"
    "-65, 63}`` — so varying ``seed_a`` (User dependent per the standard) "
    "walks\n"
    "the 2**length-1 XOR members of the Gold-code family while Register B "
    "stays\n"
    "fixed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "taps_a : int, default 934\n"
    "    Register A feedback-tap mask; bit k set means stage k+1 is XORed "
    "into\n"
    "    the feedback. Default 934 (stages 2,3,6,8,9,10 — the CCSDS-fixed\n"
    "    Register A polynomial x^10+x^9+x^8+x^6+x^3+x^2+1).\n"
    "seed_a : int, default 350\n"
    "    Register A initial value; must be non-zero within the register "
    "(`seed_a\n"
    "    & dp_pn_register_mask (length)`: a multiple of 2^length is refused "
    "like\n"
    "    0). Per CCSDS this is \"User dependent\" — each of the 2^length-1 "
    "nonzero\n"
    "    values selects a different member of the family (1023 distinct codes "
    "at\n"
    "    length=10, verified in test_gold_core.c). Default 350 is the worked\n"
    "    example from CCSDS 415.0-G-1 Figure 5-2 (PN Code Library Table 1, "
    "Code\n"
    "    Number 365).\n"
    "taps_b : int, default 567\n"
    "    Register B feedback-tap mask, same bit convention as ``taps_a``.\n"
    "    Default 567 (stages 1,2,3,5,6,10 — the CCSDS-fixed Register B\n"
    "    polynomial).\n"
    "seed_b : int, default 73\n"
    "    Register B initial value; must be non-zero within the register, as\n"
    "    seed_a. Default 73 (stages 1,4,7 — CCSDS's fixed Register B initial\n"
    "    value 1001001000, unique per the standard, not user-selectable).\n"
    "length : int, default 10\n"
    "    Register width in bits, 1..64. CCSDS command link uses 10 (period\n"
    "    1023). Default 10.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Gold: length must "
    "be\n"
    "    1 to 64, and seed_a and seed_b must each have a bit set in their "
    "low\n"
    "    `length` bits; Gold() is the CCSDS command link's code``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> import numpy as np\n"
    ">>> g = Gold()\n"
    ">>> chips = g.generate(1023)\n"
    ">>> chips.dtype\n"
    "dtype('uint8')\n"
    ">>> chips[:15].tolist()   # CCSDS Code #365 worked example\n"
    "[0, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1]\n"
    ">>> int(chips.sum()), int((1 - chips).sum())   # 512 ones, 511 zeros\n"
    "(512, 511)\n",
  .tp_methods = GoldObj_methods,
  .tp_new     = GoldObj_new,
  .tp_init    = (initproc)GoldObj_init,
};
