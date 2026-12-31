/* jm:generated interp_ext_interp_table.c */
/*
 * interp_ext_interp_table.c — InterpolatedTable type for the interp module.
 *
 * Included by interp_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in interp_ext_interp_table_extra.c.
 * Do NOT compile this file directly — only interp_ext.c is compiled.
 */
/* ======================================================== */
/* InterpolatedTableObject — wraps dp_interp_table_state_t *       */
/* ======================================================== */

#include "doppler/interp_table/interp_table_core.h"

typedef struct
{
  PyObject_HEAD dp_interp_table_state_t *handle;
} InterpolatedTableObject;

static void
InterpolatedTableObj_dealloc (InterpolatedTableObject *self)
{
  if (self->handle)
    dp_interp_table_destroy (self->handle);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
InterpolatedTableObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  InterpolatedTableObject *self
      = (InterpolatedTableObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
InterpolatedTableObj_init (InterpolatedTableObject *self, PyObject *args,
                           PyObject *kwds)
{
  static char *kwlist[]   = { "table", "method", NULL };
  PyObject    *table_obj  = NULL;
  const char  *method_str = "linear";

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|s", kwlist, &table_obj,
                                    &method_str))
    return -1;
  int method = 0;
  if (strcmp (method_str, "floor") == 0)
    method = 0;
  else if (strcmp (method_str, "nearest") == 0)
    method = 1;
  else if (strcmp (method_str, "linear") == 0)
    method = 2;
  else
    {
      PyErr_Format (
          PyExc_ValueError,
          "method must be one of \"floor\", \"nearest\", \"linear\", got '%s'",
          method_str);
      return -1;
    }
  PyArrayObject *table_arr = jm_array_arg (table_obj, NPY_COMPLEX128,
                                           NPY_ARRAY_C_CONTIGUOUS, "table");
  if (!table_arr)
    {
      return -1;
    }
  size_t table_len = (size_t)PyArray_SIZE (table_arr);
  self->handle     = dp_interp_table_create (
      (const double _Complex *)PyArray_DATA (table_arr), table_len, method);
  Py_DECREF (table_arr);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError,
                       "dp_interp_table_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
InterpolatedTableObj_reset (InterpolatedTableObject *self,
                            PyObject                *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "InterpolatedTable is destroyed");
      return NULL;
    }
  dp_interp_table_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
InterpolatedTableObj_execute_max_out (InterpolatedTableObject *self,
                                      PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "InterpolatedTable is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_interp_table_execute_max_out (self->handle));
}

