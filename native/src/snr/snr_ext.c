/*
 * snr_ext.c — Python extension module snr
 *
 * Objects:
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/snr/snr_core.h"

#ifndef JM_ARRAY_ARG_DEFINED
#define JM_ARRAY_ARG_DEFINED
/* Convert a Python argument for an array parameter to an ndarray of
 * `typenum` meeting `requirements` -- PyArray_FROM_OTF, except that for a
 * one-byte element type a byte buffer (bytes, bytearray, memoryview) is its
 * bytes, one element per byte (gh-1700). `name` is the parameter, for the
 * message. `hint` is its declared str_hint, or NULL. Declaring one is the
 * opt-in to refusing text (gh-1824): a str, or a bytes numpy would parse as
 * a number, and a str's refusal ends with the hint (gh-1756). With NULL,
 * numpy converts a str as it converts anything else. Returns a new
 * reference, or NULL with an exception. */
static inline PyArrayObject *
jm_array_arg_hint (PyObject *obj, int typenum, int requirements,
                   const char *name, const char *hint)
{
  int one_byte = typenum == NPY_UINT8 || typenum == NPY_INT8;
  int text     = PyUnicode_Check (obj) || (!one_byte && PyBytes_Check (obj));
  if (hint && text)
    {
      /* The hint says where text goes instead: a str's refusal only. */
      int say = PyUnicode_Check (obj);
      PyErr_Format (PyExc_TypeError,
                    "%s must be an array of numbers, not %.200s%s%s", name,
                    Py_TYPE (obj)->tp_name, say ? ": " : "", say ? hint : "");
      return NULL;
    }
  if (one_byte && !PyArray_Check (obj) && PyObject_CheckBuffer (obj))
    {
      PyObject *view = PyMemoryView_FromObject (obj);
      if (!view)
        return NULL;
      if (PyMemoryView_GET_BUFFER (view)->itemsize == 1)
        {
          PyObject *raw = PyArray_FromBuffer (
              view, PyArray_DescrFromType (typenum), -1, 0);
          Py_DECREF (view);
          if (!raw)
            return NULL;
          PyObject *arr = PyArray_FROM_OTF (raw, typenum, requirements);
          Py_DECREF (raw);
          return (PyArrayObject *)arr;
        }
      Py_DECREF (view);
    }
  return (PyArrayObject *)PyArray_FROM_OTF (obj, typenum, requirements);
}
/* `unused` (gh-1747): emitted into every extension translation unit,
 * including one that takes no array, or calls only jm_array_arg_hint above
 * -- which needs no mark, since this wrapper always calls it. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline PyArrayObject *
jm_array_arg (PyObject *obj, int typenum, int requirements, const char *name)
{
  return jm_array_arg_hint (obj, typenum, requirements, name, NULL);
}
#endif /* JM_ARRAY_ARG_DEFINED */

#ifndef JM_INFLIGHT_DEFINED
#define JM_INFLIGHT_DEFINED
/* gh-2272: the GIL-free calls running on one object, so its explicit
 * teardown can wait for them instead of freeing under them. `n` is read
 * and written only with the GIL held. `idle` exists only once a teardown
 * has had to wait: that teardown holds it, and the last call to leave
 * gives it back. */
typedef struct
{
  Py_ssize_t         n;
  int                waiting;
  PyThread_type_lock idle;
} jm_inflight_t;

#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline void
jm_inflight_enter (jm_inflight_t *g)
{
  g->n++;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline void
jm_inflight_leave (jm_inflight_t *g)
{
  if (--g->n == 0 && g->waiting)
    {
      g->waiting = 0;
      PyThread_release_lock (g->idle);
    }
}

/* Called with the GIL held, after the object refuses new calls. Returns
 * with none running: 0, or -1 with MemoryError when no lock could be had,
 * in which case nothing has been waited for. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline int
jm_inflight_wait (jm_inflight_t *g)
{
  while (g->n > 0)
    {
      if (!g->idle)
        {
          g->idle = PyThread_allocate_lock ();
          if (!g->idle)
            {
              PyErr_NoMemory ();
              return -1;
            }
        }
      /* Take the lock, then block on it again with the GIL released:
       * the last jm_inflight_leave releases it. The GIL is dropped by
       * function here, not by the macro pair, so the macro still marks
       * exactly the calls a binding runs without it. */
      (void)PyThread_acquire_lock (g->idle, NOWAIT_LOCK);
      g->waiting        = 1;
      PyThreadState *ts = PyEval_SaveThread ();
      (void)PyThread_acquire_lock (g->idle, WAIT_LOCK);
      PyEval_RestoreThread (ts);
      PyThread_release_lock (g->idle);
    }
  return 0;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static inline void
