/* jm:generated telemetry_ext_capture.c */
/*
 * telemetry_ext_capture.c — Capture type for the telemetry module.
 *
 * Included by telemetry_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in telemetry_ext_capture_extra.c.
 * Do NOT compile this file directly — only telemetry_ext.c is compiled.
 */
/* ======================================================== */
/* CaptureObject — wraps dp_tlm_capture_state_t *       */
/* ======================================================== */

#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"

typedef struct
{
  PyObject_HEAD dp_tlm_capture_state_t *handle;
  PyObject                             *_tlm_owner;
  PyObject                             *_clock_owner;
} CaptureObject;

static void
CaptureObj_dealloc (CaptureObject *self)
{
  if (self->handle)
    {
      /* gh-541: tp_dealloc has no exception context — there
         is no caller to raise to, and an in-flight exception
         must not be clobbered. Discarding the status is the
         only correct choice here; the explicit teardown and
         __exit__ paths do report it. */
      (void)dp_tlm_capture_destroy (self->handle);
    }
  Py_XDECREF (self->_tlm_owner);
  Py_XDECREF (self->_clock_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
CaptureObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  CaptureObject *self = (CaptureObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
CaptureObj_init (CaptureObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[] = { "tlm", "block_samples", "path", "clock", NULL };
  PyObject    *tlm_obj  = NULL;
  PyObject    *block_samples_obj       = NULL;
  unsigned long long block_samples_raw = 0ULL;
  PyObject          *path              = NULL; /* fspath -> bytes */
  PyObject          *clock_obj         = NULL;

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OOO&O", kwlist, &tlm_obj,
                                    &block_samples_obj, PyUnicode_FSConverter,
                                    &path, &clock_obj))
    {
      Py_XDECREF (path);
      return -1;
    }
  dp_tlm_state_t *tlm = NULL;
  if (tlm_obj == Py_None || tlm_obj == NULL)
    {
      PyErr_SetString (
          PyExc_TypeError,
          "tlm is required and cannot be None;"
          " pass the doppler.telemetry.dp_tlm capsule or an object"
          " exposing it as ._capsule");
      {
        {
          Py_XDECREF (path);
          return -1;
        }
      }
    }
  PyObject *tlm_cap = tlm_obj;
  Py_INCREF (tlm_cap);
  if (!PyCapsule_CheckExact (tlm_cap))
    {
      Py_DECREF (tlm_cap);
      tlm_cap = PyObject_GetAttrString (tlm_obj, "_capsule");
      if (!tlm_cap)
        {
          if (!PyErr_ExceptionMatches (PyExc_AttributeError))
            {
              {
                Py_XDECREF (path);
                return -1;
              }
            }
          PyErr_Clear ();
          PyErr_Format (PyExc_TypeError,
                        "tlm must be the doppler.telemetry.dp_tlm capsule"
                        " or an object exposing it as ._capsule,"
                        " not %s",
                        Py_TYPE (tlm_obj)->tp_name);
          {
            {
              Py_XDECREF (path);
              return -1;
            }
          }
        }
    }
  tlm = (dp_tlm_state_t *)PyCapsule_GetPointer (tlm_cap,
                                                "doppler.telemetry.dp_tlm");
  Py_DECREF (tlm_cap);
  if (!tlm)
    {
      {
        Py_XDECREF (path);
        return -1;
      }
    }
  Py_INCREF (tlm_obj);
  Py_XSETREF (self->_tlm_owner, tlm_obj);
  if (block_samples_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (block_samples_obj);
      if (_ix == NULL)
        {
          Py_XDECREF (path);
          return -1;
        }
      block_samples_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((block_samples_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || block_samples_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "block_samples: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          Py_XDECREF (path);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t                   block_samples = (size_t)block_samples_raw;
  const dp_sample_clock_t *clock         = NULL;
  if (clock_obj != Py_None)
    {
      PyObject *clock_cap = clock_obj;
      Py_INCREF (clock_cap);
      if (!PyCapsule_CheckExact (clock_cap))
        {
          Py_DECREF (clock_cap);
          clock_cap = PyObject_GetAttrString (clock_obj, "_capsule");
          if (!clock_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                {
                  {
                    Py_XDECREF (path);
                    return -1;
                  }
                }
              PyErr_Clear ();
              PyErr_Format (
                  PyExc_TypeError,
                  "clock must be the doppler.wfm.dp_sample_clock capsule"
                  " or an object exposing it as ._capsule,"
                  " not %s",
                  Py_TYPE (clock_obj)->tp_name);
              {
                {
                  Py_XDECREF (path);
                  return -1;
                }
              }
            }
        }
      clock = (const dp_sample_clock_t *)PyCapsule_GetPointer (
          clock_cap, "doppler.wfm.dp_sample_clock");
      Py_DECREF (clock_cap);
      if (!clock)
        {
          {
            Py_XDECREF (path);
            return -1;
          }
        }
    }
  Py_INCREF (clock_obj);
  Py_XSETREF (self->_clock_owner, clock_obj);
  self->handle = dp_tlm_capture_open (tlm, block_samples,
                                      PyBytes_AS_STRING (path), clock);
  Py_XDECREF (path);
  if (!self->handle)
    {
      if (PyErr_Occurred () || PyErr_CheckSignals ())
        return -1;
      PyErr_SetString (PyExc_ValueError,
                       "capture could not be opened: attach every probe "
                       "BEFORE opening (the ring is sized from the probe "
                       "table, so no probes means no bound), pass a non-zero "
                       "block_samples, use a context with no capture already "
                       "open, and — for the file flavour — a writable path");
      return -1;
    }
  return 0;
}

static PyObject *
CaptureObj_block (CaptureObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_capture_block (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)", "block failed",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CaptureObj_close (CaptureObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_capture_close (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "the capture has a hole: records were dropped, which the "
                    "block bound makes impossible unless a step ran longer "
                    "than block_samples or no boundary was reached at all — "
                    "see Capture.dropped",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
CaptureObj_write_csv (CaptureObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  static char *_kwlist[]   = { "path", "probes", "seconds", "fs", NULL };
  PyObject    *path        = NULL; /* fspath -> bytes */
  const char  *probes      = NULL;
  int          seconds_raw = false;
  double       fs          = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O&|zpd", _kwlist,
                                    PyUnicode_FSConverter, &path, &probes,
                                    &seconds_raw, &fs))
    return NULL;
  bool seconds = (int)seconds_raw;
  if (!self->handle)
    {
      Py_XDECREF (path);
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  int _rc = dp_tlm_capture_write_csv (self->handle, PyBytes_AS_STRING (path),
                                      probes, seconds, fs);
  Py_XDECREF (path);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "write_csv: close the capture first, name only probes it "
                    "has, and give a path that can be written and is not its "
                    "own file; seconds needs a sample rate, the clock's or "
                    "fs",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Capture_getprop_count (CaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_capture_count (self->handle)));
}
static PyObject *
Capture_getprop_dropped (CaptureObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "Capture is destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(dp_tlm_capture_dropped (self->handle)));
}

static PyGetSetDef Capture_getset[]
    = { { "count", (getter)Capture_getprop_count, NULL,
          "Records captured so far, across memory and file alike.\n", NULL },
        { "dropped", (getter)Capture_getprop_dropped, NULL,
          "Records the ring dropped during THIS capture (latched at open "
          "against the context's monotonic counter). Non-zero means a hole.\n",
          NULL },
        { NULL, NULL, NULL, NULL, NULL } };

static PyObject *
CaptureObj_destroy (CaptureObject *self, PyObject *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      int rc = dp_tlm_capture_destroy (self->handle);
      /* gh-541: clear the handle before reporting, so a second
         call is a no-op rather than a double free — the state is
         released whatever the status says. */
      self->handle = NULL;
      if (rc != 0)
        {
          PyErr_SetString (PyExc_ValueError,
                           "the capture has a hole: records were dropped, "
                           "which the block bound makes impossible unless a "
                           "step ran longer than block_samples or no "
                           "boundary was reached at all — see "
                           "Capture.dropped");
          return NULL;
        }
    }
  Py_RETURN_NONE;
}

static PyObject *
CaptureObj_enter (CaptureObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
CaptureObj_exit (CaptureObject *self, PyObject *args)
{
  (void)args;
  if (!self->handle)
    Py_RETURN_NONE;
  /* gh-805 §H: the handle deliberately SURVIVES this call —
     finalize is not free, and the captured results only become
     valid once it has run. The free stays in tp_dealloc. */
  int _rc = dp_tlm_capture_close (self->handle);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "the capture has a hole: records were dropped, which the "
                    "block bound makes impossible unless a step ran longer "
                    "than block_samples or no boundary was reached at all — "
                    "see Capture.dropped",
                    (long long)_rc);
      goto _jm_close_failed;
    }
  Py_RETURN_NONE;
_jm_close_failed:
  /* gh-3206: the close failed and its exception is set. If the body
     of the `with` raised first, that exception goes on and carries
     this one as a note (Python 3.11 and later). */
  {
    PyObject *_exc
        = PyTuple_GET_SIZE (args) > 1 ? PyTuple_GET_ITEM (args, 1) : Py_None;
    if (_exc == Py_None)
      return NULL;
    PyObject *_t, *_e, *_tb;
    PyErr_Fetch (&_t, &_e, &_tb);
    PyErr_NormalizeException (&_t, &_e, &_tb);
    PyObject *_note = PyUnicode_FromFormat ("closing it also failed: %s: %S",
                                            ((PyTypeObject *)_t)->tp_name, _e);
    PyObject *_r
        = _note ? PyObject_CallMethod (_exc, "add_note", "O", _note) : NULL;
    Py_XDECREF (_r);
    Py_XDECREF (_note);
    Py_XDECREF (_t);
    Py_XDECREF (_e);
    Py_XDECREF (_tb);
    PyErr_Clear ();
    Py_RETURN_NONE;
  }
}

static PyMethodDef CaptureObj_methods[] = {

  { "block", (PyCFunction)CaptureObj_block, METH_NOARGS,
    "block() -> None\n"
    "\n"
    "Block boundary: drains the ring to empty.\n"
    "\n"
    "Grows the ring first if probes appeared since the last boundary, which\n"
    "is safe precisely here — the ring is about to be emptied and the\n"
    "producer is between blocks. Then copies everything available into the\n"
    "active staging buffer, handing it to the sink and swapping when it can\n"
    "no longer hold another block.\n"
    "\n"
    "**May block** in file mode, if the writer still holds the other buffer.\n"
    "That wait is the backpressure that keeps the capture lossless; it\n"
    "happens at the boundary, never inside the DSP loop.\n"
    "\n"
    "Usually reached through dp_tlm_set_now() rather than called directly.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``block failed``, with the return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry, MemoryCapture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))\n"
    ">>> tlm.emit(pid, 1.5)\n"
    "\n"
    "An explicit boundary; set_now() reaches this for you:\n"
    "\n"
    ">>> cap.block()\n"
    ">>> cap.count\n"
    "1\n" },
  { "close", (PyCFunction)CaptureObj_close, METH_NOARGS,
    "close() -> None\n"
    "\n"
    "Final boundary, then flush, join, and write the sidecar.\n"
    "\n"
    "Sweeps the tail the last block left behind, writes the complete windows\n"
    "of probes on a cadence (dp_tlm_flush()), drains the staging buffers,\n"
    "joins the writer thread, closes the file and writes `<path>-meta`.\n"
    "Idempotent: a second call is a no-op returning the first call's\n"
    "verdict.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``the capture has a hole: records were dropped, which the block\n"
    "    bound makes impossible unless a step ran longer than block_samples\n"
    "    or no boundary was reached at all — see Capture.dropped``, with the\n"
    "    return code appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.telemetry import Telemetry, MemoryCapture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")\n"
    ">>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))\n"
    ">>> for blk in range(4):\n"
    "...     tlm.set_now(blk * 256)\n"
    "...     tlm.emit(pid, float(blk))\n"
    ">>> cap.close()          # silent: the block contract was honoured\n"
    ">>> cap.close()          # idempotent, same verdict\n"
    "\n"
    "Breaking the contract -- here, never reaching a boundary at all -- is "
    "the\n"
    "one way to lose a record, and it is reported rather than absorbed:\n"
    "\n"
    ">>> tlm2 = Telemetry(1 << 12)\n"
    ">>> p2 = tlm2.probe(\"x\")\n"
    ">>> bad = MemoryCapture(tlm2, 8, SampleClock(1e6))\n"
    ">>> for i in range(20000):\n"
    "...     tlm2.emit(p2, float(i))\n"
    ">>> bad.close()  # doctest: +ELLIPSIS\n"
    "Traceback (most recent call last):\n"
    "ValueError: the capture has a hole: ...\n" },
  { "write_csv", (PyCFunction)(void *)CaptureObj_write_csv,
    METH_VARARGS | METH_KEYWORDS,
    "write_csv(path, probes, seconds, fs) -> None\n"
    "\n"
    "Writes a closed capture as CSV: input samples, then the probes.\n"
    "\n"
    "The first column is sample, the others are the probes by name. There is\n"
    "a row for each n at which some probe written has a record, in rising\n"
    "order; so with a cadence shorter than the time between events the\n"
    "sample column has gaps. A value reads back to the same float.\n"
    "\n"
    "A cell is empty where its probe has no record at that n, with one\n"
    "exception: a probe on the sampler last, next or change, as every state\n"
    "and flag is, has the value it still has there, from its first record\n"
    "on. That is so after a signal is lost and its loops are released, too:\n"
    "the value stays and describes nothing any more. Write the object's\n"
    "state or lock probe beside it, which is the column that tells.\n"
    "\n"
    "A probe that reports twice at one n gets a second row.\n"
    "\n"
    "With seconds there is a second column, seconds: the sample over the\n"
    "rate. The sample is what was recorded and the time is made from it\n"
    "here, so `round (seconds * fs)` is the sample again.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "path : str | os.PathLike\n"
    "    CSV file; truncated if it exists. Not the capture's own file or\n"
    "    sidecar, which is refused.\n"
    "probes : str | None, default None\n"
    "    Probes or prefixes, with commas between, in the order of the\n"
    "    columns: \"rx.state,rx.code\". NULL or \"\" is every probe.\n"
    "seconds : bool, default False\n"
    "    Write the seconds column too.\n"
    "fs : float, default 0.0\n"
    "    Its rate in Hz; 0 is the capture's own, from its clock.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``write_csv: close the capture first, name only probes it has, and\n"
    "    give a path that can be written and is not its own file; seconds\n"
    "    needs a sample rate, the clock's or fs``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import os, tempfile\n"
    ">>> from doppler.telemetry import MemoryCapture, Telemetry\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> a, b = tlm.probe(\"agc.gain_db\"), tlm.probe(\"agc.p_avg\")\n"
    ">>> tlm.set_cadence(\"agc.gain_db\", 100)\n"
    ">>> with MemoryCapture(tlm, 100, None) as cap:\n"
    "...     for n in range(0, 400, 100):\n"
    "...         tlm.set_now(n)\n"
    "...         if n < 200:\n"
    "...             tlm.emit(a, n / 8)\n"
    "...         tlm.emit(b, 1.0)\n"
    ">>> path = os.path.join(tempfile.mkdtemp(), \"agc.csv\")\n"
    ">>> cap.write_csv(path)\n"
    ">>> print(open(path).read(), end=\"\")\n"
    "sample,agc.gain_db,agc.p_avg\n"
    "0,0,1\n"
    "100,12.5,1\n"
    "200,12.5,1\n"
    "300,12.5,1\n"
    ">>> cap.write_csv(path, \"agc.p_avg\", seconds=True, fs=1e6)\n"
    ">>> print(open(path).read(), end=\"\")\n"
    "sample,seconds,agc.p_avg\n"
    "0,0,1\n"
    "100,0.0001,1\n"
    "200,0.0002,1\n"
    "300,0.0003,1\n" },
  { "destroy", (PyCFunction)CaptureObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C destructor reports failure. Raised from an explicit call\n"
    "    and from ``__exit__`` alike, so a failing teardown propagates out\n"
    "    of a ``with`` block (gh-541).\n" },
  { "__enter__", (PyCFunction)CaptureObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Capture be used in a `with` statement so its C resources are\n"
    "finalized deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Capture\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)CaptureObj_exit, METH_VARARGS,
    "Exit a context manager, finalizing the Capture.\n"
    "\n"
    "Equivalent to calling `close()`. The Capture is **not** released here:\n"
    "it stays usable, which is what makes results gathered during the `with`\n"
    "body readable after it. The memory is freed when the object is\n"
    "collected.\n"
    "\n"
    "Returns ``None``, so an exception raised inside the `with` body\n"
    "propagates normally; this never suppresses one.\n"
    "\n"
    "If the body raised and closing fails too, the body's exception is the\n"
    "one that propagates; the failed close is added to it as a note on\n"
    "Python 3.11 and later (gh-3206).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "exc_type : object | None\n"
    "    Exception class, or None. Ignored.\n"
    "exc : object | None\n"
    "    Exception instance, or None. Given a note if closing fails.\n"
    "tb : object | None\n"
    "    Traceback object, or None. Ignored.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If ``close()`` reports failure. ``__exit__`` calls it and raises\n"
    "    what it raises, so a failed finalize propagates out of the ``with``\n"
    "    block (gh-805 §H).\n" },
  { NULL, NULL, 0, NULL }
};

