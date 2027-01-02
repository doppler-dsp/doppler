/*
 * wfm_ext.c — Python extension module wfm
 *
 * Objects: PN, _SynthEngine, Gold, Frame, FrameReader, FrameDesc,
 * Ccsds415Frame GENERATED — do not hand-edit. Patches belong in the
 * _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

#include "doppler/wfm/wfm_core.h"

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

#include "wfm_ext_pn.c"
/* extra_methods (gh-1190): defined in the hand-written _extra.c,
 * included after the types; declared here for the method tables. */
static PyObject *_SynthEngine_set_rrc (PyObject *, PyObject *);
static PyObject *_SynthEngine_set_bits (PyObject *, PyObject *);
static PyObject *_SynthEngine_set_dsss_chips (PyObject *, PyObject *);
static PyObject *_SynthEngine_set_dsss_cont (PyObject *, PyObject *,
                                             PyObject *);
static PyObject *_SynthEngine_set_dsss_window (PyObject *, PyObject *,
                                               PyObject *);
static PyObject *_SynthEngine_set_symbols (PyObject *, PyObject *);
#include "wfm_ext_ccsds415frame.c"
#include "wfm_ext_frame.c"
#include "wfm_ext_frame_reader.c"
#include "wfm_ext_framedesc.c"
#include "wfm_ext_gold.c"
#include "wfm_ext_wfm_synth.c"
#include "wfm_ext_wfm_synth_extra.c" /* hand-written — jm never modifies */

static PyObject *
_bind_bpsk_map (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "bits", NULL };
  PyObject    *bits_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &bits_obj))
    return NULL;
  PyArrayObject *bits_arr = (PyArrayObject *)jm_array_arg (
      bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "bits");
  if (!bits_arr)
    {
      return NULL;
    }
  const uint8_t *bits      = (const uint8_t *)PyArray_DATA (bits_arr);
  size_t         bits_len  = (size_t)PyArray_SIZE (bits_arr);
  size_t         _dim_need = (size_t)(bits_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (bits_arr);
      PyErr_Format (PyExc_OverflowError,
                    "bpsk_map: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_COMPLEX64, 0);
  if (!_out)
    {
      Py_DECREF (bits_arr);
      return NULL;
    }
  dp_bpsk_map (bits, bits_len,
               (float _Complex *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (bits_arr);
  return _out;
}

static PyObject *
_bind_qpsk_map (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "syms", NULL };
  PyObject    *syms_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &syms_obj))
    return NULL;
  PyArrayObject *syms_arr = (PyArrayObject *)jm_array_arg (
      syms_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "syms");
  if (!syms_arr)
    {
      return NULL;
    }
  const uint8_t *syms      = (const uint8_t *)PyArray_DATA (syms_arr);
  size_t         syms_len  = (size_t)PyArray_SIZE (syms_arr);
  size_t         _dim_need = (size_t)(syms_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (syms_arr);
      PyErr_Format (PyExc_OverflowError,
                    "qpsk_map: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_COMPLEX64, 0);
  if (!_out)
    {
      Py_DECREF (syms_arr);
      return NULL;
    }
  dp_qpsk_map (syms, syms_len,
               (float _Complex *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (syms_arr);
  return _out;
}

static PyObject *
_bind_wfm_awgn_amplitude (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]    = { "snr_db", "signal_power", NULL };
  float        snr_db       = 0.0f;
  float        signal_power = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ff", _kwlist, &snr_db,
                                    &signal_power))
    return NULL;
  return PyFloat_FromDouble (
      (double)dp_wfm_awgn_amplitude (snr_db, signal_power));
}

static PyObject *
_bind_wfm_ebno_to_snr_db (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]
      = { "ebno_db", "bits_per_symbol", "samples_per_symbol", NULL };
  float ebno_db            = 0.0f;
  int   bits_per_symbol    = 0;
  float samples_per_symbol = 0.0f;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "fif", _kwlist, &ebno_db,
                                    &bits_per_symbol, &samples_per_symbol))
    return NULL;
  return PyFloat_FromDouble ((double)dp_wfm_ebno_to_snr_db (
      ebno_db, bits_per_symbol, samples_per_symbol));
}

