/*
 * spectral_ext.c — Python extension module spectral
 *
 * Objects: FFT, FFT2D, PSD, Spectrogram
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/spectral/spectral_core.h"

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

/* extra_methods (gh-1190): defined in the hand-written _extra.c,
 * included after the types; declared here for the method tables. */
static PyObject *FFTObj_execute_ci16 (PyObject *, PyObject *);
static PyObject *FFTObj_execute_ci8 (PyObject *, PyObject *);
static PyObject *FFTObj_execute_many_cf32 (PyObject *, PyObject *, PyObject *);
static PyObject *FFTObj_execute_many_cf64 (PyObject *, PyObject *, PyObject *);
#include "spectral_ext_fft.c"
#include "spectral_ext_fft2d.c"
#include "spectral_ext_fft_extra.c" /* hand-written — jm never modifies */
#include "spectral_ext_psd.c"
#include "spectral_ext_spectrogram.c"

static PyObject *
_bind_kaiser_enbw (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "w", NULL };
  PyObject    *w_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &w_obj))
    return NULL;
  PyArrayObject *w_arr = (PyArrayObject *)jm_array_arg (
      w_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "w");
  if (!w_arr)
    {
      return NULL;
    }
  const float *w     = (const float *)PyArray_DATA (w_arr);
  size_t       w_len = (size_t)PyArray_SIZE (w_arr);
  float        _r    = dp_kaiser_enbw (w, w_len);
  Py_DECREF (w_arr);
  return PyFloat_FromDouble ((double)_r);
}

static PyObject *
_bind_kaiser_window (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "w", "beta", NULL };
  PyObject    *w_obj     = NULL;
  float        beta      = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Of", _kwlist, &w_obj, &beta))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (w_obj)
      || PyArray_TYPE ((PyArrayObject *)w_obj) != NPY_FLOAT
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)w_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)w_obj))
    {
      PyErr_SetString (PyExc_TypeError, "w must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *w_arr = (PyArrayObject *)jm_array_arg (
      w_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "w");
  if (!w_arr)
    {
      return NULL;
    }
  float *w     = (float *)PyArray_DATA (w_arr);
  size_t w_len = (size_t)PyArray_SIZE (w_arr);
  dp_kaiser_window (w, w_len, beta);
  Py_DECREF (w_arr);
  Py_RETURN_NONE;
}

static PyObject *
_bind_kaiser_beta_for_sidelobe (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "atten_db", NULL };
  double       atten_db  = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &atten_db))
    return NULL;
  return PyFloat_FromDouble (dp_kaiser_beta_for_sidelobe (atten_db));
}

static PyObject *
_bind_hann_window (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "w", NULL };
  PyObject    *w_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &w_obj))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (w_obj)
      || PyArray_TYPE ((PyArrayObject *)w_obj) != NPY_FLOAT
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)w_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)w_obj))
    {
      PyErr_SetString (PyExc_TypeError, "w must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *w_arr = (PyArrayObject *)jm_array_arg (
      w_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "w");
  if (!w_arr)
    {
      return NULL;
    }
  float *w     = (float *)PyArray_DATA (w_arr);
  size_t w_len = (size_t)PyArray_SIZE (w_arr);
  dp_hann_window (w, w_len);
  Py_DECREF (w_arr);
  Py_RETURN_NONE;
}

static PyObject *
_bind_blackman_harris_window (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "w", NULL };
  PyObject    *w_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &w_obj))
    return NULL;
  /* Require the exact dtype AND C-contiguity — either mismatch makes
   * the marshal write into a temp copy, not the caller's buffer. */
  if (!PyArray_Check (w_obj)
      || PyArray_TYPE ((PyArrayObject *)w_obj) != NPY_FLOAT
      || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)w_obj)
      || !PyArray_ISWRITEABLE ((PyArrayObject *)w_obj))
    {
      PyErr_SetString (PyExc_TypeError, "w must be a writable, C-contiguous"
                                        " ndarray of the output dtype");
      return NULL;
    }
  PyArrayObject *w_arr = (PyArrayObject *)jm_array_arg (
      w_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "w");
  if (!w_arr)
    {
      return NULL;
    }
  float *w     = (float *)PyArray_DATA (w_arr);
  size_t w_len = (size_t)PyArray_SIZE (w_arr);
  dp_blackman_harris_window (w, w_len);
  Py_DECREF (w_arr);
  Py_RETURN_NONE;
}

