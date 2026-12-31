/* jm:generated detection_ext_lockdet.c */
/*
 * detection_ext_lockdet.c — LockDet type for the detection module.
 *
 * Included by detection_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in detection_ext_lockdet_extra.c.
 * Do NOT compile this file directly — only detection_ext.c is compiled.
 */
/* ======================================================== */
/* LockDetObject — wraps dp_lockdet_state_t *       */
/* ======================================================== */

#include "doppler/lockdet/lockdet_core.h"

typedef struct
{
  PyObject_HEAD dp_lockdet_state_t *handle;
  dp_lockdet_state_t *_jm_parked; /* gh-2187: freed by tp_dealloc */
} LockDetObject;

static void
LockDetObj_dealloc (LockDetObject *self)
{
  /* gh-2187: destroy() parks the state here instead of
     freeing it under the capsule this object lent; it is
     gone now, so the free is now. */
  if (self->handle)
    dp_lockdet_destroy (self->handle);
  if (self->_jm_parked)
    dp_lockdet_destroy (self->_jm_parked);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
LockDetObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  LockDetObject *self = (LockDetObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
LockDetObj_init (LockDetObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "up_thresh", "down_thresh", "n_up", "n_down", NULL };
  double    up_thresh   = 1.0;
  double    down_thresh = 1.0;
  long long n_up_raw    = 1;
  long long n_down_raw  = 1;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|ddLL", kwlist, &up_thresh,
                                    &down_thresh, &n_up_raw, &n_down_raw))
    return -1;
  if (n_up_raw < 0 || n_up_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_up: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_up_raw, (long long)0, (long long)UINT32_MAX);
      return -1;
    }
  uint32_t n_up = (uint32_t)n_up_raw;
  if (n_down_raw < 0 || n_down_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_down: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_down_raw, (long long)0,
                    (long long)UINT32_MAX);
      return -1;
    }
  uint32_t n_down = (uint32_t)n_down_raw;
  self->handle    = dp_lockdet_create (up_thresh, down_thresh, n_up, n_down);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_MemoryError, "dp_lockdet_create returned NULL");
      return -1;
    }
  return 0;
}

static PyObject *
LockDet_step (LockDetObject *self, PyObject *args)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  double x;
  if (!PyArg_ParseTuple (args, "d", &x))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  int y = dp_lockdet_step (self->handle, x);
  return PyLong_FromLong ((long)y);
}

static PyObject *
LockDet_steps (LockDetObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  static char *kwlist[] = { "x", "out", NULL };
  PyObject    *in_obj   = NULL;
  PyObject    *out_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", kwlist, &in_obj,
                                    &out_obj))
    return NULL;

  PyArrayObject *in_arr = (PyArrayObject *)jm_array_arg (
      in_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "x");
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
          PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
          return NULL;
        }
      dp_lockdet_steps (self->handle, (const double *)PyArray_DATA (in_arr),
                        (int *)PyArray_DATA (out_arr), (size_t)n);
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
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  dp_lockdet_steps (self->handle, (const double *)PyArray_DATA (in_arr),
                    (int *)PyArray_DATA ((PyArrayObject *)out_arr), (size_t)n);

  Py_DECREF (in_arr);
  return out_arr;
}

