/*
 * wfm_sink_ext.c — handle extension: typed `StreamSink` over
 * `dp_wfm_stream_sink` (jm; gh-306).
 *
 * `StreamSink` wraps an opaque dp_wfm_stream_sink_t *; the resource logic
 * lives hand-written in the backing _core.c. This file is pure generated glue
 * — lifecycle, arg coercion, numpy marshaling, decoded-getter properties,
 * RAII.
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include "doppler/clib_common.h"
#include <errno.h>
#include <math.h>
#include <numpy/arrayobject.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "doppler/wfm/wfm_sink.h"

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

/* String-enum tables — order is the C int (the [[enum]] SSOT). */
static int
_enumfind (const char *const *tab, const char *s)
{
  for (int i = 0; tab[i]; i++)
    if (strcmp (tab[i], s) == 0)
      return i;
  return -1;
}

static const char *const _enum_stype[] = {
  "cf32", "cf64", "ci32", "ci16", "ci8", "f32",
  "f64",  "i32",  "i16",  "i8",   NULL,
};

typedef struct
{
  PyObject_HEAD dp_wfm_stream_sink_t *h;
  int                                 closed;
  int                                 sample_type;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
} StreamSinkObject;

/* An instance whose __init__ has not succeeded is closed: every method and
   getter already refuses a closed handle, where a zeroed one passed a NULL
   to C. `tp_init` opens it. */
static PyObject *
StreamSink_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  (void)args;
  (void)kwds;
  StreamSinkObject *self = (StreamSinkObject *)type->tp_alloc (type, 0);
  if (!self)
    return NULL;
  self->closed = 1;
  return (PyObject *)self;
}

static int
StreamSink_init (StreamSinkObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]    = { "endpoint", "sample_type", NULL };
  const char  *endpoint    = NULL;
  const char  *sample_type = "cf32";
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "s|s", kwlist, &endpoint,
                                    &sample_type))
    {
      return -1;
    }
  int _arg_sample_type = _enumfind (_enum_stype, sample_type);
  if (_arg_sample_type < 0)
    {
      PyErr_Format (PyExc_ValueError,
                    "invalid sample_type '%s' (choices: cf32, cf64, ci32, "
                    "ci16, ci8, f32, f64, i32, i16, i8)",
                    sample_type);
      return -1;
    }
  if (!self->closed && self->h)
    {
      self->closed = 1;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->closed = 0;
          return -1;
        }
      dp_wfm_stream_sink_close (self->h);
      self->h      = NULL;
      self->closed = 1;
    }
  self->h = dp_wfm_stream_sink_open (endpoint, _arg_sample_type);
  if (!self->h)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_RuntimeError, "dp_wfm_stream_sink_open failed");
      return -1;
    }
  self->closed      = 0;
  self->sample_type = _arg_sample_type;

  return 0;
}

static PyObject *
StreamSink_send (StreamSinkObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "iq", "fs", "fc", NULL };
  PyObject    *x_obj;
  double       fs = 0.0;
  double       fc = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Odd", kwlist, &x_obj, &fs,
                                    &fc))
    return NULL;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "iq");
  if (!x_arr)
    return NULL;
  if (self->closed)
    {
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  size_t                n_in    = (size_t)PyArray_SIZE (x_arr);
  const float _Complex *in_data = (const float _Complex *)PyArray_DATA (x_arr);
  int                   _rc;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _rc = dp_wfm_stream_sink_send (self->h, in_data, n_in, fs, fc);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      Py_DECREF (x_arr);
      return NULL;
    }
  Py_DECREF (x_arr);
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INTERRUPTED:
          PyErr_SetString (PyExc_KeyboardInterrupt, "interrupted");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_OSError, "%s (rc=%lld)",
                    "the stream refused the block; it never left this "
                    "process",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
StreamSink_send_eos (StreamSinkObject *self, PyObject *args)
{
  (void)args;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  int _rc;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _rc = dp_wfm_stream_sink_send_eos (self->h);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      return NULL;
    }
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INTERRUPTED:
          PyErr_SetString (PyExc_KeyboardInterrupt, "interrupted");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_OSError, "%s (rc=%lld)",
                    "dp_wfm_stream_sink_send_eos failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