static PyObject *
_bind_mls_poly (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "n", NULL };
  long long    n_raw     = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "L", _kwlist, &n_raw))
    return NULL;
  if (n_raw < 0 || n_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n = (uint32_t)n_raw;
  return PyLong_FromUnsignedLongLong ((unsigned long long)dp_mls_poly (n));
}

static PyObject *
_bind_crc16 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "bits", NULL };
  PyObject    *bits_obj  = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &bits_obj))
    return NULL;
  PyArrayObject *bits_arr = (PyArrayObject *)jm_array_arg (
      bits_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "bits");
  if (!bits_arr)
    {
      return NULL;
    }
  const uint8_t *bits     = (const uint8_t *)PyArray_DATA (bits_arr);
  size_t         bits_len = (size_t)PyArray_SIZE (bits_arr);
  uint16_t       _r       = dp_crc16 (bits, bits_len);
  Py_DECREF (bits_arr);
  return PyLong_FromUnsignedLong ((unsigned long)_r);
}

static PyObject *
_bind_rrc_h (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "t", "beta", NULL };
  PyObject    *t_obj     = NULL;
  double       beta      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od", _kwlist, &t_obj, &beta))
    return NULL;
  PyArrayObject *t_arr = (PyArrayObject *)jm_array_arg (
      t_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "t");
  if (!t_arr)
    {
      return NULL;
    }
  const double *t         = (const double *)PyArray_DATA (t_arr);
  size_t        t_len     = (size_t)PyArray_SIZE (t_arr);
  size_t        _dim_need = (size_t)(t_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (t_arr);
      PyErr_Format (PyExc_OverflowError,
                    "rrc_h: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_DOUBLE, 0);
  if (!_out)
    {
      Py_DECREF (t_arr);
      return NULL;
    }
  dp_rrc_h (t, t_len, (double *)PyArray_DATA ((PyArrayObject *)_out), beta);
  Py_DECREF (t_arr);
  return _out;
}

static PyObject *
_bind_rc_h (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "t", "beta", NULL };
  PyObject    *t_obj     = NULL;
  double       beta      = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Od", _kwlist, &t_obj, &beta))
    return NULL;
  PyArrayObject *t_arr = (PyArrayObject *)jm_array_arg (
      t_obj, NPY_DOUBLE, NPY_ARRAY_C_CONTIGUOUS, "t");
  if (!t_arr)
    {
      return NULL;
    }
  const double *t         = (const double *)PyArray_DATA (t_arr);
  size_t        t_len     = (size_t)PyArray_SIZE (t_arr);
  size_t        _dim_need = (size_t)(t_len);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (t_arr);
      PyErr_Format (PyExc_OverflowError,
                    "rc_h: output of %zu elements is too large", _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_DOUBLE, 0);
  if (!_out)
    {
      Py_DECREF (t_arr);
      return NULL;
    }
  dp_rc_h (t, t_len, (double *)PyArray_DATA ((PyArrayObject *)_out), beta);
  Py_DECREF (t_arr);
  return _out;
}

static PyObject *
_bind_field_bits (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "spec", NULL };
  const char  *spec      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s", _kwlist, &spec))
    return NULL;
  size_t _dim_need = (size_t)(dp_wfm_field_bits (spec, NULL, 0, NULL));
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "field_bits: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_UINT8, 0);
  if (!_out)
    {
      return NULL;
    }
  const char *_why = NULL;
  size_t      _n   = (size_t)dp_field_bits (
      spec, (uint8_t *)PyArray_DATA ((PyArrayObject *)_out), &_why);
  if (_n == 0)
    {
      Py_DECREF (_out);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_RuntimeError,
                         "dp_field_bits failed (returned 0)");
      return NULL;
    }
  if ((size_t)(_n) > (size_t)(_dim))
    {
      Py_DECREF (_out);
      PyErr_Format (PyExc_RuntimeError,
                    "field_bits: wrote %zu elements into a buffer of %zu",
                    (size_t)(_n), (size_t)(_dim));
      return NULL;
    }
  PyArray_DIMS ((PyArrayObject *)_out)[0] = (npy_intp)_n;
  return _out;
}

