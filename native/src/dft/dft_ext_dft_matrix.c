/* jm:generated dft_ext_dft_matrix.c */
/*
 * dft_ext_dft_matrix.c — MatrixDFT type for the dft module.
 *
 * Included by dft_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dft_ext_dft_matrix_extra.c.
 * Do NOT compile this file directly — only dft_ext.c is compiled.
 */
/* ======================================================== */
/* MatrixDFTObject — wraps dp_dft_matrix_state_t *       */
/* ======================================================== */

#include "doppler/dft_matrix/dft_matrix_core.h"

typedef struct
{
  PyObject_HEAD dp_dft_matrix_state_t *handle;
} MatrixDFTObject;

static void
MatrixDFTObj_dealloc (MatrixDFTObject *self)
{
  if (self->handle)
    dp_dft_matrix_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
MatrixDFTObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  MatrixDFTObject *self = (MatrixDFTObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
MatrixDFTObj_init (MatrixDFTObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "ly",         "lx",       "fc_rows", "df_rows",
                            "count_rows", "fc_cols",  "df_cols", "count_cols",
                            "sign",       "nthreads", NULL };
  PyObject    *ly_obj   = NULL;
  unsigned long long ly_raw         = 0ULL;
  PyObject          *lx_obj         = NULL;
  unsigned long long lx_raw         = 0ULL;
  double             fc_rows        = 0.0;
  double             df_rows        = 0.0;
  PyObject          *count_rows_obj = NULL;
  unsigned long long count_rows_raw = 0ULL;
  double             fc_cols        = 0.0;
  double             df_cols        = 0.0;
  PyObject          *count_cols_obj = NULL;
  unsigned long long count_cols_raw = 0ULL;
  int                sign           = -1;
  int                nthreads       = 1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OOddOddOii", kwlist, &ly_obj,
                                    &lx_obj, &fc_rows, &df_rows,
                                    &count_rows_obj, &fc_cols, &df_cols,
                                    &count_cols_obj, &sign, &nthreads))
    return -1;
  if (ly_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (ly_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      ly_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((ly_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || ly_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "ly: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t ly = (size_t)ly_raw;
  if (lx_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (lx_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      lx_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((lx_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || lx_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "lx: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t lx = (size_t)lx_raw;
  if (count_rows_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (count_rows_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      count_rows_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((count_rows_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || count_rows_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "count_rows: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t count_rows = (size_t)count_rows_raw;
  if (count_cols_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (count_cols_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      count_cols_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((count_cols_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || count_cols_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "count_cols: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t count_cols = (size_t)count_cols_raw;
  self->handle      = dp_dft_matrix_create_flat (ly, lx, fc_rows, df_rows,
                                                 count_rows, fc_cols, df_cols,
                                                 count_cols, sign, nthreads);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "MatrixDFT: ly, lx and both counts must be non-zero, "
                       "the centres and spacings finite, and sign +1 or -1");
      return -1;
    }
  return 0;
}

static PyObject *
MatrixDFTObj_reset (MatrixDFTObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  dp_dft_matrix_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
MatrixDFTObj_execute_max_out (MatrixDFTObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  Py_ssize_t n_in = 0;
  if (!PyArg_ParseTuple (args, "n", &n_in))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_dft_matrix_execute_max_out (self->handle, (size_t)n_in));
}

static PyObject *
MatrixDFTObj_execute (MatrixDFTObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  static char       *_kwlist[]         = { "x", "in_row_stride", "out", NULL };
  PyObject          *x_obj             = NULL;
  PyObject          *in_row_stride_obj = NULL;
  unsigned long long in_row_stride_raw = 0;
  PyObject          *out_obj           = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|OO", _kwlist, &x_obj,
                                    &in_row_stride_obj, &out_obj))
    return NULL;
  if (in_row_stride_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (in_row_stride_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      in_row_stride_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((in_row_stride_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || in_row_stride_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "in_row_stride: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         in_row_stride = (size_t)in_row_stride_raw;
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
          PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
          return NULL;
        }
      size_t _omax    = dp_dft_matrix_execute_max_out (self->handle, x_len);
      size_t _min_cap = _omax;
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
          PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
          return NULL;
        }
      size_t n_out = dp_dft_matrix_execute (
          self->handle, x, x_len, in_row_stride,
          (float _Complex *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (x_arr);
      if (n_out == (SIZE_MAX))
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_ValueError,
                           "MatrixDFT.execute refused: the input must hold "
                           "at least (Ly - 1) * in_row_stride + Lx samples; "
                           "in_row_stride must be 0 (contiguous) or at least "
                           "Lx; the output must hold rows * cols samples; "
                           "and (Ly - 1) * in_row_stride + Lx must fit in a "
                           "size_t");
          return NULL;
        }
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "MatrixDFT.execute: wrote %zu elements into a buffer of %zu",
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
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  size_t _need = x_len;
  size_t _cap  = dp_dft_matrix_execute_max_out (self->handle, x_len);
  (void)_need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "MatrixDFT.execute: output of %zu elements is too large",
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
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  size_t n_out = dp_dft_matrix_execute (self->handle, x, x_len, in_row_stride,
                                        _d0, _cap);
  Py_DECREF (x_arr);
  if (n_out == (SIZE_MAX))
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_ValueError,
                       "MatrixDFT.execute refused: the input must hold at "
                       "least (Ly - 1) * in_row_stride + Lx samples; "
                       "in_row_stride must be 0 (contiguous) or at least Lx; "
                       "the output must hold rows * cols samples; and (Ly - "
                       "1) * in_row_stride + Lx must fit in a size_t");
      return NULL;
    }
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "MatrixDFT.execute: wrote %zu elements into a buffer of %zu",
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
MatrixDFTObj_retune (MatrixDFTObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "fc_rows", "fc_cols", NULL };
  double       fc_rows   = 0.0;
  double       fc_cols   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dd", _kwlist, &fc_rows,
                                    &fc_cols))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  int _rc = dp_dft_matrix_retune (self->handle, fc_rows, fc_cols);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "MatrixDFT.retune refused: both centres must be finite, "
                    "with |fc| max(L - 1, 1) at most DBL_MAX / 8 on its "
                    "axis; the object keeps the centres it had",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
MatrixDFTObj_state_bytes (MatrixDFTObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_dft_matrix_state_bytes (self->handle));
}

static PyObject *
MatrixDFTObj_get_state (MatrixDFTObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  size_t    _n = dp_dft_matrix_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_dft_matrix_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
MatrixDFTObj_set_state (MatrixDFTObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_dft_matrix_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_dft_matrix_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
MatrixDFT_getprop_ly (MatrixDFTObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dft_matrix_get_ly (self->handle));
}
static PyObject *
MatrixDFT_getprop_lx (MatrixDFTObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dft_matrix_get_lx (self->handle));
}
static PyObject *
MatrixDFT_getprop_count_rows (MatrixDFTObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dft_matrix_get_count_rows (self->handle));
}
static PyObject *
MatrixDFT_getprop_count_cols (MatrixDFTObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "MatrixDFT is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_dft_matrix_get_count_cols (self->handle));
}

static PyGetSetDef MatrixDFT_getset[]
    = { { "ly", (getter)MatrixDFT_getprop_ly, NULL,
          "Input length Ly of the object.\n", NULL },
        { "lx", (getter)MatrixDFT_getprop_lx, NULL,
          "Input length Lx of the object.\n", NULL },
        { "count_rows", (getter)MatrixDFT_getprop_count_rows, NULL,
          "Row-bin count R.\n", NULL },
        { "count_cols", (getter)MatrixDFT_getprop_count_cols, NULL,
          "Column-bin count C.\n", NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
MatrixDFTObj_destroy (MatrixDFTObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_dft_matrix_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
MatrixDFTObj_enter (MatrixDFTObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
MatrixDFTObj_exit (MatrixDFTObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_dft_matrix_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef MatrixDFTObj_methods[] = {
  { "reset", (PyCFunction)MatrixDFTObj_reset, METH_NOARGS,
    "Return the object to its post-create state.\n"
    "\n"
    "The centres are the ones given at create. The scratch is not cleared:\n"
    "each execute overwrites the scratch it reads, so a reset would only\n"
    "spend a memset. Nothing here changes what a blob records.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dft import MatrixDFT\n"
    ">>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,\n"
    "...               fc_cols=0.2, df_cols=0.25, count_cols=1)\n"
    ">>> x = np.arange(8, dtype=np.complex64)\n"
    ">>> at_create = m.execute(x)\n"
    ">>> m.retune(0.3, 0.4)\n"
    ">>> bool((m.execute(x) == at_create).all())  # moved to 0.3 and 0.4\n"
    "False\n"
    ">>> m.reset()  # back to 0.1 and 0.2; the scratch is left as it is\n"
    ">>> bool((m.execute(x) == at_create).all())\n"
    "True\n" },

  { "execute", (PyCFunction)(void *)MatrixDFTObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, in_row_stride, out) -> ndarray\n"
    "\n"
    "Evaluate the R x C bins of one section.\n"
    "\n"
    "The input is read at `in[y * in_row_stride + x]` for `y < Ly` and `x <\n"
    "Lx`. The output is R x C row-major, `out[r * C + c]`. The stage order\n"
    "is the one the cost formula chooses (see the file comment).\n"
    "\n"
    "The output is flat, R * C samples, row-major: sample `r * C + c` is bin\n"
    "`(r, c)`, with rows the y bins. Reshape it to `(R, C)` to read it that\n"
    "way.\n"
    "\n"
    "Takes a non-const state because it owns the scratch.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    The input, at least `n_in` samples.\n"
    "in_row_stride : int, default 0\n"
    "    Distance between row starts. 0 selects `Lx`; any other value must\n"
    "    be at least `Lx`.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Receives R * C samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    R * C on success. `SIZE_MAX` with nothing written when any refusal\n"
    "    in the file comment holds.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns ``SIZE_MAX``, its refusal value, in place of\n"
    "    a count. The exception message is ``MatrixDFT.execute refused: the\n"
    "    input must hold at least (Ly - 1) * in_row_stride + Lx samples;\n"
    "    in_row_stride must be 0 (contiguous) or at least Lx; the output\n"
    "    must hold rows * cols samples; and (Ly - 1) * in_row_stride + Lx\n"
    "    must fit in a size_t``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dft import MatrixDFT\n"
    ">>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.1, df_rows=0.0625,\n"
    "...               count_rows=3, fc_cols=0.2, df_cols=0.125,\n"
    "...               count_cols=5)\n"
    ">>> y = m.execute(np.ones(32, dtype=np.complex64), in_row_stride=8)\n"
    ">>> y.reshape(3, 5).shape\n"
    "(3, 5)\n" },
  { "execute_max_out", (PyCFunction)MatrixDFTObj_execute_max_out, METH_VARARGS,
    "execute_max_out(n_in) -> int\n"
    "\n"
    "The largest output a call can write, R * C.\n"
    "\n"
    "Independent of n_in. Use it to size an `out` buffer before execute().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_in : int\n"
    "    Ignored. Present so the size query matches execute().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    R * C samples.\n" },
  { "retune", (PyCFunction)(void *)MatrixDFTObj_retune,
    METH_VARARGS | METH_KEYWORDS,
    "retune(fc_rows, fc_cols) -> None\n"
    "\n"
    "Move the two centres and rebuild the phasors.\n"
    "\n"
    "The spacings and counts are fixed at create, so the baseband kernels\n"
    "are not rebuilt. Only the phasors `a[n]` of both axes are recomputed,\n"
    "which is the cost one candidate pays per retune.\n"
    "\n"
    "A non-finite centre is refused before anything is written, so the\n"
    "object keeps the centres it had. So is a finite centre past the range\n"
    "rule of create, `|fc| max(L - 1, 1) <= DBL_MAX / 8` on its axis\n"
    "(`1e308` on an axis of any length). The Python method raises ValueError\n"
    "on refusal.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fc_rows : float\n"
    "    New row-axis centre. Refused unless `|fc_rows| max(Ly - 1, 1) <=\n"
    "    DBL_MAX / 8`.\n"
    "fc_cols : float\n"
    "    New column-axis centre. Refused unless `|fc_cols| max(Lx - 1, 1) <=\n"
    "    DBL_MAX / 8`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``MatrixDFT.retune refused: both centres must be finite, with |fc|\n"
    "    max(L - 1, 1) at most DBL_MAX / 8 on its axis; the object keeps the\n"
    "    centres it had``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.dft import MatrixDFT\n"
    ">>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,\n"
    "...               fc_cols=0.2, df_cols=0.25, count_cols=1)\n"
    ">>> m.retune(0.3, 0.4)  # moves the centres; the kernels are not "
    "rebuilt\n" },
  { "state_bytes", (PyCFunction)MatrixDFTObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the MatrixDFT has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)MatrixDFTObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the MatrixDFT has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)MatrixDFTObj_set_state, METH_O,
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
    "``RuntimeError`` if the MatrixDFT has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)MatrixDFTObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)MatrixDFTObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a MatrixDFT be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "MatrixDFT\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)MatrixDFTObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the MatrixDFT.\n"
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

static PyTypeObject MatrixDFTObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dft.MatrixDFT",
  .tp_basicsize                           = sizeof (MatrixDFTObject),
  .tp_dealloc                             = (destructor)MatrixDFTObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create with scalar arguments: the Python constructor.\n"
    "\n"
    "Unpacks `fc_rows, df_rows, count_rows` into the row axis and the three\n"
    "column arguments into the column axis, then calls "
    "dp_dft_matrix_create().\n"
    "It refuses nothing of its own: every refusal is "
    "dp_dft_matrix_create()'s.\n"
    "\n"
    "A 4 x 8 section of ones holds one tone at zero frequency. Three row "
    "bins\n"
    "and five column bins centred there peak at the middle bin, with the sum "
    "of\n"
    "the 32 samples:\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ly : int\n"
    "    Rows of the input section (slow axis).\n"
    "lx : int\n"
    "    Columns of the input section (fast axis).\n"
    "fc_rows : float\n"
    "    Centre frequency of the row bins, in cycles per sample.\n"
    "df_rows : float\n"
    "    Spacing of the row bins, in cycles per sample.\n"
    "count_rows : int\n"
    "    Number of row bins, R.\n"
    "fc_cols : float\n"
    "    Centre frequency of the column bins, in cycles per sample.\n"
    "df_cols : float\n"
    "    Spacing of the column bins, in cycles per sample.\n"
    "count_cols : int\n"
    "    Number of column bins, C.\n"
    "sign : int, default -1\n"
    "    -1 for the forward transform, +1 for the inverse.\n"
    "nthreads : int, default 1\n"
    "    Accepted, and ignored until the threads step lands. Results do not\n"
    "    depend on it.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``MatrixDFT: ly, lx "
    "and\n"
    "    both counts must be non-zero, the centres and spacings finite, and "
    "sign\n"
    "    +1 or -1``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dft import MatrixDFT\n"
    ">>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.0, df_rows=0.125, count_rows=3,\n"
    "...               fc_cols=0.0, df_cols=0.0625, count_cols=5)\n"
    ">>> y = m.execute(np.ones(32, dtype=np.complex64)).reshape(3, 5)\n"
    ">>> [int(i) for i in np.unravel_index(np.abs(y).argmax(), y.shape)]\n"
    "[1, 2]\n"
    ">>> round(float(y[1, 2].real), 3)\n"
    "32.0\n",
  .tp_methods = MatrixDFTObj_methods,
  .tp_getset  = MatrixDFT_getset,
  .tp_new     = MatrixDFTObj_new,
  .tp_init    = (initproc)MatrixDFTObj_init,
};
