/* jm:generated coding_ext_bch_codec.c */
/*
 * coding_ext_bch_codec.c — Bch type for the coding module.
 *
 * Included by coding_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in coding_ext_bch_codec_extra.c.
 * Do NOT compile this file directly — only coding_ext.c is compiled.
 */
/* ======================================================== */
/* BchObject — wraps dp_bch_codec_state_t *       */
/* ======================================================== */

#include "doppler/bch_codec/bch_codec_core.h"

typedef struct
{
  PyObject_HEAD dp_bch_codec_state_t *handle;
} BchObject;

static void
BchObj_dealloc (BchObject *self)
{
  if (self->handle)
    dp_bch_codec_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
BchObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  BchObject *self = (BchObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
BchObj_init (BchObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "n", "poly", "invert", "filler", "correct", NULL };
  long long    n_raw    = 63;
  long long    poly_raw = 197;
  long long    invert_raw  = 127;
  long long    filler_raw  = 1;
  int          correct_raw = true;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|LLLLp", kwlist, &n_raw,
                                    &poly_raw, &invert_raw, &filler_raw,
                                    &correct_raw))
    return -1;
  if (n_raw < 0 || n_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t n = (uint32_t)n_raw;
  if (poly_raw < 0 || poly_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "poly: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)poly_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t poly = (uint32_t)poly_raw;
  if (invert_raw < 0 || invert_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "invert: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)invert_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t invert = (uint32_t)invert_raw;
  if (filler_raw < 0 || filler_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "filler: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)filler_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t filler  = (uint32_t)filler_raw;
  bool     correct = (int)correct_raw;
  self->handle     = dp_bch_codec_create (n, poly, invert, filler, correct);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "Bch: not a usable code — poly needs its x**0 term, n "
                       "must be more than the degree of poly and at most the "
                       "order of x modulo poly, and invert must fit in the "
                       "parity bits. The defaults describe one code "
                       "together: for another one give n, poly, invert and "
                       "filler");
      return -1;
    }
  return 0;
}

static PyObject *
BchObj_encode_max_out (BchObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  Py_ssize_t n_in = 0;
  if (!PyArg_ParseTuple (args, "n", &n_in))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_bch_codec_encode_max_out (self->handle, (size_t)n_in));
}

static PyObject *
BchObj_encode (BchObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!in_arr)
    {
      return NULL;
    }
  Py_ssize_t n = PyArray_SIZE (in_arr);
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
          Py_DECREF (in_arr);
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          Py_DECREF (in_arr);
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
          return NULL;
        }
      size_t _omax    = dp_bch_codec_encode_max_out (self->handle, (size_t)n);
      size_t _min_cap = _omax;
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          Py_DECREF (in_arr);
          PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
          return NULL;
        }
      size_t n_out = dp_bch_codec_encode (
          self->handle, (const uint8_t *)PyArray_DATA (in_arr), (size_t)n,
          (uint8_t *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (in_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "Bch.encode: wrote %zu elements into a buffer of %zu",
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
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_bch_codec_encode_max_out (self->handle, (size_t)n);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "Bch.encode: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  size_t n_out = dp_bch_codec_encode (self->handle,
                                      (const uint8_t *)PyArray_DATA (in_arr),
                                      (size_t)n, _d0, _cap);
  Py_DECREF (in_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "Bch.encode: wrote %zu elements into a buffer of %zu",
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
BchObj_decode (BchObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  static char *_kwlist[]    = { "codeword", NULL };
  PyObject    *codeword_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &codeword_obj))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (codeword_obj)
      || PyArray_TYPE ((PyArrayObject *)codeword_obj) != NPY_UINT8
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)codeword_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)codeword_obj))
    {
      PyErr_SetString (PyExc_TypeError,
                       "codeword must be a writable, C-contiguous"
                       " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *codeword_arr = jm_array_arg (
      codeword_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE,
      "codeword");
  if (!codeword_arr)
    {
      return NULL;
    }
  uint8_t *codeword     = (uint8_t *)PyArray_DATA (codeword_arr);
  size_t   codeword_len = (size_t)PyArray_SIZE (codeword_arr);
  if (!self->handle)
    {
      Py_DECREF (codeword_arr);
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  int y = dp_bch_codec_decode (self->handle, codeword, codeword_len);
  Py_DECREF (codeword_arr);
  return PyLong_FromLong ((long)y);
}

static PyObject *
BchObj_syndrome (BchObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  static char *_kwlist[]    = { "codeword", NULL };
  PyObject    *codeword_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &codeword_obj))
    return NULL;
  PyArrayObject *codeword_arr = jm_array_arg (
      codeword_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "codeword");
  if (!codeword_arr)
    {
      return NULL;
    }
  const uint8_t *codeword     = (const uint8_t *)PyArray_DATA (codeword_arr);
  size_t         codeword_len = (size_t)PyArray_SIZE (codeword_arr);
  if (!self->handle)
    {
      Py_DECREF (codeword_arr);
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  int y = dp_bch_codec_syndrome (self->handle, codeword, codeword_len);
  Py_DECREF (codeword_arr);
  return PyLong_FromLong ((long)y);
}
static PyObject *
Bch_getprop_n (BchObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_bch_codec_get_n (self->handle));
}
static PyObject *
Bch_getprop_k (BchObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_bch_codec_get_k (self->handle));
}
static PyObject *
Bch_getprop_length (BchObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_bch_codec_get_length (self->handle));
}
static PyObject *
Bch_getprop_correct (BchObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Bch is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(dp_bch_codec_get_correct (self->handle)));
}

