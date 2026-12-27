/*
 * telemetry_ext_dp_tlm_capture_extra.c — the MemoryCapture method jm cannot
 * render.
 *
 * read_dict() returns a dict keyed by probe name whose values are numpy
 * arrays of data-dependent length — a shape with no manifest spelling. jm
 * owns the rest of the type (telemetry_ext_dp_tlm_capture.c, fragment =
 * "generated"); this method is registered by the
 * `[[dp_tlm_capture.extra_methods]]` row in objects/dp_tlm_capture.toml,
 * which gives it its PyMethodDef row, prototype and .pyi member (gh-1997).
 * The module aggregator includes this file AFTER the generated types, so
 * `MemoryCaptureObject` is in scope; jm never writes it.
 *
 * It shares tlm_read_dict.h with Telemetry.read_dict(); only the record
 * SOURCE differs. Here it is the capture's own accumulator, borrowed and only
 * read — every array handed back is a fresh numpy allocation — and unlike the
 * ring drain this does NOT consume, exactly as records() does not.
 */

#include "tlm_read_dict.h"

#include <errno.h>

/* read_dict()'s `blocks`, one (index, ns or None) a row, as the two arrays
 * dp_tlm_stamps() takes. Returns the rows, or -1 with an exception set; the
 * caller frees both either way. */
static Py_ssize_t
tlm_blocks (PyObject *blocks, uint64_t **index, int64_t **ns)
{
  PyObject *rows = PySequence_Fast (blocks, "blocks: (index, ns) rows");
  if (!rows)
    return -1;
  const Py_ssize_t n = PySequence_Fast_GET_SIZE (rows);
  *index = (uint64_t *)PyMem_Malloc (((size_t)n + 1) * sizeof **index);
  *ns    = (int64_t *)PyMem_Malloc (((size_t)n + 1) * sizeof **ns);
  if (!*index || !*ns)
    {
      PyErr_NoMemory ();
      goto fail;
    }
  for (Py_ssize_t i = 0; i < n; i++)
    {
      PyObject *row = PySequence_Tuple (PySequence_Fast_GET_ITEM (rows, i));
      PyObject *a = NULL, *t = NULL;
      if (row && PyArg_ParseTuple (row, "OO:blocks", &a, &t))
        {
          /* Through int(), so numpy's integers are taken as Python's are. */
          PyObject *ai = PyNumber_Index (a);
          PyObject *ti = t == Py_None ? NULL : PyNumber_Index (t);
          (*index)[i]  = ai ? PyLong_AsUnsignedLongLong (ai) : 0;
          (*ns)[i]     = ti ? PyLong_AsLongLong (ti) : DP_TLM_NO_STAMP;
          Py_XDECREF (ai);
          Py_XDECREF (ti);
        }
      Py_XDECREF (row);
      if (PyErr_Occurred ())
        goto fail;
    }
  Py_DECREF (rows);
  return n;
fail:
  Py_DECREF (rows);
  return -1;
}

static PyObject *
MemoryCaptureObj_load (PyObject *cls, PyObject *arg)
{
  PyObject *path = NULL;
  if (!PyUnicode_FSConverter (arg, &path))
    return NULL;
  dp_tlm_capture_t *c   = dp_tlm_capture_load (PyBytes_AS_STRING (path));
  const int         why = errno;
  Py_DECREF (path);
  if (!c)
    {
      errno = why;
      if (why)
        return PyErr_SetFromErrnoWithFilenameObject (PyExc_OSError, arg);
      return PyErr_Format (PyExc_ValueError,
                           "%S: not a telemetry capture, or not all of one",
                           arg);
    }
  PyTypeObject        *type = (PyTypeObject *)cls;
  MemoryCaptureObject *self = (MemoryCaptureObject *)type->tp_alloc (type, 0);
  if (!self)
    {
      (void)dp_tlm_capture_destroy (c);
      return NULL;
    }
  self->handle = c;
  return (PyObject *)self;
}

static PyObject *
MemoryCaptureObj_read_dict (PyObject *obj, PyObject *args, PyObject *kwds)
{
  MemoryCaptureObject *self = (MemoryCaptureObject *)obj;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[] = { "n", "index", "blocks", NULL };
  PyObject          *n_obj     = NULL;
  unsigned long long n_raw     = 0;
  int                with_idx  = 0;
  PyObject          *blocks    = Py_None;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OpO", _kwlist, &n_obj,
                                    &with_idx, &blocks))
    return NULL;
  /* The conversion jm renders for read()'s `n`, so both faces refuse a
   * count outside size_t identically: `K` masked it, so -1 meant "all" and
   * 2**64 + 5 meant 5. Refused before anything is drained. */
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

  /* The context carries the registry the ids resolve against. */
  dp_tlm_t *tlm = dp_tlm_capture_context (self->handle);
  if (!tlm)
    {
      PyErr_SetString (PyExc_RuntimeError, "read_dict: no context");
      return NULL;
    }

  const dp_tlm_rec_t *recs  = dp_tlm_capture_records (self->handle);
  size_t              n_out = dp_tlm_capture_read_max_out (self->handle);
  if (n_raw != 0 && n_out > (size_t)n_raw)
    n_out = (size_t)n_raw;

  /* An event without a place is no input sample and has no time: it is not
   * among the pairs, and `unplaced` says how many there were. */
  dp_tlm_rec_t *placed = NULL;
  if ((with_idx || blocks != Py_None)
      && dp_tlm_capture_unplaced (self->handle) != 0)
    {
      placed = (dp_tlm_rec_t *)PyMem_Malloc ((n_out + 1) * sizeof *placed);
      if (!placed)
        return PyErr_NoMemory ();
      n_out = dp_tlm_placed (recs, n_out, placed);
      recs  = placed;
    }

  if (blocks == Py_None)
    {
      PyObject *dict = tlm_build_read_dict (tlm, recs, n_out, with_idx, NULL);
      PyMem_Free (placed);
      return dict;
    }

  uint64_t        *index  = NULL;
  int64_t         *ns     = NULL;
  int64_t         *stamps = NULL;
  PyObject        *out    = NULL;
  const Py_ssize_t rows   = tlm_blocks (blocks, &index, &ns);
  if (rows >= 0)
    {
      stamps = (int64_t *)PyMem_Malloc ((n_out + 1) * sizeof *stamps);
      if (!stamps)
        PyErr_NoMemory ();
      else if (dp_tlm_capture_fs (self->handle) == 0.0)
        PyErr_SetString (PyExc_ValueError,
                         "blocks: the capture has no sample rate");
      else if (dp_tlm_stamps (recs, n_out, index, ns, (size_t)rows,
                              dp_tlm_capture_fs (self->handle), stamps)
               != DP_OK)
        PyErr_SetString (PyExc_ValueError,
                         "blocks: give rows, with rising sample indices");
      else
        out = tlm_build_read_dict (tlm, recs, n_out, with_idx, stamps);
    }
  PyMem_Free (index);
  PyMem_Free (ns);
  PyMem_Free (stamps);
  PyMem_Free (placed);
  return out;
}