jm_inflight_free (jm_inflight_t *g)
{
  if (g->idle)
    {
      PyThread_free_lock (g->idle);
      g->idle = NULL;
    }
}
#endif /* JM_INFLIGHT_DEFINED */

#ifndef JM_CAPSULE_LEND_DEFINED
#define JM_CAPSULE_LEND_DEFINED
/* gh-2328: a lent capsule's context is the object that owns its pointer.
 * The destructor releases that reference and nothing else -- the pointer is
 * the owner's to free -- so whoever keeps the capsule keeps the owner. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static void
jm_capsule_lend_release (PyObject *cap)
{
  Py_XDECREF ((PyObject *)PyCapsule_GetContext (cap));
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static PyObject *
jm_capsule_lend (void *ptr, const char *name, PyObject *owner)
{
  PyObject *cap = PyCapsule_New (ptr, name, jm_capsule_lend_release);
  if (!cap)
    return NULL;
  Py_INCREF (owner);
  if (PyCapsule_SetContext (cap, owner) < 0)
    {
      Py_DECREF (owner);
      Py_DECREF (cap);
      return NULL;
    }
  return cap;
}
#endif /* JM_CAPSULE_LEND_DEFINED */

#ifndef JM_OSERROR_DEFINED
#define JM_OSERROR_DEFINED
/* gh-3208: raise OSError(err, "<text>: <the system's reason>", filename).
 * Steals `text`, which may be NULL for the reason alone; `filename` is
 * borrowed and may be NULL. OSError picks its subclass from `err`. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__ ((unused))
#endif
static void
jm_oserror (int err, PyObject *text, PyObject *filename)
{
  if (!text && PyErr_Occurred ())
    return; /* the text could not be made */
#ifdef _MSC_VER
#pragma warning(suppress : 4996) /* strerror: read at once, GIL held */
#endif
  const char *reason = strerror (err);
  PyObject   *msg    = PyUnicode_DecodeLocale (reason, "surrogateescape");
  if (msg && text)
    {
      PyObject *why = msg;
      msg           = PyUnicode_FromFormat ("%U: %U", text, why);
      Py_DECREF (why);
    }
  Py_XDECREF (text);
  if (!msg)
    return;
  PyObject *exc = PyObject_CallFunction (PyExc_OSError, "iOO", err, msg,
                                         filename ? filename : Py_None);
  Py_DECREF (msg);
  if (!exc)
    return;
  PyErr_SetObject ((PyObject *)Py_TYPE (exc), exc);
  Py_DECREF (exc);
}
#endif /* JM_OSERROR_DEFINED */

static PyObject *
_bind_snr_data_aided_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]     = { "soft", "sign_bits", NULL };
  PyObject    *soft_obj      = NULL;
  PyObject    *sign_bits_obj = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &soft_obj,
                                    &sign_bits_obj))
    return NULL;
  PyArrayObject *soft_arr = (PyArrayObject *)jm_array_arg (
      soft_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "soft");
  if (!soft_arr)
    {
      return NULL;
    }
  const float _Complex *soft = (const float _Complex *)PyArray_DATA (soft_arr);
  size_t                soft_len      = (size_t)PyArray_SIZE (soft_arr);
  PyArrayObject        *sign_bits_arr = (PyArrayObject *)jm_array_arg (
      sign_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "sign_bits");
  if (!sign_bits_arr)
    {
      Py_DECREF (soft_arr);
      return NULL;
    }
  const uint8_t *sign_bits     = (const uint8_t *)PyArray_DATA (sign_bits_arr);
  size_t         sign_bits_len = (size_t)PyArray_SIZE (sign_bits_arr);
  double _r = dp_snr_data_aided_db (soft, soft_len, sign_bits, sign_bits_len);
  Py_DECREF (soft_arr);
  Py_DECREF (sign_bits_arr);
  return PyFloat_FromDouble (_r);
}

static PyObject *
_bind_snr_m2m4_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "x", NULL };
  PyObject    *x_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &x_obj))
    return NULL;
  PyArrayObject *x_arr = (PyArrayObject *)jm_array_arg (
      x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  double                _r    = dp_snr_m2m4_db (x, x_len);
  Py_DECREF (x_arr);
  return PyFloat_FromDouble (_r);
}