static PyGetSetDef Bch_getset[]
    = { { "n", (getter)Bch_getprop_n, NULL,
          "Bits in a codeword, without the filler.\n", NULL },
        { "k", (getter)Bch_getprop_k, NULL,
          "Information bits in a codeword.\n", NULL },
        { "length", (getter)Bch_getprop_length, NULL,
          "Bits sent for one codeword, the filler included.\n", NULL },
        { "correct", (getter)Bch_getprop_correct, NULL,
          "Whether the decoder corrects one error or only detects.\n", NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
BchObj_destroy (BchObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_bch_codec_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
BchObj_enter (BchObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
BchObj_exit (BchObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_bch_codec_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef BchObj_methods[] = {

  { "encode", (PyCFunction)(void *)BchObj_encode, METH_VARARGS | METH_KEYWORDS,
    "encode(x, out) -> ndarray\n"
    "\n"
    "Encode `k` information bits into the `length` bits that are sent.\n"
    "\n"
    "The information bits come first and unchanged, then the parity, then\n"
    "the filler.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Exactly `k` bits, one per element, first sent first.\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Receives `length` bits; may be in.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    `length`, or 0 if n_in is not `k` or out is too small.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.coding import Bch\n"
    ">>> code = Bch()\n"
    ">>> bits = np.ones(code.k, np.uint8)\n"
    ">>> word = code.encode(bits)\n"
    ">>> word.size, code.decode(word)\n"
    "(64, 0)\n" },
  { "encode_max_out", (PyCFunction)BchObj_encode_max_out, METH_VARARGS,
    "encode_max_out(n_in) -> int\n"
    "\n"
    "Bits dp_bch_codec_encode() writes: a whole codeword, `length`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_in : int\n"
    "    Ignored: a codeword has one length.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    `length`, in bits.\n" },
  { "decode", (PyCFunction)(void *)BchObj_decode, METH_VARARGS | METH_KEYWORDS,
    "decode(codeword) -> int\n"
    "\n"
    "Decode one received codeword, IN PLACE.\n"
    "\n"
    "The information is the first `k` bits of the word afterwards. A word\n"
    "with three or more errors can be corrected to a wrong codeword, so\n"
    "check a CRC over the whole message as well.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "codeword : npt.NDArray[np.uint8]\n"
    "    `length` bits, as received. Changed only when a bit is corrected.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0 for a codeword, 1 when one bit was corrected, -1 when the word is\n"
    "    refused, -2 when codeword_len is not `length`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.coding import Bch\n"
    ">>> code = Bch()\n"
    ">>> sent = code.encode(np.ones(code.k, np.uint8))\n"
    ">>> word = sent.copy()\n"
    ">>> word[7] ^= 1                       # one error: corrected\n"
    ">>> code.decode(word), bool((word == sent).all())\n"
    "(1, True)\n"
    ">>> word[[7, 30]] ^= 1                 # two: refused, bits left alone\n"
    ">>> code.decode(word)\n"
    "-1\n"
    ">>> word[30] ^= 1\n"
    ">>> Bch(correct=False).decode(word)    # detecting only, one is refused\n"
    "-1\n" },
  { "syndrome", (PyCFunction)(void *)BchObj_syndrome,
    METH_VARARGS | METH_KEYWORDS,
    "syndrome(codeword) -> int\n"
    "\n"
    "The syndrome of one received codeword: zero for a codeword.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "codeword : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    `length` bits, as received.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The remainder by `g(x)`, bit `i` for `x**i`, or -2 when\n"
    "    codeword_len is not `length`.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.coding import Bch\n"
    ">>> code = Bch()\n"
    ">>> word = code.encode(np.zeros(code.k, np.uint8))\n"
    ">>> code.syndrome(word)\n"
    "0\n"
    ">>> word[code.n - 1] ^= 1              # the parity bit of x**0\n"
    ">>> code.syndrome(word)\n"
    "1\n" },
  { "destroy", (PyCFunction)BchObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)BchObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Bch be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Bch\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)BchObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Bch.\n"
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

static PyTypeObject BchObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.coding.Bch",
  .tp_basicsize                           = sizeof (BchObject),
  .tp_dealloc                             = (destructor)BchObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "A BCH code that corrects a single bit error, or only detects errors.\n"
    "\n"
    "Other BCH codes correct two errors or more. This is not a decoder for\n"
    "those.\n"
    "\n"
    "With no arguments it is the (63,56) code of CCSDS 231.0-B-4, sent as 64\n"
    "bits, and it corrects. The four numbers describe one code together: for\n"
    "another code, give all four.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int, default 63\n"
    "    Bits in a codeword, without the filler. Fewer than the polynomial\n"
    "    allows is a shortened code.\n"
    "poly : int, default 197\n"
    "    The generator polynomial: bit `i` is `x**i`, with the top bit "
    "included.\n"
    "    Its degree is the number of parity bits. The default 197 is `x**7 +\n"
    "    x**6 + x**2 + 1`.\n"
    "invert : int, default 127\n"
    "    Which parity bits are sent inverted: bit `i` is the parity bit of\n"
    "    `x**i`. The default inverts all seven of the default code's.\n"
    "filler : int, default 1\n"
    "    Zeros sent after the parity. The decoder does not read them.\n"
    "correct : bool, default True\n"
    "    True corrects one error in a codeword. False refuses every word that "
    "is\n"
    "    not a codeword.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``Bch: not a usable\n"
    "    code — poly needs its x**0 term, n must be more than the degree of "
    "poly\n"
    "    and at most the order of x modulo poly, and invert must fit in the\n"
    "    parity bits. The defaults describe one code together: for another "
    "one\n"
    "    give n, poly, invert and filler``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.coding import Bch\n"
    ">>> code = Bch()                       # CCSDS 231.0-B-4\n"
    ">>> code.n, code.k, code.length\n"
    "(63, 56, 64)\n"
    ">>> even = Bch(n=15, poly=0x35, invert=0, filler=0)    # Hamming is "
    "simpler\n"
    ">>> even.n, even.k, even.length\n"
    "(15, 10, 15)\n",
  .tp_methods = BchObj_methods,
  .tp_getset  = Bch_getset,
  .tp_new     = BchObj_new,
  .tp_init    = (initproc)BchObj_init,
};