static PyObject *
_bind_zadoff_chu (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "u", "n_zc", NULL };
  long long    u_raw     = 0LL;
  long long    n_zc_raw  = 0LL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "LL", _kwlist, &u_raw,
                                    &n_zc_raw))
    return NULL;
  if (u_raw < 0 || u_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "u: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)u_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t u = (uint32_t)u_raw;
  if (n_zc_raw < 0 || n_zc_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "n_zc: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)n_zc_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t n_zc      = (uint32_t)n_zc_raw;
  size_t   _dim_need = (size_t)(dp_wfm_zadoff_chu (u, n_zc, NULL, 0, NULL));
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "zadoff_chu: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_COMPLEX64, 0);
  if (!_out)
    {
      return NULL;
    }
  const char *_why = NULL;
  size_t      _n   = (size_t)dp_zadoff_chu (
      u, n_zc, (float _Complex *)PyArray_DATA ((PyArrayObject *)_out), &_why);
  if (_n == 0)
    {
      Py_DECREF (_out);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_RuntimeError,
                         "dp_zadoff_chu failed (returned 0)");
      return NULL;
    }
  if ((size_t)(_n) > (size_t)(_dim))
    {
      Py_DECREF (_out);
      PyErr_Format (PyExc_RuntimeError,
                    "zadoff_chu: wrote %zu elements into a buffer of %zu",
                    (size_t)(_n), (size_t)(_dim));
      return NULL;
    }
  PyArray_DIMS ((PyArrayObject *)_out)[0] = (npy_intp)_n;
  return _out;
}

static PyObject *
_bind_rrc_taps (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "beta", "sps", "span", NULL };
  double       beta      = 0.0;
  int          sps       = 0;
  int          span      = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dii", _kwlist, &beta, &sps,
                                    &span))
    return NULL;
  size_t _dim_need = (size_t)(2 * span * sps + 1);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "rrc_taps: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_FLOAT, 0);
  if (!_out)
    {
      return NULL;
    }
  dp_rrc_taps (beta, sps, span, (float *)PyArray_DATA ((PyArrayObject *)_out));
  return _out;
}

static PyObject *
_bind__sweep_ends (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]    = { "fs", "f_mid", "rate", "n", "center", NULL };
  double       fs           = 0.0;
  double       f_mid        = 0.0;
  double       rate         = 0.0;
  PyObject    *n_obj        = NULL;
  unsigned long long n_raw  = 0ULL;
  double             center = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "dddOd", _kwlist, &fs, &f_mid,
                                    &rate, &n_obj, &center))
    return NULL;
  if (n_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      n_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t n         = (size_t)n_raw;
  size_t _dim_need = (size_t)(2);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "_sweep_ends: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_DOUBLE, 0);
  if (!_out)
    {
      return NULL;
    }
  dp__sweep_ends (fs, f_mid, rate, n, center,
                  (double *)PyArray_DATA ((PyArrayObject *)_out));
  return _out;
}