static PyObject *
LockDetObj_configure (LockDetObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  static char *_kwlist[]
      = { "up_thresh", "down_thresh", "n_up", "n_down", NULL };
  double    up_thresh   = 0.0;
  double    down_thresh = 0.0;
  long long n_up_raw    = 0LL;
  long long n_down_raw  = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddLL", _kwlist, &up_thresh,
                                    &down_thresh, &n_up_raw, &n_down_raw))
    return NULL;
  if (n_up_raw < 0 || n_up_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_up: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_up_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_up = (uint32_t)n_up_raw;
  if (n_down_raw < 0 || n_down_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_down: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_down_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_down = (uint32_t)n_down_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  dp_lockdet_configure (self->handle, up_thresh, down_thresh, n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
LockDetObj_set_rates (LockDetObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "interval", "p_miss", "p_false", NULL };
  double       interval  = 0.0;
  double       p_miss    = 0.0;
  double       p_false   = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddd", _kwlist, &interval,
                                    &p_miss, &p_false))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  int _rc = dp_lockdet_set_rates (self->handle, interval, p_miss, p_false);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "set_rates: interval must be finite and > 0, and p_miss "
                    "and p_false strictly between 0 and 1",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
LockDetObj_set_counts (LockDetObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  static char *_kwlist[]  = { "n_up", "n_down", NULL };
  long long    n_up_raw   = 0LL;
  long long    n_down_raw = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "LL", _kwlist, &n_up_raw,
                                    &n_down_raw))
    return NULL;
  if (n_up_raw < 0 || n_up_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_up: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_up_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_up = (uint32_t)n_up_raw;
  if (n_down_raw < 0 || n_down_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_down: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_down_raw, (long long)0,
                    (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_down = (uint32_t)n_down_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  dp_lockdet_set_counts (self->handle, n_up, n_down);
  Py_RETURN_NONE;
}

static PyObject *
LockDetObj_reset (LockDetObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  dp_lockdet_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
LockDetObj_state_bytes (LockDetObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_lockdet_state_bytes (self->handle));
}

static PyObject *
LockDetObj_get_state (LockDetObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  size_t    _n = dp_lockdet_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_lockdet_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
LockDetObj_set_state (LockDetObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_lockdet_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_lockdet_set_state (self->handle, PyBytes_AS_STRING (arg)) != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
LockDet_getprop_up_thresh (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_lockdet_get_up_thresh (self->handle));
}
static int
LockDet_setprop_up_thresh (LockDetObject *self, PyObject *value,
                           void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return -1;
    }
  dp_lockdet_set_up_thresh (self->handle, v);
  return 0;
}
static PyObject *
LockDet_getprop_down_thresh (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_lockdet_get_down_thresh (self->handle));
}
static int
LockDet_setprop_down_thresh (LockDetObject *self, PyObject *value,
                             void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return -1;
    }
  dp_lockdet_set_down_thresh (self->handle, v);
  return 0;
}
static PyObject *
LockDet_getprop_n_up (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong ((unsigned long)self->handle->n_up);
}
static PyObject *
LockDet_getprop_n_down (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong ((unsigned long)self->handle->n_down);
}
static PyObject *
LockDet_getprop_cnt (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLong ((unsigned long)self->handle->cnt);
}
static PyObject *
LockDet_getprop_locked (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)(self->handle->locked));
}
static PyObject *
LockDet_getprop_interval (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->interval);
}
static PyObject *
LockDet_getprop_p_miss (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->p_miss);
}
static PyObject *
LockDet_getprop_p_false (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (self->handle->p_false);
}
static PyObject *
LockDet_getprop__capsule (LockDetObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "LockDet is destroyed");
      return NULL;
    }
  /* Lent, not owned: the capsule never frees the pointer, and
     holds LockDet, so the pointer lives as long as it. */
  return jm_capsule_lend ((void *)(self->handle), "doppler.detection.lockdet",
                          (PyObject *)self);
}