static PyObject *
_bind_magnitude_db_cf32 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "x", "lin_floor", "offset_db", NULL };
  PyObject    *x_obj     = NULL;
  float        lin_floor = 0.0f;
  float        offset_db = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Off", _kwlist, &x_obj,
                                    &lin_floor, &offset_db))
    return NULL;
  PyArrayObject *x_arr = (PyArrayObject *)jm_array_arg (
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
                    "magnitude_db_cf32: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_FLOAT, 0);
  if (!_out)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  dp_magnitude_db_cf32 (x, x_len,
                        (float *)PyArray_DATA ((PyArrayObject *)_out),
                        lin_floor, offset_db);
  Py_DECREF (x_arr);
  return _out;
}

static PyObject *
_bind_magnitude_db_cf64 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "x", "lin_floor", "offset_db", NULL };
  PyObject    *x_obj     = NULL;
  double       lin_floor = 0.0;
  float        offset_db = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Odf", _kwlist, &x_obj,
                                    &lin_floor, &offset_db))
    return NULL;
  PyArrayObject *x_arr = (PyArrayObject *)jm_array_arg (
      x_obj, NPY_COMPLEX128, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const double _Complex *x     = (const double _Complex *)PyArray_DATA (x_arr);
  size_t                 x_len = (size_t)PyArray_SIZE (x_arr);
  size_t                 _dim_need = (size_t)(x_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (x_arr);
      PyErr_Format (PyExc_OverflowError,
                    "magnitude_db_cf64: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_FLOAT, 0);
  if (!_out)
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  dp_magnitude_db_cf64 (x, x_len,
                        (float *)PyArray_DATA ((PyArrayObject *)_out),
                        lin_floor, offset_db);
  Py_DECREF (x_arr);
  return _out;
}

static PyObject *
_bind_find_peaks_f32 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char       *_kwlist[]   = { "db", "n_peaks", "min_db", NULL };
  PyObject          *db_obj      = NULL;
  PyObject          *n_peaks_obj = NULL;
  unsigned long long n_peaks_raw = 0ULL;
  float              min_db      = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOf", _kwlist, &db_obj,
                                    &n_peaks_obj, &min_db))
    return NULL;
  if (n_peaks_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_peaks_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_peaks_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_peaks_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_peaks_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_peaks: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t         n_peaks = (size_t)n_peaks_raw;
  PyArrayObject *db_arr  = (PyArrayObject *)jm_array_arg (
      db_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "db");
  if (!db_arr)
    {
      return NULL;
    }
  const float *db        = (const float *)PyArray_DATA (db_arr);
  size_t       db_len    = (size_t)PyArray_SIZE (db_arr);
  size_t       _max_need = (size_t)((size_t)n_peaks);
  if (_max_need > (size_t)(PY_SSIZE_T_MAX / sizeof (dp_peak_t)))
    {
      Py_DECREF (db_arr);
      PyErr_Format (PyExc_OverflowError,
                    "find_peaks_f32: output of %zu elements is too large",
                    _max_need);
      return NULL;
    }
  size_t     _max     = (size_t)_max_need;
  dp_peak_t *_results = (dp_peak_t *)PyMem_Malloc (_max * sizeof (dp_peak_t));
  if (!_results)
    {
      Py_DECREF (db_arr);
      return PyErr_NoMemory ();
    }
  size_t _n = dp_find_peaks_f32 (db, db_len, n_peaks, min_db, _results);
  Py_DECREF (db_arr);
  if ((size_t)(_n) > (size_t)(_max))
    {
      PyMem_Free (_results);
      PyErr_Format (PyExc_RuntimeError,
                    "find_peaks_f32: wrote %zu elements into a buffer of %zu",
                    (size_t)(_n), (size_t)(_max));
      return NULL;
    }
  PyObject *_lst = PyList_New ((Py_ssize_t)_n);
  if (!_lst)
    {
      PyMem_Free (_results);
      return NULL;
    }
  for (size_t _i = 0; _i < _n; _i++)
    {
      PyObject *_tup = Py_BuildValue (
          "(NN)", PyFloat_FromDouble ((double)_results[_i].freq_norm),
          PyFloat_FromDouble ((double)_results[_i].amplitude_db));
      if (!_tup)
        {
          PyMem_Free (_results);
          Py_DECREF (_lst);
          return NULL;
        }
      PyList_SET_ITEM (_lst, (Py_ssize_t)_i, _tup);
    }
  PyMem_Free (_results);
  return _lst;
}