static PyObject *
_bind_dsss_spread (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "syms", "code", "sf", NULL };
  PyObject    *syms_obj  = NULL;
  PyObject    *code_obj  = NULL;
  int          sf        = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOi", _kwlist, &syms_obj,
                                    &code_obj, &sf))
    return NULL;
  PyArrayObject *syms_arr = (PyArrayObject *)jm_array_arg (
      syms_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "syms");
  if (!syms_arr)
    {
      return NULL;
    }
  const float _Complex *syms = (const float _Complex *)PyArray_DATA (syms_arr);
  size_t                syms_len = (size_t)PyArray_SIZE (syms_arr);
  PyArrayObject        *code_arr = (PyArrayObject *)jm_array_arg (
      code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      Py_DECREF (syms_arr);
      return NULL;
    }
  const uint8_t *code      = (const uint8_t *)PyArray_DATA (code_arr);
  size_t         code_len  = (size_t)PyArray_SIZE (code_arr);
  size_t         _dim_need = (size_t)(syms_len * sf);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (syms_arr);
      Py_DECREF (code_arr);
      PyErr_Format (PyExc_OverflowError,
                    "dsss_spread: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_COMPLEX64, 0);
  if (!_out)
    {
      Py_DECREF (syms_arr);
      Py_DECREF (code_arr);
      return NULL;
    }
  dp_dsss_spread (syms, syms_len, code, code_len, sf,
                  (float _Complex *)PyArray_DATA ((PyArrayObject *)_out));
  Py_DECREF (syms_arr);
  Py_DECREF (code_arr);
  return _out;
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef wfm_module_methods[] = {
  { "bpsk_map", (PyCFunction)(void *)_bind_bpsk_map,
    METH_VARARGS | METH_KEYWORDS,
    "Map bits {0,1} to BPSK symbols {+1,-1} (cf32).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Array of uint8 values; only the LSB of each byte is used.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import bpsk_map\n"
    ">>> import numpy as np\n"
    ">>> bits = np.array([0, 1, 0, 1], dtype=np.uint8)\n"
    ">>> bpsk_map(bits).tolist()\n"
    "[(1+0j), (-1+0j), (1+0j), (-1+0j)]\n" },
  { "qpsk_map", (PyCFunction)(void *)_bind_qpsk_map,
    METH_VARARGS | METH_KEYWORDS,
    "Map QPSK symbol indices {0,1,2,3} to Gray-coded symbols (cf32).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "syms : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Array of uint8 symbol indices; values must be in {0,1,2,3}. Bits\n"
    "    above position 1 are ignored.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import qpsk_map\n"
    ">>> import numpy as np\n"
    ">>> idx = np.array([0, 1, 2, 3], dtype=np.uint8)\n"
    ">>> out = qpsk_map(idx)\n"
    ">>> [round(float(v.real), 4) for v in out]\n"
    "[0.7071, -0.7071, 0.7071, -0.7071]\n"
    ">>> [round(float(v.imag), 4) for v in out]\n"
    "[0.7071, 0.7071, -0.7071, -0.7071]\n" },
  { "wfm_awgn_amplitude", (PyCFunction)(void *)_bind_wfm_awgn_amplitude,
    METH_VARARGS | METH_KEYWORDS,
    "AWGN amplitude for a target SNR (dB, over fs) given signal power.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "snr_db : float\n"
    "    Target SNR in dB, referenced to the full sample rate.\n"
    "signal_power : float\n"
    "    RMS power of the signal (e.g. 1.0 for unit-power complex tones or\n"
    "    unit-energy BPSK/QPSK symbols).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    Per-component AWGN amplitude (sigma for one I or Q channel).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import wfm_awgn_amplitude\n"
    ">>> round(float(wfm_awgn_amplitude(10.0, 1.0)), 6)\n"
    "0.223607\n"
    ">>> round(float(wfm_awgn_amplitude(0.0, 1.0)), 6)\n"
    "0.707107\n" },
  { "wfm_ebno_to_snr_db", (PyCFunction)(void *)_bind_wfm_ebno_to_snr_db,
    METH_VARARGS | METH_KEYWORDS,
    "Convert Eb/No (dB) to SNR (dB over fs).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "ebno_db : float\n"
    "    Eb/No in dB (energy per bit over noise spectral density).\n"
    "bits_per_symbol : int\n"
    "    Bits carried per modulation symbol: 1 for BPSK, 2 for QPSK.\n"
    "samples_per_symbol : float\n"
    "    Oversampling ratio (sps), e.g. 8.0.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    SNR in dB measured over the full sample-rate bandwidth.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import wfm_ebno_to_snr_db\n"
    ">>> round(float(wfm_ebno_to_snr_db(10.0, 2, 8.0)), 4)\n"
    "3.9794\n"
    ">>> round(float(wfm_ebno_to_snr_db(10.0, 1, 8.0)), 4)\n"
    "0.9691\n" },
  { "mls_poly", (PyCFunction)(void *)_bind_mls_poly,
    METH_VARARGS | METH_KEYWORDS,
    "Maximal-length-sequence primitive polynomial for an LFSR of length n.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    LFSR length in stages (2..64).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Primitive-polynomial tap mask, or 0 if n is out of range.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import mls_poly\n"
    ">>> hex(mls_poly(7))\n"
    "'0x41'\n" },
  { "crc16", (PyCFunction)(void *)_bind_crc16, METH_VARARGS | METH_KEYWORDS,
    "CRC-16-CCITT (poly 0x1021, init 0xFFFF) over an unpacked 0/1 bit array, "
    "MSB-first — the DSSS burst frame trailer wfmgen appends and BurstDemod "
    "validates.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Array of 0/1 bit values (one per byte).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The 16-bit CRC.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import crc16\n"
    ">>> ascii_bits = np.unpackbits(np.frombuffer(b\"123456789\", np.uint8))\n"
    ">>> hex(crc16(ascii_bits))   # the standard CCITT check vector\n"
    "'0x29b1'\n" },
  { "rrc_h", (PyCFunction)(void *)_bind_rrc_h, METH_VARARGS | METH_KEYWORDS,
    "Analytic root-raised-cosine pulse at arbitrary (non-grid) times `t`, in "
    "symbol periods. The transmit half of a matched-filter pair. Use this, "
    "not a transcription of the formula, whenever a stimulus needs the pulse "
    "off the integer sample grid — a non-integer samples-per-symbol or a "
    "fractional timing offset has no grid to sample. `rrc_taps` remains the "
    "right call for filter taps.\n"
    "\n"
    "Evaluates the header-inline dp_wfm_rrc_h() at each `t[i]`: the\n"
    "unnormalized RRC impulse response (peak `1 - beta + 4*beta/pi` at t =\n"
    "0), with the t = 0 and t = +-1/(4*beta) singularities replaced by their\n"
    "closed-form limits. Use it when the pulse is needed off the integer\n"
    "sample grid; dp_rrc_taps() remains the call for filter taps. If beta is\n"
    "outside 0 to 1 (or NaN) the output is zeroed instead; no error is\n"
    "raised.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "t : npt.NDArray[np.float64]\n"
    "    Times in symbol periods, relative to the pulse center.\n"
    "beta : float\n"
    "    Roll-off factor, 0 to 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float64]\n"
    "    Output.\n" },
  { "rc_h", (PyCFunction)(void *)_bind_rc_h, METH_VARARGS | METH_KEYWORDS,
    "Analytic full raised-cosine pulse at arbitrary (non-grid) times `t`, in "
    "symbol periods. Already the Nyquist response a matched TX/RX pair "
    "produces, so this is what models the matched-filter OUTPUT directly — a "
    "timing-detector S-curve reference, or a receiver test with its front end "
    "collapsed away.\n"
    "\n"
    "Evaluates the header-inline dp_wfm_rc_h() at each `t[i]`: the full\n"
    "raised cosine, normalized to g(0) = 1 and zero at every nonzero integer\n"
    "t, i.e. the matched-filter output a TX/RX RRC pair delivers at timing\n"
    "offset t. The t = +-1/(2*beta) singularity uses its closed-form limit.\n"
    "If beta is outside 0 to 1 (or NaN) the output is zeroed instead; no\n"
    "error is raised.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "t : npt.NDArray[np.float64]\n"
    "    Times in symbol periods, relative to the pulse center.\n"
    "beta : float\n"
    "    Roll-off factor, 0 to 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float64]\n"
    "    Output.\n" },
  { "field_bits", (PyCFunction)(void *)_bind_field_bits,
    METH_VARARGS | METH_KEYWORDS,
    "A Field's bits from its text form: `0101`, `0x1ACFFC1D`, "
    "`pn:LEN:REG[:SEED[:POLY]][:galois|fibonacci]`, "
    "`gold:LEN:REG:TA:SA:TB:SB`, `dotted:LEN`, each optionally `*REPS`. The "
    "one door from text to the bits every frame object takes, over the one C "
    "parser (docs/design/frames.md, \"Bits as text\"). Text outside the "
    "grammar raises.\n"
    "\n"
    "The grammar is docs/design/frames.md, \"Bits as text\", read once by\n"
    "dp_wfm_field_parse and rendered once by dp_wfm_field_render, both\n"
    "inside dp_wfm_field_bits; this is that call with the output sized to\n"
    "fit. `0101` and `0x1ACFFC1D` are literals, `pn:LEN:REG[:SEED\n"
    "[:POLY]][:galois|fibonacci]`, `gold:LEN:REG:TA:SA:TB:SB` and\n"
    "`dotted:LEN` are generated, and any of them takes `*REPS`. Text outside\n"
    "the grammar is refused, never repaired: `pn::10`, `12abc` and `0102`\n"
    "all raise.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "spec : str\n"
    "    NUL-terminated Field text.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    the bits written, or 0 on refusal (the binding raises).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import field_bits\n"
    ">>> field_bits(\"0x1A\").tolist()          # hex, MSB first\n"
    "[0, 0, 0, 1, 1, 0, 1, 0]\n"
    ">>> field_bits(\"dotted:4*2\").tolist()    # a repeat is the same bits "
    "again\n"
    "[1, 0, 1, 0, 1, 0, 1, 0]\n"
    ">>> len(field_bits(\"pn:1023:10\"))        # an m-sequence, 10-bit "
    "register\n"
    "1023\n"
    ">>> field_bits(\"pn::10\")\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: LEN, the output length in bits, must be a number > 0\n" },
  { "zadoff_chu", (PyCFunction)(void *)_bind_zadoff_chu,
    METH_VARARGS | METH_KEYWORDS,
    "A Zadoff-Chu sequence: exp(-j pi u n (n + c) / n_zc) for n = 0 .. n_zc - "
    "1, c = 1 at an odd length and 0 at an even one. 3GPP defines odd lengths "
    "only, with c = 1 (the LTE primary sync signal's 63, TS 36.211 6.11.1.1); "
    "the even case is the general Zadoff-Chu definition. Unit magnitude, and "
    "zero periodic autocorrelation at every nonzero lag when u is coprime to "
    "n_zc. A root of 0, at least n_zc, or sharing a factor with it, and a "
    "length under 2 or over 2**20, raise ValueError with the reason. The LTE "
    "primary sync signal is the length-63 sequence with index 31 removed: "
    "np.delete(zadoff_chu(25, 63), 31).\n"
    "\n"
    "The wfm-namespace door to dp_wfm_zadoff_chu, with the output sized to\n"
    "fit. Two public names for one function, because jm binds a module\n"
    "function through a symbol of its own name and signature: this one is\n"
    "the binding's, and C callers use the kernel, which takes a capacity.\n"
    "The sequence is `exp(-j pi u n (n + c) / n_zc)`, `c = 1` at an odd\n"
    "length and 0 at an even one. 3GPP defines odd lengths only, with `c =\n"
    "1` (TS 36.211 6.11.1.1); the even case is the general Zadoff-Chu\n"
    "definition. Unit magnitude, and zero periodic autocorrelation at every\n"
    "nonzero lag when u is coprime to n_zc.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "u : int\n"
    "    the root, 1 to `n_zc - 1`, coprime to n_zc.\n"
    "n_zc : int\n"
    "    the length, 2 to 2**20.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    n_zc, or 0 on a refusal (the binding raises).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.wfm import zadoff_chu\n"
    ">>> zc = zadoff_chu(25, 63)                  # LTE PSS root 25\n"
    ">>> zc.dtype, len(zc)\n"
    "(dtype('complex64'), 63)\n"
    ">>> bool(np.allclose(np.abs(zc), 1))\n"
    "True\n"
    ">>> lag1 = np.vdot(zc, np.roll(zc, -1)) / 63  # periodic "
    "autocorrelation\n"
    ">>> bool(abs(lag1) < 1e-6)\n"
    "True\n"
    ">>> pss = np.delete(zc, 31)                  # the 62 subcarriers, DC "
    "dropped\n"
    ">>> len(pss)\n"
    "62\n"
    ">>> zadoff_chu(21, 63)\n"
    "Traceback (most recent call last):\n"
    "    ...\n"
    "ValueError: the root shares a factor with the length\n" },
  { "rrc_taps", (PyCFunction)(void *)_bind_rrc_taps,
    METH_VARARGS | METH_KEYWORDS,
    "Root-raised-cosine pulse-shaping taps (2*span*sps+1 unit-energy real "
    "float32 taps).\n"
    "\n"
    "The wfm-namespace alias of dp_wfm_rrc_taps(): fills out with\n"
    "`2*span*sps + 1` real taps, symmetric about the center tap and scaled\n"
    "so the sum of squares is 1 (cascading TX and RX gives a Nyquist raised\n"
    "cosine). If sps or span is below 1 the filter is refused and the\n"
    "`2*span*sps + 1` output slots are zeroed instead; no error is raised.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "beta : float\n"
    "    Roll-off factor, 0 to 1.\n"
    "sps : int\n"
    "    Samples per symbol (>= 1).\n"
    "span : int\n"
    "    One-sided filter span in symbols (>= 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float32]\n"
    "    Output.\n" },
  { "_sweep_ends", (PyCFunction)(void *)_bind__sweep_ends,
    METH_VARARGS | METH_KEYWORDS,
    "Start and end frequency of the chirp that sweeps about a center.\n"
    "\n"
    "A chirp from `f0` to `f_end` pinned over `n` samples has instantaneous\n"
    "frequency `f_mid + rate*u` Hz at sample `i`, `u = (i - center)/fs`\n"
    "seconds, so it multiplies a block by `exp(j*2*pi*(f_mid*u +\n"
    "rate*u**2/2))` up to one constant phase. This is the single copy of\n"
    "that arithmetic (dp_wfm_synth_sweep_ends()); `doppler.wfm.rotate` takes\n"
    "it from here. Private: bound as `doppler.wfm._sweep_ends`. Pure\n"
    "arithmetic: no state, nothing allocated.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fs : float\n"
    "    Sample rate, Hz (> 0).\n"
    "f_mid : float\n"
    "    Frequency at the center, Hz.\n"
    "rate : float\n"
    "    Sweep rate, Hz per second.\n"
    "n : int\n"
    "    Samples the sweep spans.\n"
    "center : float\n"
    "    Sample index of the sweep's center (need not be an integer).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.float64]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.wfm import _sweep_ends\n"
    ">>> f0, f_end = _sweep_ends(1.0, 0.0, 1e-4, 1001, 500.0)\n"
    ">>> round(float(f0), 6), round(float(f_end), 6)\n"
    "(-0.04995, 0.05015)\n" },
  { "dsss_spread", (PyCFunction)(void *)_bind_dsss_spread,
    METH_VARARGS | METH_KEYWORDS,
    "Direct-sequence spread syms by the ±1 chip code; yields len(syms)*sf "
    "chips.\n"
    "\n"
    "The wfm-namespace alias of dp_wfm_dsss_spread(): `out[i*sf + j] =\n"
    "syms[i] * (code[j] ? -1 : +1)`, so each symbol is repeated over sf\n"
    "chips with a per-chip sign flip. Only the first sf chips of code are\n"
    "used. If sf < 1 or code_len < sf the spread is refused and the output\n"
    "is zeroed instead (`syms_len * sf` slots, none when sf < 1); no error\n"
    "is raised.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "syms : npt.NDArray[np.complex64]\n"
    "    Complex data symbols.\n"
    "code : npt.NDArray[np.uint8] | bytes | bytearray | memoryview\n"
    "    Chip code, one chip per byte, 0 or 1.\n"
    "sf : int\n"
    "    Spreading factor, chips per symbol (>= 1).\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Output.\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef wfm_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "wfm",
  .m_doc = "Waveform generation: PN and CCSDS Gold code generators (PN, Gold) "
           "and a configurable modulated-symbol synthesizer, with BLUE/SigMF "
           "writers and readers re-exported.\n"
           "\n"
           "Examples\n"
           "--------\n"
           ">>> from doppler.wfm import Gold\n"
           ">>> Gold().generate(1023)[:15].tolist()   # CCSDS Code #365\n"
           "[0, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1]\n",
  .m_size    = -1,
  .m_methods = wfm_module_methods,
};

PyMODINIT_FUNC
PyInit_wfm (void)
{
  import_array ();
  if (PyType_Ready (&PNObjType) < 0)
    return NULL;
  if (PyType_Ready (&_SynthEngineType) < 0)
    return NULL;
  if (PyType_Ready (&GoldObjType) < 0)
    return NULL;
  if (PyType_Ready (&FrameObjType) < 0)
    return NULL;
  if (!FrameObj_check_type)
    {
      FrameObj_check_type = PyStructSequence_NewType (&FrameObj_check_desc);
      if (!FrameObj_check_type)
        return NULL;
    }
  if (PyType_Ready (&FrameReaderObjType) < 0)
    return NULL;
  if (!FrameReaderObj_fer_type)
    {
      /* RateInterval: defined by doppler.ber.ber, shared by this module */
      PyObject *_mod = PyImport_ImportModule ("doppler.ber.ber");
      PyObject *_typ
          = _mod ? PyObject_GetAttrString (_mod, "RateInterval") : NULL;
      Py_XDECREF (_mod);
      if (!_typ)
        return NULL;
      PyObject *_num = PyObject_GetAttrString (_typ, "n_fields");
      long      _n   = _num ? PyLong_AsLong (_num) : -1;
      Py_XDECREF (_num);
      PyErr_Clear ();
      if (_n != 7 || !PyType_Check (_typ)
          || !PyType_IsSubtype ((PyTypeObject *)_typ, &PyTuple_Type))
        {
          Py_DECREF (_typ);
          PyErr_SetString (PyExc_ImportError,
                           "doppler.ber.ber.RateInterval is not the record of"
                           " 7 field(s) this module was built for;"
                           " rebuild both");
          return NULL;
        }
      FrameReaderObj_fer_type = (PyTypeObject *)_typ;
    }
  if (PyType_Ready (&FrameDescObjType) < 0)
    return NULL;
  FrameDescObj_check_type
      = FrameObj_check_type; /* FrameCheck: one public name, one type */
  if (PyType_Ready (&Ccsds415FrameObjType) < 0)
    return NULL;
  Ccsds415FrameObj_check_type
      = FrameObj_check_type; /* FrameCheck: one public name, one type */
  PyObject *m = PyModule_Create (&wfm_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&PNObjType);
  if (PyModule_AddObject (m, "PN", (PyObject *)&PNObjType) < 0)
    {
      Py_DECREF (&PNObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&_SynthEngineType);
  if (PyModule_AddObject (m, "_SynthEngine", (PyObject *)&_SynthEngineType)
      < 0)
    {
      Py_DECREF (&_SynthEngineType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&GoldObjType);
  if (PyModule_AddObject (m, "Gold", (PyObject *)&GoldObjType) < 0)
    {
      Py_DECREF (&GoldObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&FrameObjType);
  if (PyModule_AddObject (m, "Frame", (PyObject *)&FrameObjType) < 0)
    {
      Py_DECREF (&FrameObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "FrameCheck", (PyObject *)FrameObj_check_type)
      < 0)
    {
      Py_DECREF (FrameObj_check_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&FrameReaderObjType);
  if (PyModule_AddObject (m, "FrameReader", (PyObject *)&FrameReaderObjType)
      < 0)
    {
      Py_DECREF (&FrameReaderObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "RateInterval",
                          (PyObject *)FrameReaderObj_fer_type)
      < 0)
    {
      Py_DECREF (FrameReaderObj_fer_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&FrameDescObjType);
  if (PyModule_AddObject (m, "FrameDesc", (PyObject *)&FrameDescObjType) < 0)
    {
      Py_DECREF (&FrameDescObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&Ccsds415FrameObjType);
  if (PyModule_AddObject (m, "Ccsds415Frame",
                          (PyObject *)&Ccsds415FrameObjType)
      < 0)
    {
      Py_DECREF (&Ccsds415FrameObjType);
      Py_DECREF (m);
      return NULL;
    }
  return m;
}