static PyObject *
InterpolatedTableObj_execute (InterpolatedTableObject *self, PyObject *args,
                              PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "InterpolatedTable is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj    = NULL;
  PyObject    *out_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &in_obj,
                                    &out_obj))
    return NULL;
  PyArrayObject *in_arr
      = jm_array_arg (in_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "x");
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
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX128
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
          = jm_array_arg (out_obj, NPY_COMPLEX128,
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
          PyErr_SetString (PyExc_RuntimeError,
                           "InterpolatedTable is destroyed");
          return NULL;
        }
      size_t _omax    = dp_interp_table_execute_max_out (self->handle);
      size_t _min_cap = _omax > (size_t)n ? _omax : ((size_t)n);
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
          PyErr_SetString (PyExc_RuntimeError,
                           "InterpolatedTable is destroyed");
          return NULL;
        }
      size_t n_out = dp_interp_table_execute (
          self->handle, (const double *)PyArray_DATA (in_arr), (size_t)n,
          (double _Complex *)PyArray_DATA (out_arr), _cap);
      Py_DECREF (in_arr);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "InterpolatedTable.execute: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX128,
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
      PyErr_SetString (PyExc_RuntimeError, "InterpolatedTable is destroyed");
      return NULL;
    }
  size_t _need = (size_t)n;
  size_t _cap  = dp_interp_table_execute_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "InterpolatedTable.execute: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX128);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  double _Complex *_d0
      = (double _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "InterpolatedTable is destroyed");
      return NULL;
    }
  size_t n_out = dp_interp_table_execute (
      self->handle, (const double *)PyArray_DATA (in_arr), (size_t)n, _d0,
      _cap);
  Py_DECREF (in_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "InterpolatedTable.execute: wrote %zu elements into a buffer of %zu",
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
InterpolatedTable_getprop_n (InterpolatedTableObject *self,
                             void                    *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "InterpolatedTable is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong ((unsigned long long)self->handle->n);
}

static PyGetSetDef InterpolatedTable_getset[]
    = { { "n", (getter)InterpolatedTable_getprop_n, NULL,
          "Table length (one period), read-only.\n", NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
InterpolatedTableObj_destroy (InterpolatedTableObject *self,
                              PyObject                *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      dp_interp_table_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
InterpolatedTableObj_enter (InterpolatedTableObject *self,
                            PyObject                *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
InterpolatedTableObj_exit (InterpolatedTableObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      dp_interp_table_destroy (self->handle);
      self->handle = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef InterpolatedTableObj_methods[] = {
  { "reset", (PyCFunction)InterpolatedTableObj_reset, METH_NOARGS,
    "No-op: InterpolatedTable is purely a function of (table, method,\n"
    "point) with no running state to reset.\n"
    "\n"
    "Present only to satisfy the common object interface; each execute()\n"
    "depends solely on its inputs, so a call before or after reset() returns\n"
    "identical samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.interp import InterpolatedTable\n"
    ">>> table = InterpolatedTable(\n"
    "...     np.array([0.0, 1.0, 2.0], dtype=np.complex128))\n"
    ">>> table.reset()                     # no running state to clear\n"
    ">>> table.execute(np.array([1.5]))   # unchanged: (table, point)\n"
    "array([1.5+0.j])\n" },

  { "execute", (PyCFunction)(void *)InterpolatedTableObj_execute,
    METH_VARARGS | METH_KEYWORDS,
    "execute(x, out) -> ndarray\n"
    "\n"
    "Evaluate the table at each of n_in points via periodic\n"
    "interpolation.\n"
    "\n"
    "Each point is wrapped mod the table length (any real value, any sign)\n"
    "and evaluated per the configured method:\n"
    "\n"
    "- floor:   nearest index below (`table[floor(point) mod n]`)\n"
    "- nearest: closer of the floor/next index (0.5 ties pick floor)\n"
    "- linear:  linear fit across the two bracketing indices\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float64]\n"
    "    Points to evaluate, length n_in.\n"
    "out : npt.NDArray[np.complex128] | None\n"
    "    Output buffer; must hold at least n_in values.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex128]\n"
    "    min(n_in, max_out) interpolated points.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.interp import InterpolatedTable\n"
    ">>> import numpy as np\n"
    ">>> ramp = InterpolatedTable(\n"
    "...     np.array([0.0, 1.0, 2.0], dtype=np.complex128))\n"
    ">>> ramp.execute(np.array([0.5, 1.1]))\n"
    "array([0.5+0.j, 1.1+0.j])\n" },
  { "execute_max_out", (PyCFunction)InterpolatedTableObj_execute_max_out,
    METH_NOARGS,
    "execute_max_out() -> int\n"
    "\n"
    "No fixed cap -- execute()'s output is always sized to exactly match\n"
    "its own input length, so an `out=` buffer only ever needs to be at\n"
    "least that many elements (never a larger, unrelated minimum).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Always 0, meaning \"no fixed capacity\": size the output to the "
    "input\n"
    "    length instead.\n" },
  { "destroy", (PyCFunction)InterpolatedTableObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)InterpolatedTableObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a InterpolatedTable be used in a `with` statement so its C\n"
    "resources are released deterministically on exit rather than at\n"
    "collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "InterpolatedTable\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)InterpolatedTableObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the InterpolatedTable.\n"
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

static PyTypeObject InterpolatedTableObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.interp.InterpolatedTable",
  .tp_basicsize                           = sizeof (InterpolatedTableObject),
  .tp_dealloc = (destructor)InterpolatedTableObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Create an InterpolatedTable instance.\n"
    "\n"
    "Copies table internally; the caller's own array can be freed or "
    "modified\n"
    "afterward with no effect on this instance.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "table : NDArray[np.complex128]\n"
    "    Complex table, one period, length table_len.\n"
    "method : Literal[\"floor\", \"nearest\", \"linear\"], default "
    "\"linear\"\n"
    "    How a lookup between table points resolves: the point below, the\n"
    "    nearest point, or linear interpolation.\n"
    "    One of ``\"floor\"``, ``\"nearest\"``, ``\"linear\"``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.interp import InterpolatedTable\n"
    ">>> import numpy as np\n"
    ">>> t = InterpolatedTable(\n"
    "...     np.array([0.0, 1.0, 2.0], dtype=np.complex128),\n"
    "...     method=\"linear\")\n"
    ">>> t.n\n"
    "3\n",
  .tp_methods = InterpolatedTableObj_methods,
  .tp_getset  = InterpolatedTable_getset,
  .tp_new     = InterpolatedTableObj_new,
  .tp_init    = (initproc)InterpolatedTableObj_init,
};