static PyObject *
_bind_obw_from_power (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "pwr", "fs", "frac", NULL };
  PyObject    *pwr_obj   = NULL;
  double       fs        = 0.0;
  double       frac      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Odd", _kwlist, &pwr_obj, &fs,
                                    &frac))
    return NULL;
  PyArrayObject *pwr_arr = (PyArrayObject *)jm_array_arg (
      pwr_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "pwr");
  if (!pwr_arr)
    {
      return NULL;
    }
  const double *pwr     = (const double *)PyArray_DATA (pwr_arr);
  size_t        pwr_len = (size_t)PyArray_SIZE (pwr_arr);
  double        _r      = dp_obw_from_power (pwr, pwr_len, fs, frac);
  Py_DECREF (pwr_arr);
  return PyFloat_FromDouble (_r);
}

static PyObject *
_bind_noise_floor_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "db", NULL };
  PyObject    *db_obj    = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &db_obj))
    return NULL;
  PyArrayObject *db_arr = (PyArrayObject *)jm_array_arg (
      db_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "db");
  if (!db_arr)
    {
      return NULL;
    }
  const float *db     = (const float *)PyArray_DATA (db_arr);
  size_t       db_len = (size_t)PyArray_SIZE (db_arr);
  double       _r     = dp_noise_floor_db (db, db_len);
  Py_DECREF (db_arr);
  return PyFloat_FromDouble (_r);
}