StreamSink_drain (StreamSinkObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]   = { "timeout_ms", NULL };
  int          timeout_ms = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|i", kwlist, &timeout_ms))
    return NULL;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  int _rc;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    _rc = dp_wfm_stream_sink_drain (self->h, timeout_ms);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (PyErr_Occurred ())
    {
      return NULL;
    }
  if (_rc != 0)
    {
      switch (_rc)
        {
        case DP_ERR_INTERRUPTED:
          PyErr_SetString (PyExc_KeyboardInterrupt, "interrupted");
          return NULL;
        default:
          break;
        }
      PyErr_Format (PyExc_OSError, "%s (rc=%lld)",
                    "dp_wfm_stream_sink_drain failed", (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
StreamSink_track_clipping (StreamSinkObject *self, PyObject *args,
                           PyObject *kwds)
{
  static char *kwlist[] = { "on", NULL };
  int          on       = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|i", kwlist, &on))
    return NULL;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  dp_wfm_stream_sink_track_clipping (self->h, on);
  Py_RETURN_NONE;
}

static PyObject *
StreamSink_get_clip_fraction (StreamSinkObject *self, void *closure)
{
  (void)closure;
  double tmp;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  tmp = dp_wfm_stream_sink_clip_fraction (self->h);
  return PyFloat_FromDouble (tmp);
}

static PyObject *
StreamSink_get_peak_dbfs (StreamSinkObject *self, void *closure)
{
  (void)closure;
  double tmp;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  tmp = dp_wfm_stream_sink_peak (self->h);
  return PyFloat_FromDouble (tmp > 0 ? 20 * log10 (tmp) : -INFINITY);
}

static PyObject *
StreamSink_get_clipped (StreamSinkObject *self, void *closure)
{
  (void)closure;
  double tmp;
  if (self->closed)
    {
      PyErr_SetString (PyExc_RuntimeError, "StreamSink is closed");
      return NULL;
    }
  tmp = dp_wfm_stream_sink_peak (self->h);
  return PyBool_FromLong ((long)(tmp > 1.0 && self->sample_type >= 2));
}

static PyGetSetDef StreamSink_getset[]
    = { { "clip_fraction", (getter)StreamSink_get_clip_fraction, NULL, NULL,
          NULL },
        { "peak_dbfs", (getter)StreamSink_get_peak_dbfs, NULL, NULL, NULL },
        { "clipped", (getter)StreamSink_get_clipped, NULL, NULL, NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
StreamSink_close (StreamSinkObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->closed && self->h)
    {
      self->closed = 1;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->closed = 0;
          return NULL;
        }
      dp_wfm_stream_sink_close (self->h);
      self->closed = 1;
    }
  Py_RETURN_NONE;
}

static PyObject *
StreamSink_enter (StreamSinkObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
StreamSink_exit (StreamSinkObject *self, PyObject *args)
{
  (void)args;
  return StreamSink_close (self, NULL);
}
static void
StreamSink_dealloc (StreamSinkObject *self)
{
  if (!self->closed && self->h)
    {
      dp_wfm_stream_sink_close (self->h);
    }
  jm_inflight_free (&self->_jm_inflight);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyMethodDef StreamSink_methods[] = {
  { "send", (PyCFunction)(void (*) (void))StreamSink_send,
    METH_VARARGS | METH_KEYWORDS,
    "Convert a cf32 block to the wire type and publish it.\n"
    "\n"
    "A refused block never left this process: the client refuses publishes\n"
    "while a reconnect has 8 MiB pending, and a drained sink refuses\n"
    "outright. The stream goes on, so the next block may go; a caller that\n"
    "keeps sending counts the refusals and reports them, as wfmgen does\n"
    "(#2011).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "iq : npt.NDArray[np.complex64]\n"
    "    Complex-float samples.\n"
    "fs : float\n"
    "    Sample rate (Hz), carried in the wire header.\n"
    "fc : float\n"
    "    Center frequency (Hz), carried in the wire header.\n"
    "\n"
    "Raises\n"
    "------\n"
    "KeyboardInterrupt\n"
    "    If the C call returns ``DP_ERR_INTERRUPTED``. The exception message\n"
    "    is ``interrupted``.\n"
    "OSError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``the stream refused the block; it never left this\n"
    "    process``, with the return code appended (gh-869).\n" },
  { "send_eos", (PyCFunction)StreamSink_send_eos, METH_VARARGS,
    "Tell subscribers this stream has ended.\n"
    "\n"
    "Publishes an end-of-stream frame, so a consumer learns the sender\n"
    "finished rather than inferring it from silence. Send it BEFORE\n"
    "draining: a drain cannot be reversed and refuses sends once it reaches\n"
    "its publish-flushing phase.\n"
    "\n"
    "Raises\n"
    "------\n"
    "KeyboardInterrupt\n"
    "    If the C call returns ``DP_ERR_INTERRUPTED``. The exception message\n"
    "    is ``interrupted``.\n"
    "OSError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``dp_wfm_stream_sink_send_eos failed``, with the return\n"
    "    code appended (gh-869).\n" },
  { "drain", (PyCFunction)(void (*) (void))StreamSink_drain,
    METH_VARARGS | METH_KEYWORDS,
    "Let everything already sent reach the server, then stop.\n"
    "\n"
    "A send hands a block to the NATS client and returns; the client writes\n"
    "it in the background. So \"send returned\" is not \"the server has "
    "it\".\n"
    "The close waits for that as well, for as long as data is moving. Call\n"
    "this first for a time limit of your own.\n"
    "\n"
    "After it returns the sink is finished: close it next, which is then\n"
    "just the free.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "timeout_ms : int, default 0\n"
    "    Budget; <= 0 uses the stream layer's 5 s default.\n"
    "\n"
    "Raises\n"
    "------\n"
    "KeyboardInterrupt\n"
    "    If the C call returns ``DP_ERR_INTERRUPTED``. The exception message\n"
    "    is ``interrupted``.\n"
    "OSError\n"
    "    If the C call returns any other non-zero status. The exception\n"
    "    message is ``dp_wfm_stream_sink_drain failed``, with the return\n"
    "    code appended (gh-869).\n" },
  { "track_clipping", (PyCFunction)(void (*) (void))StreamSink_track_clipping,
    METH_VARARGS | METH_KEYWORDS,
    "Enable or disable the per-component clip counter.\n"
    "\n"
    "Off by default; the peak is tracked regardless. Only components sent\n"
    "while tracking is on are counted, in both the clips and the\n"
    "dp_wfm_stream_sink_clip_fraction() denominator, so enabling it\n"
    "mid-stream measures only what follows.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "on : int, default 1\n"
    "    Non-zero to count clips, 0 to stop counting.\n" },
  { "close", (PyCFunction)StreamSink_close, METH_NOARGS,
    "Release the handle and free resources." },
  { "__enter__", (PyCFunction)StreamSink_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a StreamSink be used in a `with` statement so its C resources are\n"
    "released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "StreamSink\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)StreamSink_exit, METH_VARARGS,
    "Exit a context manager, releasing the StreamSink.\n"
    "\n"
    "Equivalent to calling `close()`. Returns ``None``, so an exception\n"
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

static PyTypeObject StreamSinkType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.wfm.StreamSink",
  .tp_basicsize                           = sizeof (StreamSinkObject),
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_new                                 = StreamSink_new,
  .tp_init                                = (initproc)StreamSink_init,
  .tp_dealloc                             = (destructor)StreamSink_dealloc,
  .tp_getset                              = StreamSink_getset,
  .tp_methods                             = StreamSink_methods,
  .tp_doc                                 = PyDoc_STR (
      "Open a stream sink (PUB) bound to a NATS subject.\n"
      "\n"
      "Parameters\n"
      "----------\n"
      "endpoint : int\n"
      "    Endpoint, e.g. \"nats://127.0.0.1:4222/iq\".\n"
      "sample_type : Literal[\"cf32\", \"cf64\", \"ci32\", \"ci16\", \"ci8\", "
      "\"f32\", \"f64\", \"i32\", \"i16\", \"i8\"], default ``\"cf32\"``\n"
      "    The wire type. The integer types use full-scale +/-1.0.\n"
      "    One of ``\"cf32\"``, ``\"cf64\"``, ``\"ci32\"``, ``\"ci16\"``, "
      "``\"ci8\"``,\n"
      "    ``\"f32\"``, ``\"f64\"``, ``\"i32\"``, ``\"i16\"``, ``\"i8\"``.\n"
      "\n"
      "Notes\n"
      "-----\n"
      "Caller must dp_wfm_stream_sink_close() when done.\n"),
};

static struct PyModuleDef _moduledef = {
  PyModuleDef_HEAD_INIT, "wfm_sink", NULL, -1, NULL, NULL, NULL, NULL, NULL
};

PyMODINIT_FUNC
PyInit_wfm_sink (void)
{
  import_array ();
  if (PyType_Ready (&StreamSinkType) < 0)
    return NULL;
  PyObject *m = PyModule_Create (&_moduledef);
  if (!m)
    return NULL;
  Py_INCREF (&StreamSinkType);
  if (PyModule_AddObject (m, "StreamSink", (PyObject *)&StreamSinkType) < 0)
    {
      Py_DECREF (&StreamSinkType);
      Py_DECREF (m);
      return NULL;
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