static PyObject *
_bind_snr_data_aided_db_series (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[]     = { "soft", "sign_bits", "window", NULL };
  PyObject          *soft_obj      = NULL;
  PyObject          *sign_bits_obj = NULL;
  PyObject          *window_obj    = NULL;
  unsigned long long window_raw    = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOO", _kwlist, &soft_obj,
                                    &sign_bits_obj, &window_obj))
    return NULL;
  if (window_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (window_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      window_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((window_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || window_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "window: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         window   = (size_t)window_raw;
  PyArrayObject *soft_arr = (PyArrayObject *)jm_array_arg (
      soft_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "soft");
  if (!soft_arr)
    {
      return NULL;
    }
  const float _Complex *soft = (const float _Complex *)PyArray_DATA (soft_arr);
  size_t                soft_len      = (size_t)PyArray_SIZE (soft_arr);
  PyArrayObject        *sign_bits_arr = (PyArrayObject *)jm_array_arg (
      sign_bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "sign_bits");
  if (!sign_bits_arr)
    {
      Py_DECREF (soft_arr);
      return NULL;
    }
  const uint8_t *sign_bits     = (const uint8_t *)PyArray_DATA (sign_bits_arr);
  size_t         sign_bits_len = (size_t)PyArray_SIZE (sign_bits_arr);
  size_t         _dim_need     = (size_t)(soft_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (soft_arr);
      Py_DECREF (sign_bits_arr);
      PyErr_Format (
          PyExc_OverflowError,
          "snr_data_aided_db_series: output of %zu elements is too large",
          _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_DOUBLE, 0);
  if (!_out)
    {
      Py_DECREF (soft_arr);
      Py_DECREF (sign_bits_arr);
      return NULL;
    }
  dp_snr_data_aided_db_series (soft, soft_len, sign_bits, sign_bits_len,
                               window,
                               (double *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (soft_arr);
  Py_DECREF (sign_bits_arr);
  return _out;
}

static PyObject *
_bind_snr_m2m4_db_series (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[]  = { "x", "window", NULL };
  PyObject          *x_obj      = NULL;
  PyObject          *window_obj = NULL;
  unsigned long long window_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO", _kwlist, &x_obj,
                                    &window_obj))
    return NULL;
  if (window_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (window_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      window_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((window_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || window_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "window: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         window = (size_t)window_raw;
  PyArrayObject *x_arr  = (PyArrayObject *)jm_array_arg (
      x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  size_t                _dim_need = (size_t)(x_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "snr_m2m4_db_series: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_DOUBLE, 0);
  if (!_out)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  dp_snr_m2m4_db_series (x, x_len, window,
                         (double *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (x_arr);
  return _out;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef snr_module_methods[] = {
  { "snr_data_aided_db", (PyCFunction)(void *)_bind_snr_data_aided_db,
    METH_VARARGS | METH_KEYWORDS,
    "Data-aided Es/N0 (dB): strip the known sign, Es/N0 = a^2 / "
    "mean(|z-a|^2).\n"
    "\n"
    "Strips the known transmitted sign (``soft[i] * (sign_bits[i] ? -1 :\n"
    "1)``), then Es/N0 = (mean signal amplitude)^2 / (mean residual power).\n"
    "Scale-invariant (works regardless of the caller's symbol normalization)\n"
    "and polarity-invariant (a global sign flip in ``soft`` changes nothing,\n"
    "since the amplitude is squared) -- so it needs no resolution of an\n"
    "absolute-phase ambiguity a tracking loop may carry.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "soft : npt.NDArray[np.complex64]\n"
    "    Despread complex symbols.\n"
    "sign_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Known transmitted bits (0/1; 0 -> +1, 1 -> -1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Es/N0 in dB over ``min(soft_len, sign_bits_len)`` paired samples,\n"
    "    or NaN if that count is 0 or the residual power is exactly 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.snr import snr_data_aided_db\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> bits = (rng.random(2000) > 0.5).astype(np.uint8)\n"
    ">>> sign = np.where(bits, -1.0, 1.0).astype(np.complex64)\n"
    ">>> noise = (0.1 * (rng.standard_normal(2000)\n"
    "...          + 1j * rng.standard_normal(2000))).astype(np.complex64)\n"
    ">>> soft = (sign + noise).astype(np.complex64)\n"
    ">>> round(float(snr_data_aided_db(soft, bits)), 1)\n"
    "17.1\n" },
  { "snr_m2m4_db", (PyCFunction)(void *)_bind_snr_m2m4_db,
    METH_VARARGS | METH_KEYWORDS,
    "Non-data-aided moment-based (M2M4) Es/N0 (dB) for a constant-modulus "
    "signal in AWGN.\n"
    "\n"
    "M2M4 estimator (Pauluzzi & Beaulieu 2000) for a constant-modulus signal\n"
    "(BPSK/QPSK/M-PSK) in circular complex AWGN: no known symbols required.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Complex baseband samples (post-carrier-lock; residual phase does\n"
    "    not bias the moment-based estimate).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Es/N0 in dB, 0-linear for pure noise, +inf for a noiseless\n"
    "    constant-modulus signal, or NaN if x_len is 0 or the block has zero\n"
    "    power.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.snr import snr_m2m4_db\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> bits = (rng.random(2000) > 0.5).astype(np.uint8)\n"
    ">>> sign = np.where(bits, -1.0, 1.0).astype(np.complex64)\n"
    ">>> noise = (0.1 * (rng.standard_normal(2000)\n"
    "...          + 1j * rng.standard_normal(2000))).astype(np.complex64)\n"
    ">>> x = (sign + noise).astype(np.complex64)\n"
    ">>> round(float(snr_m2m4_db(x)), 1)\n"
    "17.1\n" },
  { "snr_data_aided_db_series",
    (PyCFunction)(void *)_bind_snr_data_aided_db_series,
    METH_VARARGS | METH_KEYWORDS,
    "Sliding-window data-aided Es/N0 (dB) vs index, for visualizing drift.\n"
    "\n"
    "Same estimator as dp_snr_data_aided_db(), applied to a ``[i - window/2,\n"
    "i + window/2]`` window centered (clamped at the edges) on each output\n"
    "index -- for visualizing SNR drift vs time/index rather than reading\n"
    "one block-average scalar.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "soft : npt.NDArray[np.complex64]\n"
    "    Despread complex symbols.\n"
    "sign_bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Known transmitted bits (0/1).\n"
    "window : int\n"
    "    Window width in samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float64]\n"
    "    Output.\n" },
  { "snr_m2m4_db_series", (PyCFunction)(void *)_bind_snr_m2m4_db_series,
    METH_VARARGS | METH_KEYWORDS,
    "Sliding-window blind (M2M4) Es/N0 (dB) vs index, for visualizing drift.\n"
    "\n"
    "Same estimator as dp_snr_m2m4_db(), applied to a ``[i - window/2, i +\n"
    "window/2]`` window centered (clamped at the edges) on each output\n"
    "index.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Complex baseband samples.\n"
    "window : int\n"
    "    Window width in samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float64]\n"
    "    Output.\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef snr_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "snr",
  .m_doc
  = "Signal-to-noise estimation: data-aided and moment-based (M2M4) SNR / "
    "Es-N0 estimators for a recovered symbol stream.\n"
    "\n"
    "Two stateless estimators over a block of complex baseband samples, "
    "shared\n"
    "by every receiver that needs one rather than each growing its own "
    "formula.\n"
    "Each has a sliding-window `_series` sibling for watching the estimate "
    "drift\n"
    "along a stream instead of reading one block average.\n"
    "\n"
    "- `snr_data_aided_db` knows the transmitted symbols: it strips the "
    "known\n"
    "  sign, then Es/N0 = (mean signal amplitude)^2 / (mean residual power).\n"
    "  It needs ground truth (or trusted decisions), and is unbiased,\n"
    "  scale-invariant and polarity-invariant.\n"
    "- `snr_m2m4_db` is blind: the second- and fourth-moment estimator of\n"
    "  Pauluzzi & Beaulieu (IEEE Trans. Commun. 48(10), 2000) for a\n"
    "  constant-modulus signal (BPSK, QPSK, M-PSK) in circular complex AWGN.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.snr import snr_m2m4_db\n"
    ">>> rng = np.random.default_rng(0)\n"
    ">>> sym = (2 * rng.integers(0, 2, 20000) - 1).astype(np.complex64)\n"
    ">>> sym += 0.1 * (rng.standard_normal(20000)\n"
    "...              + 1j * "
    "rng.standard_normal(20000)).astype(np.complex64)\n"
    ">>> bool(15 < snr_m2m4_db(sym) < 25)\n"
    "True\n"
    "\n"
    "On one block the two agree to a few tenths of a dB, and only the\n"
    "data-aided one needs the bits:\n"
    "\n"
    ">>> from doppler.snr import snr_data_aided_db\n"
    ">>> bits = (rng.random(5000) > 0.5).astype(np.uint8)\n"
    ">>> sign = np.where(bits, -1.0, 1.0).astype(np.complex64)\n"
    ">>> noise = (0.3 * (rng.standard_normal(5000)\n"
    "...          + 1j * rng.standard_normal(5000))).astype(np.complex64)\n"
    ">>> soft = (sign + noise).astype(np.complex64)\n"
    ">>> round(float(snr_data_aided_db(soft, bits)), 1)\n"
    "7.6\n"
    ">>> round(float(snr_m2m4_db(soft)), 1)\n"
    "7.4\n",
  .m_size    = -1,
  .m_methods = snr_module_methods,
};

PyMODINIT_FUNC
PyInit_snr (void)
{
  import_array ();

  PyObject *m = PyModule_Create (&snr_moduledef);
  if (!m)
    return NULL;

  return m;
}