static PyObject *
_bind_power_to_db_f32 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "lin", NULL };
  PyObject    *lin_obj   = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &lin_obj))
    return NULL;
  PyArrayObject *lin_arr = (PyArrayObject *)jm_array_arg (
      lin_obj, NPY_FLOAT, NPY_ARRAY_C_CONTIGUOUS, "lin");
  if (!lin_arr)
    {
      return NULL;
    }
  const float *lin       = (const float *)PyArray_DATA (lin_arr);
  size_t       lin_len   = (size_t)PyArray_SIZE (lin_arr);
  size_t       _dim_need = (size_t)(lin_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (lin_arr);
      PyErr_Format (PyExc_OverflowError,
                    "power_to_db_f32: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_FLOAT, 0);
  if (!_out)
    {
      Py_DECREF (lin_arr);
      return NULL;
    }
  dp_power_to_db_f32 (lin, lin_len,
                      (float *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (lin_arr);
  return _out;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef spectral_module_methods[] = {
  { "kaiser_enbw", (PyCFunction)(void *)_bind_kaiser_enbw,
    METH_VARARGS | METH_KEYWORDS,
    "Compute the equivalent noise bandwidth of a window in bins. ENBW = N\n"
    "* sum(w²) / (sum(w))² quantifies how many noise bins the window smears\n"
    "into the main lobe. A rectangular window has ENBW = 1.0; tapered\n"
    "windows are > 1.0. Works with any window type, not just Kaiser.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "w : npt.NDArray[np.float32]\n"
    "    Float32 window coefficients array; any length >= 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    ENBW in bins (dimensionless).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import kaiser_enbw, hann_window\n"
    ">>> import numpy as np\n"
    ">>> w = np.zeros(8, dtype=np.float32)\n"
    ">>> hann_window(w)\n"
    ">>> round(kaiser_enbw(w), 4)\n"
    "1.7143\n" },
  { "kaiser_window", (PyCFunction)(void *)_bind_kaiser_window,
    METH_VARARGS | METH_KEYWORDS,
    "Fill w with a Kaiser window of shape parameter beta. I0 is computed\n"
    "via the converging power-series expansion. Increasing beta raises\n"
    "sidelobe attenuation at the cost of a wider main lobe (beta=0 →\n"
    "rectangular, beta≈6 → ~60 dB sidelobe rejection). The output is\n"
    "normalised so that `w[0]` = `w[N-1]` = I0(0)/I0(beta).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "w : npt.NDArray[np.float32]\n"
    "    Output buffer modified in-place; must be length >= 1.\n"
    "beta : float\n"
    "    Window shape parameter (float, >= 0).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import kaiser_window\n"
    ">>> import numpy as np\n"
    ">>> w = np.zeros(8, dtype=np.float32)\n"
    ">>> kaiser_window(w, 6.0)\n"
    ">>> [round(v, 4) for v in w.tolist()]\n"
    "[0.0149, 0.1998, 0.5913, 0.9454, 0.9454, 0.5913, 0.1998, 0.0149]\n" },
  { "kaiser_beta_for_sidelobe",
    (PyCFunction)(void *)_bind_kaiser_beta_for_sidelobe,
    METH_VARARGS | METH_KEYWORDS,
    "Kaiser beta achieving a target *window* peak-sidelobe attenuation.\n"
    "\n"
    "Inverts the Kaiser window-design formula (Kaiser 1974) so the window's\n"
    "own peak sidelobe sits at -atten_db: A > 60 dB : beta = 0.12438 * (A +\n"
    "6.3) 13.26 < A <= 60 dB : beta = 0.76609*(A-13.26)^0.4 +\n"
    "0.09834*(A-13.26) A <= 13.26 dB : beta = 0.0 (rectangular, sidelobes ~\n"
    "-13.3 dB) Picking the smallest beta meeting a dynamic-range target\n"
    "keeps the main lobe (hence ENBW / resolution bandwidth) as narrow as\n"
    "the requirement allows — the basis of the measurement suite's\n"
    "auto-window selection.\n"
    "\n"
    "This differs from doppler.resample.kaiser_beta(), which uses the Kaiser\n"
    "*FIR-filter* formula (A there is a filter stopband ripple, not a window\n"
    "sidelobe — about 13 dB lower for the same beta).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "atten_db : float\n"
    "    Desired window peak-sidelobe attenuation in dB (positive).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Kaiser beta (>= 0.0).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import kaiser_beta_for_sidelobe\n"
    ">>> round(kaiser_beta_for_sidelobe(90.0), 4)\n"
    "11.9778\n"
    ">>> kaiser_beta_for_sidelobe(10.0)\n"
    "0.0\n" },
  { "hann_window", (PyCFunction)(void *)_bind_hann_window,
    METH_VARARGS | METH_KEYWORDS,
    "Fill w with a Hann (raised-cosine) window. Computes w(k) = 0.5*(1 -\n"
    "cos(2π k/(N-1))) for k = 0..N-1. The window tapers smoothly to zero at\n"
    "both endpoints, providing ~31 dB first-sidelobe rejection. Takes no\n"
    "shape parameter; use Kaiser for adjustable roll-off. This is the\n"
    "symmetric form, which filter design wants; PSD and the objects built on\n"
    "it apply the periodic form (the window of N + 1 points, the last\n"
    "dropped), see dp_psd_kernel_init().\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "w : npt.NDArray[np.float32]\n"
    "    Output buffer modified in-place; must be length >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import hann_window\n"
    ">>> import numpy as np\n"
    ">>> w = np.zeros(8, dtype=np.float32)\n"
    ">>> hann_window(w)\n"
    ">>> [round(v, 4) for v in w.tolist()]\n"
    "[0.0, 0.1883, 0.6113, 0.9505, 0.9505, 0.6113, 0.1883, 0.0]\n" },
  { "blackman_harris_window",
    (PyCFunction)(void *)_bind_blackman_harris_window,
    METH_VARARGS | METH_KEYWORDS,
    "Fill w with a 4-term Blackman-Harris window. Computes the minimum\n"
    "4-term Blackman-Harris window: w(k) = 0.35875 - 0.48829*cos(2πk/(N-1))\n"
    "+ 0.14128*cos(4πk/(N-1)) - 0.01168*cos(6πk/(N-1)) for k = 0..N-1.\n"
    "Provides approximately 92 dB first-sidelobe rejection, far deeper than\n"
    "Hann (~31 dB) or Kaiser at β=8 (~80 dB). Use for quantization and\n"
    "decimation spectra where you need to see low-level artefacts below the\n"
    "noise floor.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "w : npt.NDArray[np.float32]\n"
    "    Output buffer modified in-place; must be length >= 1.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import blackman_harris_window\n"
    ">>> import numpy as np\n"
    ">>> w = np.zeros(8, dtype=np.float32)\n"
    ">>> blackman_harris_window(w)\n"
    ">>> [round(v, 4) for v in w.tolist()]\n"
    "[0.0001, 0.0334, 0.3328, 0.8894, 0.8894, 0.3328, 0.0334, 0.0001]\n" },
  { "magnitude_db_cf32", (PyCFunction)(void *)_bind_magnitude_db_cf32,
    METH_VARARGS | METH_KEYWORDS,
    "Convert a CF32 complex spectrum to F32 dB magnitudes. Computes\n"
    "out(k) = 20*log10(max(|x(k)|, lin_floor)) + offset_db for each bin. The\n"
    "lin_floor guard prevents log10(0); a value of 1e-12 corresponds to a\n"
    "-240 dB noise floor. offset_db shifts the entire output for calibration\n"
    "(e.g., normalise to 0 dBFS).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    CF32 complex spectrum array, length x_len.\n"
    "lin_floor : float\n"
    "    Linear amplitude floor (must be > 0, e.g. 1e-12).\n"
    "offset_db : float\n"
    "    Calibration offset added to every output bin.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import magnitude_db_cf32\n"
    ">>> import numpy as np\n"
    ">>> x = np.array([1+0j, 0.1+0j, 0+0j], dtype=np.complex64)\n"
    ">>> magnitude_db_cf32(x, 1e-12, 0.0).tolist()\n"
    "[0.0, -20.0, -240.0]\n" },
  { "magnitude_db_cf64", (PyCFunction)(void *)_bind_magnitude_db_cf64,
    METH_VARARGS | METH_KEYWORDS,
    "Convert a CF64 complex spectrum to F32 dB magnitudes.\n"
    "Double-precision variant of dp_magnitude_db_cf32(). Accepts a CF64\n"
    "input array and a double lin_floor; output is still F32 because\n"
    "downstream display code typically works in single precision. The\n"
    "formula and offset_db semantics are identical.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex128]\n"
    "    CF64 complex spectrum array, length x_len.\n"
    "lin_floor : float\n"
    "    Linear amplitude floor (double, must be > 0).\n"
    "offset_db : float\n"
    "    Calibration offset added to every output bin.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import magnitude_db_cf64\n"
    ">>> import numpy as np\n"
    ">>> x = np.array([1+0j, 10+0j], dtype=np.complex128)\n"
    ">>> magnitude_db_cf64(x, 1e-12, 0.0).tolist()\n"
    "[0.0, 20.0]\n" },
  { "find_peaks_f32", (PyCFunction)(void *)_bind_find_peaks_f32,
    METH_VARARGS | METH_KEYWORDS,
    "Find up to n_peaks local maxima in a DC-centred F32 dB spectrum.\n"
    "Three-step algorithm: (1) local-max scan — `db[k]` > `db[k-1]` &&\n"
    "`db[k]` >= `db[k+1]` with `db[k]` > min_db; (2) parabolic interpolation\n"
    "on each local maximum to produce sub-bin freq_norm accuracy; (3) sort\n"
    "descending and return the top n_peaks. freq_norm is DC-centred: bin i\n"
    "maps to freq_norm = (i - N/2) / N so DC (bin N/2) → 0.0 and the first\n"
    "negative frequency bin → −0.5. The spectrum must have at least 3 bins.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "db : npt.NDArray[np.float32]\n"
    "    F32 dB spectrum, DC-centred, length >= 3.\n"
    "n_peaks : int\n"
    "    Maximum number of peaks to return.\n"
    "min_db : float\n"
    "    Amplitude gate; local maxima below this are discarded.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Any\n"
    "    Number of dp_peak_t entries written to result.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.spectral import find_peaks_f32\n"
    ">>> import numpy as np\n"
    ">>> db = np.full(32, -60.0, dtype=np.float32)\n"
    ">>> db[7] = -15.0; db[8] = -10.0; db[9] = -15.0\n"
    ">>> peaks = find_peaks_f32(db, 2, -30.0)\n"
    ">>> peaks\n"
    "[(-0.25, -10.0)]\n" },
  { "obw_from_power", (PyCFunction)(void *)_bind_obw_from_power,
    METH_VARARGS | METH_KEYWORDS,
    "Occupied bandwidth: the width of the central interval holding frac\n"
    "of the total power, with (1 - frac)/2 excluded at each end.\n"
    "\n"
    "A cumulative walk over a DC-centred linear-power spectrum; the span is\n"
    "whole bins, inclusive, times fs / pwr_len. Any constant per-bin scale\n"
    "cancels, so the power need not be referenced.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "pwr : npt.NDArray[np.float64]\n"
    "    Linear power, DC-centred, non-negative.\n"
    "fs : float\n"
    "    Sample rate, Hz.\n"
    "frac : float\n"
    "    Power fraction in the OPEN interval (0, 1), e.g. 0.99. 1 is\n"
    "    excluded: all of the power in floating point is every bin rounding\n"
    "    residue reached, which has no stable answer.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Occupied bandwidth in Hz; 0 for no bins or no power; NaN when frac\n"
    "    is outside (0, 1), whatever the data.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.spectral import obw_from_power\n"
    ">>> pwr = np.zeros(64)\n"
    ">>> pwr[32] = 1.0                    # one bin holds all the power\n"
    ">>> obw_from_power(pwr, 64.0, 0.99)  # one bin wide, fs / 64\n"
    "1.0\n"
    ">>> obw_from_power(pwr, 64.0, 1.0)   # outside (0, 1)\n"
    "nan\n" },
  { "noise_floor_db", (PyCFunction)(void *)_bind_noise_floor_db,
    METH_VARARGS | METH_KEYWORDS,
    "Robust noise-floor estimate: the median of a dB spectrum.\n"
    "\n"
    "Tones and spurs occupy few bins and sit well above the median, so the\n"
    "median tracks the noise pedestal rather than the signal. The median is\n"
    "taken on a sorted heap copy; db is not modified. For an even length it\n"
    "is the mean of the two middle values.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "db : npt.NDArray[np.float32]\n"
    "    Spectrum in dB (any reference: dBFS, dBc, ...).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Median of db, in the same dB units; 0.0 when db_len is 0 or the\n"
    "    scratch copy cannot be allocated.\n" },
  { "power_to_db_f32", (PyCFunction)(void *)_bind_power_to_db_f32,
    METH_VARARGS | METH_KEYWORDS,
    "Linear power to dB: 10·log10, with PSD's floor, fast.\n"
    "\n"
    "Each value of out is 10·log10 of the matching value of lin when that is\n"
    "at or above 1e-20, and exactly -200 below it: 0, a subnormal and a\n"
    "negative value all read -200. That is PSD's floor, the one definition,\n"
    "so there is no floor argument. A power of two converts exactly, to the\n"
    "correctly rounded value (1.0 reads exactly 0 dB), and every other value\n"
    "lies within 0.01 dB of double-precision 10·log10. The bound is MEASURED\n"
    "over every positive finite float32\n"
    "(native/validation/power_to_db_sweep.c, in `make test-sweep`); the\n"
    "achieved worst, 3.25e-4 dB, is in the measurement record\n"
    "(docs/design/spectrogram-measurements.md, \"The fast dB conversion\").\n"
    "\n"
    "It is the library's dB conversion for power: every dB reading PSD takes\n"
    "goes through it, so a PSD or Spectrogram dB value is this function of\n"
    "the matching linear value, bit for bit, and a display that converts\n"
    "only the power bins it draws gets exactly the dB rows. Branchless, so\n"
    "it vectorizes. NaN and Inf in give an unspecified value (PSD produces\n"
    "neither from finite input). lin_len 0 writes nothing.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "lin : npt.NDArray[np.float32]\n"
    "    Linear power (a power ratio), float32.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.spectral import power_to_db_f32\n"
    ">>> x = np.array([1.0, 2.0, 0.5, 0.0, 1e-30], dtype=np.float32)\n"
    ">>> power_to_db_f32(x).tolist()     # 2^k exactly; the floor below "
    "1e-20\n"
    "[0.0, 3.0102999210357666, -3.0102999210357666, -200.0, -200.0]\n"
    ">>> d = power_to_db_f32(np.array([100.0], dtype=np.float32))[0]\n"
    ">>> bool(abs(d - 20.0) < 0.01)     # off a power of two: within 0.01 dB\n"
    "True\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef spectral_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "spectral",
  .m_doc
  = "Spectral transforms: reusable FFT and FFT2D engines (fixed length, "
    "pocketfft plans cached at construction) and PSD power-spectrum "
    "estimators. The correlators are doppler.correlation's Correlator.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.spectral import FFT\n"
    ">>> f = FFT(n=1024)\n"
    ">>> X = f.execute_cf32(np.ones(1024, np.complex64))\n"
    ">>> bool(abs(X[0].real - 1024) < 1)\n"
    "True\n"
    "\n"
    "The inverse is the same engine with `sign=+1`, and is unnormalised:\n"
    "\n"
    ">>> x = np.exp(2j * np.pi * 0.1 * np.arange(1024)).astype(np.complex64)\n"
    ">>> back = FFT(n=1024, sign=+1).execute_cf32(f.execute_cf32(x)) / 1024\n"
    ">>> bool(np.allclose(back, x, atol=1e-4))\n"
    "True\n"
    "\n"
    "The helpers are the building blocks of a display: a window, the "
    "transform,\n"
    "dB, and the peaks:\n"
    "\n"
    ">>> from doppler.spectral import hann_window, magnitude_db_cf32, "
    "find_peaks_f32\n"
    ">>> w = np.empty(1024, np.float32)\n"
    ">>> hann_window(w)\n"
    ">>> tone = np.exp(2j * np.pi * 100 / 1024 * "
    "np.arange(1024)).astype(np.complex64)\n"
    ">>> db = magnitude_db_cf32(f.execute_cf32(tone * w), lin_floor=1e-12, "
    "offset_db=0.0)\n"
    ">>> int(np.argmax(db))   # bin 100, where the tone is\n"
    "100\n"
    "\n"
    "`PSD_WINDOW` and `SPECTROGRAM_MODE` name each C enum value the "
    "`window=`\n"
    "and `mode=` arguments take:\n"
    "\n"
    ">>> from doppler.spectral import PSD_WINDOW, SPECTROGRAM_MODE\n"
    ">>> sorted(PSD_WINDOW.values())\n"
    "['blackman-harris', 'hann', 'kaiser', 'rect']\n"
    ">>> SPECTROGRAM_MODE\n"
    "{0: 'power', 1: 'db'}\n",
  .m_size    = -1,
  .m_methods = spectral_module_methods,
};

PyMODINIT_FUNC
PyInit_spectral (void)
{
  import_array ();
  if (PyType_Ready (&FFTObjType) < 0)
    return NULL;
  if (PyType_Ready (&FFT2DObjType) < 0)
    return NULL;
  if (PyType_Ready (&PSDObjType) < 0)
    return NULL;
  if (PyType_Ready (&SpectrogramObjType) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&spectral_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&FFTObjType);
  if (PyModule_AddObject (m, "FFT", (PyObject *)&FFTObjType) < 0)
    {
      Py_DECREF (&FFTObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&FFT2DObjType);
  if (PyModule_AddObject (m, "FFT2D", (PyObject *)&FFT2DObjType) < 0)
    {
      Py_DECREF (&FFT2DObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&PSDObjType);
  if (PyModule_AddObject (m, "PSD", (PyObject *)&PSDObjType) < 0)
    {
      Py_DECREF (&PSDObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&SpectrogramObjType);
  if (PyModule_AddObject (m, "Spectrogram", (PyObject *)&SpectrogramObjType)
      < 0)
    {
      Py_DECREF (&SpectrogramObjType);
      Py_DECREF (m);
      return NULL;
    }
  { /* gh-2344: [[enum]] psd_window -> PSD_WINDOW */
    PyObject *_e = PyDict_New ();
    for (Py_ssize_t _i = 0; _e && _i < 4; _i++)
      {
        PyObject *_k
            = PyLong_FromLong (_enumval_11_Spectrogram_psd_window[_i]);
        PyObject *_v
            = PyUnicode_FromString (_enum_11_Spectrogram_psd_window[_i]);
        if (!_k || !_v || PyDict_SetItem (_e, _k, _v) < 0)
          Py_CLEAR (_e);
        Py_XDECREF (_k);
        Py_XDECREF (_v);
      }
    if (!_e || PyModule_AddObject (m, "PSD_WINDOW", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] spectrogram_mode -> SPECTROGRAM_MODE */
    PyObject *_e = PyDict_New ();
    for (Py_ssize_t _i = 0; _e && _i < 2; _i++)
      {
        PyObject *_k
            = PyLong_FromLong (_enumval_11_Spectrogram_spectrogram_mode[_i]);
        PyObject *_v
            = PyUnicode_FromString (_enum_11_Spectrogram_spectrogram_mode[_i]);
        if (!_k || !_v || PyDict_SetItem (_e, _k, _v) < 0)
          Py_CLEAR (_e);
        Py_XDECREF (_k);
        Py_XDECREF (_v);
      }
    if (!_e || PyModule_AddObject (m, "SPECTROGRAM_MODE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  /* gh-1117: adopt dp_interrupt_guard's process-global state from its owner.
   */
  {
    void     *dp_interrupt_guard_state_ptr (void);
    void      dp_interrupt_guard_state_adopt (void *shared);
    PyObject *_own = PyImport_ImportModule ("doppler.interrupt.interrupt");
    if (!_own)
      {
        Py_DECREF (m);
        return NULL;
      }
    PyObject *_pg = PyObject_GetAttrString (_own, "_jm_pg_dp_interrupt_guard");
    Py_DECREF (_own);
    if (!_pg)
      {
        Py_DECREF (m);
        return NULL;
      }
    void *_p = PyCapsule_GetPointer (
        _pg, "doppler.dp_interrupt_guard._jm_procglobal");
    Py_DECREF (_pg);
    if (!_p)
      {
        Py_DECREF (m);
        return NULL;
      }
    dp_interrupt_guard_state_adopt (_p);
  }

  return m;
}
