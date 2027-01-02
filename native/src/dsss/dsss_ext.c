/*
 * dsss_ext.c — Python extension module dsss
 *
 * Objects: Despreader, BurstDespreader, BurstDemod, DsssReceiver,
 * AsyncDsssReceiver, AsyncDsssPool, DsssBurstReceiver, Ccsds415Receiver,
 * Ccsds415Pool GENERATED — do not hand-edit. Patches belong in the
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

#include "dsss_ext_async_dsss_pool.c"
#include "dsss_ext_async_dsss_receiver.c"
#include "dsss_ext_burst_demod.c"
#include "dsss_ext_burst_despreader.c"
#include "dsss_ext_ccsds415pool.c"
#include "dsss_ext_ccsds415receiver.c"
#include "dsss_ext_despreader.c"
#include "dsss_ext_dsss_burst_receiver.c"
#include "dsss_ext_dsss_receiver.c"

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyModuleDef dsss_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name    = "dsss",
  .m_doc     = "Direct-sequence spread-spectrum: despreading (Despreader, "
               "BurstDespreader) and end-to-end receivers (DsssReceiver, "
               "AsyncDsssReceiver, DsssBurstReceiver). The receivers compose the "
               "acquisition engines of doppler.acquire.\n"
               "\n"
               "Examples\n"
               "--------\n"
               ">>> import numpy as np\n"
               ">>> from doppler.dsss import Despreader\n"
               ">>> rng = np.random.default_rng(0)\n"
               ">>> code = rng.integers(0, 2, 31).astype(np.uint8)\n"
               ">>> csign = np.where(code & 1, -1.0, 1.0)\n"
               ">>> tx = np.repeat(np.tile(csign, 20), 2).astype(np.complex64)\n"
               ">>> bool(Despreader(code, sps=2).steps(tx).size >= 19)\n"
               "True\n",
  .m_size    = -1,
  .m_methods = NULL,
};

PyMODINIT_FUNC
PyInit_dsss (void)
{
  import_array ();
  if (PyType_Ready (&DespreaderObjType) < 0)
    return NULL;
  if (PyType_Ready (&BurstDespreaderObjType) < 0)
    return NULL;
  if (PyType_Ready (&BurstDemodObjType) < 0)
    return NULL;
  if (PyType_Ready (&DsssReceiverObjType) < 0)
    return NULL;
  if (PyType_Ready (&AsyncDsssReceiverObjType) < 0)
    return NULL;
  if (!AsyncDsssReceiverObj_fer_type)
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
      AsyncDsssReceiverObj_fer_type = (PyTypeObject *)_typ;
    }
  if (!AsyncDsssReceiverObj_status_type)
    {
      AsyncDsssReceiverObj_status_type
          = PyStructSequence_NewType (&AsyncDsssReceiverObj_status_desc);
      if (!AsyncDsssReceiverObj_status_type)
        return NULL;
    }
  if (PyType_Ready (&AsyncDsssPoolObjType) < 0)
    return NULL;
  if (!AsyncDsssPoolObj_status_type)
    {
      AsyncDsssPoolObj_status_type
          = PyStructSequence_NewType (&AsyncDsssPoolObj_status_desc);
      if (!AsyncDsssPoolObj_status_type)
        return NULL;
    }
  AsyncDsssPoolObj_fer_type
      = AsyncDsssReceiverObj_fer_type; /* RateInterval: one public name, one
                                          type */
  if (PyType_Ready (&DsssBurstReceiverObjType) < 0)
    return NULL;
  if (PyType_Ready (&Ccsds415ReceiverObjType) < 0)
    return NULL;
  Ccsds415ReceiverObj_fer_type
      = AsyncDsssReceiverObj_fer_type; /* RateInterval: one public name, one
                                          type */
  Ccsds415ReceiverObj_status_type
      = AsyncDsssReceiverObj_status_type; /* ReceiverStatus: one public name,
                                             one type */
  if (PyType_Ready (&Ccsds415PoolObjType) < 0)
    return NULL;
  Ccsds415PoolObj_status_type
      = AsyncDsssPoolObj_status_type; /* PoolReceiverStatus: one public name,
                                         one type */
  Ccsds415PoolObj_fer_type
      = AsyncDsssReceiverObj_fer_type; /* RateInterval: one public name, one
                                          type */
  PyObject *m = PyModule_Create (&dsss_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&DespreaderObjType);
  if (PyModule_AddObject (m, "Despreader", (PyObject *)&DespreaderObjType) < 0)
    {
      Py_DECREF (&DespreaderObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&BurstDespreaderObjType);
  if (PyModule_AddObject (m, "BurstDespreader",
                          (PyObject *)&BurstDespreaderObjType)
      < 0)
    {
      Py_DECREF (&BurstDespreaderObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&BurstDemodObjType);
  if (PyModule_AddObject (m, "BurstDemod", (PyObject *)&BurstDemodObjType) < 0)
    {
      Py_DECREF (&BurstDemodObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&DsssReceiverObjType);
  if (PyModule_AddObject (m, "DsssReceiver", (PyObject *)&DsssReceiverObjType)
      < 0)
    {
      Py_DECREF (&DsssReceiverObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&AsyncDsssReceiverObjType);
  if (PyModule_AddObject (m, "AsyncDsssReceiver",
                          (PyObject *)&AsyncDsssReceiverObjType)
      < 0)
    {
      Py_DECREF (&AsyncDsssReceiverObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "RateInterval",
                          (PyObject *)AsyncDsssReceiverObj_fer_type)
      < 0)
    {
      Py_DECREF (AsyncDsssReceiverObj_fer_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "ReceiverStatus",
                          (PyObject *)AsyncDsssReceiverObj_status_type)
      < 0)
    {
      Py_DECREF (AsyncDsssReceiverObj_status_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&AsyncDsssPoolObjType);
  if (PyModule_AddObject (m, "AsyncDsssPool",
                          (PyObject *)&AsyncDsssPoolObjType)
      < 0)
    {
      Py_DECREF (&AsyncDsssPoolObjType);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "PoolReceiverStatus",
                          (PyObject *)AsyncDsssPoolObj_status_type)
      < 0)
    {
      Py_DECREF (AsyncDsssPoolObj_status_type);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&DsssBurstReceiverObjType);
  if (PyModule_AddObject (m, "DsssBurstReceiver",
                          (PyObject *)&DsssBurstReceiverObjType)
      < 0)
    {
      Py_DECREF (&DsssBurstReceiverObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&Ccsds415ReceiverObjType);
  if (PyModule_AddObject (m, "Ccsds415Receiver",
                          (PyObject *)&Ccsds415ReceiverObjType)
      < 0)
    {
      Py_DECREF (&Ccsds415ReceiverObjType);
      Py_DECREF (m);
      return NULL;
    }
  Py_INCREF (&Ccsds415PoolObjType);
  if (PyModule_AddObject (m, "Ccsds415Pool", (PyObject *)&Ccsds415PoolObjType)
      < 0)
    {
      Py_DECREF (&Ccsds415PoolObjType);
      Py_DECREF (m);
      return NULL;
    }
  { /* gh-2344: [[enum]] async_dsss_rx_state -> ASYNC_DSSS_RX_STATE */
    PyObject *_e = PyDict_New ();
    for (Py_ssize_t _i = 0; _e && _i < 5; _i++)
      {
        PyObject *_k = PyLong_FromLong (
            _enumval_17_AsyncDsssReceiver_async_dsss_rx_state[_i]);
        PyObject *_v = PyUnicode_FromString (
            _enum_17_AsyncDsssReceiver_async_dsss_rx_state[_i]);
        if (!_k || !_v || PyDict_SetItem (_e, _k, _v) < 0)
          Py_CLEAR (_e);
        Py_XDECREF (_k);
        Py_XDECREF (_v);
      }
    if (!_e || PyModule_AddObject (m, "ASYNC_DSSS_RX_STATE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }

  return m;
}