static PyGetSetDef LockDet_getset[] = {
  { "up_thresh", (getter)LockDet_getprop_up_thresh,
    (setter)LockDet_setprop_up_thresh, "The declare threshold.\n", NULL },
  { "down_thresh", (getter)LockDet_getprop_down_thresh,
    (setter)LockDet_setprop_down_thresh, "The drop threshold.\n", NULL },
  { "n_up", (getter)LockDet_getprop_n_up, NULL,
    "consecutive hits required to declare (>= 1).\n", NULL },
  { "n_down", (getter)LockDet_getprop_n_down, NULL,
    "consecutive misses required to drop (>= 1).\n", NULL },
  { "cnt", (getter)LockDet_getprop_cnt, NULL,
    "Running consecutive-look verify counter: hits toward a declare while "
    "unlocked, misses toward a drop while locked.\n",
    NULL },
  { "locked", (getter)LockDet_getprop_locked, NULL,
    "Current decision (True = locked).\n", NULL },
  { "interval", (getter)LockDet_getprop_interval, NULL,
    "Samples between checks, as stated by set_rates(); 0 when not stated.\n",
    NULL },
  { "p_miss", (getter)LockDet_getprop_p_miss, NULL,
    "Chance that one check misses with the signal present; 0 when not "
    "stated.\n",
    NULL },
  { "p_false", (getter)LockDet_getprop_p_false, NULL,
    "Chance that one check passes on noise; 0 when not stated.\n", NULL },
  { "_capsule", (getter)LockDet_getprop__capsule, NULL,
    "This object's lock detector, lent to LockCombine.watch(). The watch "
    "keeps it alive.\n",
    NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
LockDetObj_destroy (LockDetObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      /* gh-2187: the capsule this object lent points into the
         state; the free waits for tp_dealloc, and every method
         refuses from here on. */
      self->_jm_parked = self->handle;
      self->handle     = NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
LockDetObj_enter (LockDetObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
LockDetObj_exit (LockDetObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      /* gh-2187: the capsule this object lent points into the
         state; the free waits for tp_dealloc, and every method
         refuses from here on. */
      self->_jm_parked = self->handle;
      self->handle     = NULL;
    }
  Py_RETURN_NONE;
}

static PyMethodDef LockDetObj_methods[] = {
  { "step", (PyCFunction)LockDet_step, METH_VARARGS,
    "step(x) -> int\n"
    "\n"
    "Feed one look of the lock metric; return the current decision.\n"
    "\n"
    "Unlocked: a hit (`x > up_thresh`) advances the verify run and the\n"
    "n_up-th consecutive hit declares lock; any miss resets the run. Locked:\n"
    "a miss (`x < down_thresh`) advances the run and the n_down-th\n"
    "consecutive miss drops the lock; any hit (`x >= down_thresh`) resets\n"
    "it. A metric inside the `[down_thresh, up_thresh]` band is sticky — it\n"
    "neither advances a declare nor a drop.\n"
    "\n"
    "A **non-finite look is a miss in both states**: it never advances a\n"
    "declare, and while locked it advances the drop run like any other miss.\n"
    "An unknown lock is not a lock, which is the rule util_core.h states for\n"
    "lock statistics generally. So a metric that goes NaN drops the lock\n"
    "after n_down looks rather than holding it lit indefinitely.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : float\n"
    "    Lock metric for this look. Non-finite counts as a miss.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Decision after this look (1 = locked, 0 = not).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=3)\n"
    ">>> [d.step(2.0), d.step(2.0)]     # declared on the 2nd straight hit\n"
    "[0, 1]\n"
    ">>> d.step(1.3)                    # in the hysteresis band: stays up\n"
    "1\n"
    ">>> [d.step(1.0), d.step(1.0), d.step(1.0)]  # 3rd straight miss drops\n"
    "[1, 1, 0]\n"
    "\n" },
  { "steps", (PyCFunction)(void *)LockDet_steps, METH_VARARGS | METH_KEYWORDS,
    "steps(x[, out]) -> ndarray\n"
    "\n"
    "Run a block of lock-metric looks through the detector. Applies\n"
    "dp_lockdet_step() to each look in turn, so the decision flag and the\n"
    "in-flight verify run carry across the block exactly as they would look\n"
    "by look — a signal can be processed in frames of any size with no seam.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.float64]\n"
    "    Lock-metric looks, one scalar per look (length >= n).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.int32]\n"
    "    Output sample.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)\n"
    ">>> x = np.array([2.0, 2.0, 1.0, 2.0])   # declares on the 2nd hit\n"
    ">>> d.steps(x).tolist()\n"
    "[0, 1, 1, 1]\n"
    "\n" },

  { "configure", (PyCFunction)(void *)LockDetObj_configure,
    METH_VARARGS | METH_KEYWORDS,
    "configure(up_thresh, down_thresh, n_up, n_down) -> None\n"
    "\n"
    "Re-tune thresholds and verify counts; a live lock survives, the "
    "in-flight verify run restarts under the new config.\n"
    "\n"
    "The current locked flag survives (a live lock is not dropped by a\n"
    "re-tune); the in-flight verify counter is cleared so the next run is\n"
    "counted entirely under the new config.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "up_thresh : float\n"
    "    Declare threshold (hit when metric > up_thresh).\n"
    "down_thresh : float\n"
    "    Drop threshold (miss when metric < down_thresh).\n"
    "n_up : int\n"
    "    Consecutive hits to declare; clamped to >= 1.\n"
    "n_down : int\n"
    "    Consecutive misses to drop; clamped to >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)\n"
    ">>> d.configure(up_thresh=3.0, down_thresh=2.5, n_up=1, n_down=1)\n"
    ">>> d.up_thresh          # thresholds re-tuned in place\n"
    "3.0\n"
    ">>> d.step(4.0)          # a single hit now declares (n_up=1)\n"
    "1\n" },
  { "set_rates", (PyCFunction)(void *)LockDetObj_set_rates,
    METH_VARARGS | METH_KEYWORDS,
    "set_rates(interval, p_miss, p_false) -> None\n"
    "\n"
    "State how often this detector checks, and how often a check is\n"
    "wrong.\n"
    "\n"
    "A detector sees only numbers, so it cannot know what its thresholds\n"
    "were sized for. Whoever sized them says so here, and the verify counts\n"
    "can then be sized for a chance over a span of time. The decision itself\n"
    "does not read these.\n"
    "\n"
    "The interval is in samples into whatever feeds the detector, because an\n"
    "object that tracks has no sample rate; whoever sizes the counts\n"
    "supplies it (dp_lock_flag_t::rate). A detector stepped by hand may\n"
    "count in anything, seconds included.\n"
    "\n"
    "Each check must be independent of the last: a statistic smoothed over\n"
    "many looks and checked on every one of them repeats itself, and rates\n"
    "stated for it promise more than it delivers.\n"
    "\n"
    "Every call that moves a threshold clears all three (dp_lockdet_init(),\n"
    "dp_lockdet_configure() and the two threshold setters), because they\n"
    "belong to the thresholds they were measured at. A change that alters\n"
    "the checks without moving a threshold, such as another block length or\n"
    "loop bandwidth, makes them stale too: whoever makes it states them\n"
    "again.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "interval : float\n"
    "    Time between checks, in samples; finite and > 0.\n"
    "p_miss : float\n"
    "    Chance that one check misses with the signal present, strictly\n"
    "    between 0 and 1.\n"
    "p_false : float\n"
    "    Chance that one check passes on noise, strictly between 0 and 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_rates: interval must be finite and > 0, and p_miss and\n"
    "    p_false strictly between 0 and 1``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=3)\n"
    ">>> d.interval                       # not stated yet\n"
    "0.0\n"
    ">>> d.set_rates(interval=4000, p_miss=0.01, p_false=1e-3)\n"
    ">>> d.p_miss\n"
    "0.01\n"
    ">>> d.configure(3.0, 2.5, 2, 3)      # new thresholds: state them again\n"
    ">>> d.interval\n"
    "0.0\n" },
  { "set_counts", (PyCFunction)(void *)LockDetObj_set_counts,
    METH_VARARGS | METH_KEYWORDS,
    "set_counts(n_up, n_down) -> None\n"
    "\n"
    "Change the verify counts alone.\n"
    "\n"
    "The thresholds, the stated rates and the current decision stay; the\n"
    "in-flight verify run restarts, so it is counted wholly under the new\n"
    "counts.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_up : int\n"
    "    Consecutive hits to declare; clamped to >= 1.\n"
    "n_down : int\n"
    "    Consecutive misses to drop; clamped to >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(2.0, 1.5)\n"
    ">>> d.set_rates(4000, 0.01, 1e-3)\n"
    ">>> d.set_counts(3, 5)\n"
    ">>> d.n_up, d.n_down, d.p_miss\n"
    "(3, 5, 0.01)\n" },
  { "reset", (PyCFunction)LockDetObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Drop the lock and clear the verify counter; keep the config.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.detection import LockDet\n"
    ">>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=1, n_down=1)\n"
    ">>> d.step(2.0)          # one hit declares lock (n_up=1)\n"
    "1\n"
    ">>> d.reset()            # drop it and clear the verify run\n"
    ">>> d.locked\n"
    "False\n" },
  { "state_bytes", (PyCFunction)LockDetObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the LockDet has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)LockDetObj_get_state, METH_NOARGS,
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
    "Raises ``RuntimeError`` if the LockDet has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)LockDetObj_set_state, METH_O,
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
    "``RuntimeError`` if the LockDet has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)LockDetObj_destroy, METH_NOARGS,
    "Close the object; the memory goes with its last user.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this, or use the object as a context manager,\n"
    "to end its use at a definite point.\n"
    "\n"
    "A consumer this object's ``_capsule`` was handed to may still hold its\n"
    "pointer, and keeps this object alive while it does: the memory is freed\n"
    "when the last of them, and this object, are gone, not here (gh-2346).\n"
    "Idempotent: calling it again does nothing. Every other method raises\n"
    "``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)LockDetObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a LockDet be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "LockDet\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)LockDetObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the LockDet.\n"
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

static PyTypeObject LockDetObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.detection.LockDet",
  .tp_basicsize                           = sizeof (LockDetObject),
  .tp_dealloc                             = (destructor)LockDetObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc                                 = "LockDet type.\n",
  .tp_methods                             = LockDetObj_methods,
  .tp_getset                              = LockDet_getset,
  .tp_new                                 = LockDetObj_new,
  .tp_init                                = (initproc)LockDetObj_init,
};
