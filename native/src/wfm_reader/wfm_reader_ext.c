/*
 * wfm_reader_ext.c — Python extension module wfm_reader
 *
 * Objects: Reader
 * GENERATED — do not hand-edit. Patches belong in the _ext_<obj>.c fragments.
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

#include "wfm_reader_ext_wfm_reader.c"

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyModuleDef wfm_reader_moduledef = {
  PyModuleDef_HEAD_INIT, .m_name = "wfm_reader", .m_doc = "WfmReader module.",
  .m_size = -1,          .m_methods = NULL,
};

PyMODINIT_FUNC
PyInit_wfm_reader (void)
{
  import_array ();
  if (PyType_Ready (&ReaderObjType) < 0)
    return NULL;
  if (PyType_Ready (&ReaderStreamIterType) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&wfm_reader_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&ReaderObjType);
  if (PyModule_AddObject (m, "Reader", (PyObject *)&ReaderObjType) < 0)
    {
      Py_DECREF (&ReaderObjType);
      Py_DECREF (m);
      return NULL;
    }
  { /* gh-2344: [[enum]] follow_end -> FOLLOW_END */
    PyObject *_e = PyTuple_New (6);
    for (Py_ssize_t _i = 0; _e && _i < 6; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_follow_end[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "FOLLOW_END", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] ftype -> FTYPE */
    PyObject *_e = PyTuple_New (4);
    for (Py_ssize_t _i = 0; _e && _i < 4; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_ftype[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "FTYPE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] stype -> STYPE */
    PyObject *_e = PyTuple_New (10);
    for (Py_ssize_t _i = 0; _e && _i < 10; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_stype[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "STYPE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] sample_mode -> SAMPLE_MODE */
    PyObject *_e = PyTuple_New (2);
    for (Py_ssize_t _i = 0; _e && _i < 2; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_sample_mode[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "SAMPLE_MODE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] endian -> ENDIAN */
    PyObject *_e = PyTuple_New (2);
    for (Py_ssize_t _i = 0; _e && _i < 2; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_endian[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "ENDIAN", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] fs_source -> FS_SOURCE */
    PyObject *_e = PyTuple_New (3);
    for (Py_ssize_t _i = 0; _e && _i < 3; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_fs_source[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "FS_SOURCE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] t0_source -> T0_SOURCE */
    PyObject *_e = PyTuple_New (3);
    for (Py_ssize_t _i = 0; _e && _i < 3; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_t0_source[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "T0_SOURCE", _e) < 0)
      {
        Py_XDECREF (_e);
        Py_DECREF (m);
        return NULL;
      }
  }
  { /* gh-2344: [[enum]] fc_source -> FC_SOURCE */
    PyObject *_e = PyTuple_New (6);
    for (Py_ssize_t _i = 0; _e && _i < 6; _i++)
      {
        PyObject *_s = PyUnicode_FromString (_enum_6_Reader_fc_source[_i]);
        if (_s)
          PyTuple_SET_ITEM (_e, _i, _s);
        else
          Py_CLEAR (_e);
      }
    if (!_e || PyModule_AddObject (m, "FC_SOURCE", _e) < 0)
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