static PyTypeObject CaptureObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.telemetry.Capture",
  .tp_basicsize                           = sizeof (CaptureObject),
  .tp_dealloc                             = (destructor)CaptureObj_dealloc,
  .tp_flags                               = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Opens a lossless capture over t and arms the boundary drain.\n"
    "\n"
    "Sizes the ring to `dp_tlm_block_bound (t, block_samples)`, so **attach\n"
    "every probe first** — an object's `*_set_telemetry` is what registers "
    "them.\n"
    "A probe registered later is not a disaster: dp_tlm_capture_block()\n"
    "re-checks the bound and grows before the larger block can cost a "
    "record.\n"
    "\n"
    "At most one capture per context; opening a second fails.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : Any\n"
    "    Telemetry context to capture. Must outlive the capture.\n"
    "block_samples : int\n"
    "    The LARGEST number of input samples processed between two boundaries "
    "—\n"
    "    the step of your own block loop.\n"
    "path : str | os.PathLike\n"
    "    Output file, truncated if it exists. The 16-byte record layout IS "
    "the\n"
    "    file, so np.fromfile reads it directly; a <path>-meta JSON sidecar\n"
    "    carries the probe table, the counters and the time base.\n"
    "clock : Any\n"
    "    The pipeline's sample clock, borrowed for the sidecar's time base — "
    "see\n"
    "    MemoryCapture. Pass None to state that there is no time base; the\n"
    "    argument itself is not omittable.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is ``capture could not "
    "be\n"
    "    opened: attach every probe BEFORE opening (the ring is sized from "
    "the\n"
    "    probe table, so no probes means no bound), pass a non-zero\n"
    "    block_samples, use a context with no capture already open, and — "
    "for\n"
    "    the file flavour — a writable path``.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import os, tempfile\n"
    ">>> from doppler.telemetry import Telemetry, Capture\n"
    ">>> from doppler.wfm import SampleClock\n"
    ">>> tlm = Telemetry(1 << 12)\n"
    ">>> pid = tlm.probe(\"agc.gain_db\")   # probes FIRST: they set the "
    "bound\n"
    ">>> path = os.path.join(tempfile.mkdtemp(), \"rx.tlm\")\n"
    ">>> with Capture(tlm, 256, path, SampleClock(1e6)) as cap:\n"
    "...     for blk in range(4):\n"
    "...         tlm.set_now(blk * 256)   # drains the block just finished\n"
    "...         tlm.emit(pid, float(blk))\n"
    ">>> os.path.exists(path + \"-meta\")   # the sidecar, written at close\n"
    "True\n"
    "\n"
    "The 16-byte record layout IS the file, so nothing doppler-specific is\n"
    "needed to read it back:\n"
    "\n"
    ">>> import numpy as np\n"
    ">>> dt = np.dtype({\"names\": [\"n\", \"value\", \"probe\", \"flags\"],\n"
    "...                \"formats\": [\"<u8\", \"<f4\", \"<u2\", \"<u2\"],\n"
    "...                \"offsets\": [0, 8, 12, 14], \"itemsize\": 16})\n"
    ">>> [float(v) for v in np.fromfile(path, dtype=dt)[\"value\"]]\n"
    "[0.0, 1.0, 2.0, 3.0]\n",
  .tp_methods = CaptureObj_methods,
  .tp_getset  = Capture_getset,
  .tp_new     = CaptureObj_new,
  .tp_init    = (initproc)CaptureObj_init,
};
