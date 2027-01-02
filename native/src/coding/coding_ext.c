/*
 * coding_ext.c — Python extension module coding
 *
 * Objects: ConvEncoder, Viterbi, ReedSolomon, Bch, Interleaver, Hamming,
 * Deinterleaver GENERATED — do not hand-edit. Patches belong in the
 * _ext_<obj>.c fragments.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <numpy/arrayobject.h>
#include <string.h>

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

#include "coding_ext_bch_codec.c"
#include "coding_ext_conv_enc.c"
#include "coding_ext_deinterleaver.c"
#include "coding_ext_hamming.c"
#include "coding_ext_interleaver.c"
#include "coding_ext_rs_codec.c"
#include "coding_ext_viterbi.c"

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyModuleDef coding_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "coding",
  .m_doc
  = "The general channel codes — the families a standard configures, rather "
    "than\n"
    "any standard's picks. `ConvEncoder` and `Viterbi` are the two directions "
    "of a\n"
    "rate-1/n convolutional code and both take the generator polynomials;\n"
    "`ReedSolomon` is both directions of an RS code over `GF(2**J)` and takes "
    "the\n"
    "five numbers that define one; `Bch` is both directions of a code that\n"
    "corrects a single bit error, by default the one of CCSDS 231.0-B-4, and\n"
    "`Hamming` is a Hamming code from its number of parity bits. A\n"
    "caller names their own code rather than choosing from a menu.\n"
    "\n"
    "`ccsds_tm` holds CCSDS 131.0-B's configuration of these, the way any "
    "other\n"
    "caller would — and note that a standard adds things that are NOT "
    "properties\n"
    "of the code, such as the dual-basis symbol representation CCSDS "
    "transmits its\n"
    "Reed-Solomon symbols in. Matching the algebra is not the same as "
    "matching the\n"
    "wire.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.coding import ConvEncoder, ReedSolomon, Viterbi\n"
    ">>> bits = np.array([1, 0, 1, 1, 0, 0, 1, 0], dtype=np.uint8)\n"
    ">>> sym = ConvEncoder([0o171, 0o133], k=7).encode(bits)\n"
    ">>> sym.size == 2 * bits.size\n"
    "True\n"
    ">>> llr = np.where(sym, -8.0, 8.0).astype(np.float32)\n"
    ">>> bits_out = Viterbi([0o171, 0o133], k=7, depth=35).decode(llr)\n"
    ">>> bits_out.dtype\n"
    "dtype('uint8')\n"
    ">>> rs = ReedSolomon(nroots=32)             # RS(255,223), corrects 16\n"
    ">>> rs.n, rs.k, rs.e\n"
    "(255, 223, 16)\n"
    ">>> from doppler.coding import Bch\n"
    ">>> bch = Bch()                             # (63,56), corrects one bit\n"
    ">>> bch.n, bch.k, bch.length\n"
    "(63, 56, 64)\n",
  .m_size    = -1,
  .m_methods = NULL,
};

PyMODINIT_FUNC
PyInit_coding (void)
{
  import_array ();
  if (PyType_Ready (&ConvEncoderObjType) < 0)
    return NULL;
  if (PyType_Ready (&ViterbiObjType) < 0)
    return NULL;
  if (PyType_Ready (&ReedSolomonObjType) < 0)
    return NULL;
  if (PyType_Ready (&BchObjType) < 0)
    return NULL;
  if (PyType_Ready (&InterleaverObjType) < 0)
    return NULL;
  if (PyType_Ready (&HammingObjType) < 0)
    return NULL;
  if (PyType_Ready (&DeinterleaverObjType) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&coding_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&ConvEncoderObjType);
  if (PyModule_AddObject (m, "ConvEncoder", (PyObject *)&ConvEncoderObjType)
      < 0)
    {
      Py_DECREF (&ConvEncoderObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&ViterbiObjType);
  if (PyModule_AddObject (m, "Viterbi", (PyObject *)&ViterbiObjType) < 0)
    {
      Py_DECREF (&ViterbiObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&ReedSolomonObjType);
  if (PyModule_AddObject (m, "ReedSolomon", (PyObject *)&ReedSolomonObjType)
      < 0)
    {
      Py_DECREF (&ReedSolomonObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&BchObjType);
  if (PyModule_AddObject (m, "Bch", (PyObject *)&BchObjType) < 0)
    {
      Py_DECREF (&BchObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&InterleaverObjType);
  if (PyModule_AddObject (m, "Interleaver", (PyObject *)&InterleaverObjType)
      < 0)
    {
      Py_DECREF (&InterleaverObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&HammingObjType);
  if (PyModule_AddObject (m, "Hamming", (PyObject *)&HammingObjType) < 0)
    {
      Py_DECREF (&HammingObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&DeinterleaverObjType);
  if (PyModule_AddObject (m, "Deinterleaver",
                          (PyObject *)&DeinterleaverObjType)
      < 0)
    {
      Py_DECREF (&DeinterleaverObjType);
      Py_DECREF (m);
      return NULL;
    }
  return m;
}
