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

/* Refuse a name for read_dict(at=...), with those that look like it. */
static void
tlm_no_such_probe (const dp_tlm_t *tlm, const char *name)
{
  const size_t np    = dp_tlm_probe_count (tlm);
  PyObject    *names = PyList_New ((Py_ssize_t)np), *hint = NULL, *said = NULL;
  PyObject    *sep = PyUnicode_FromString ("', '"), *mod = NULL;
  for (size_t i = 0; names && i < np; i++)
    PyList_SET_ITEM (names, (Py_ssize_t)i,
                     PyUnicode_FromString (dp_tlm_probe_name (tlm, i)));
  if (names && sep && !PyErr_Occurred ())
    mod = PyImport_ImportModule ("difflib");
  if (mod)
    hint = PyObject_CallMethod (mod, "get_close_matches", "sO", name, names);
  if (hint && PyList_GET_SIZE (hint) > 0)
    said = PyUnicode_Join (sep, hint);
  if (said)
    PyErr_Format (PyExc_ValueError,
                  "at: the capture has no probe '%s'. Near it: '%U'", name,
                  said);
  else if (hint && !PyErr_Occurred ())
    PyErr_Format (PyExc_ValueError,
                  "at: the capture has no probe '%s'. The keys of "
                  "read_dict() are the names it has",
                  name);
  Py_XDECREF (said);
  Py_XDECREF (hint);
  Py_XDECREF (mod);
  Py_XDECREF (sep);
  Py_XDECREF (names);
}

/* read_dict (at=name): a row for each record of that probe. */
static PyObject *
tlm_read_dict_at (const dp_tlm_capture_t *c, const char *at, int with_idx,
                  double rate)
{
  dp_tlm_t    *tlm = dp_tlm_capture_context (c);
  const int    id  = dp_tlm_probe_id (tlm, at);
  const size_t np  = dp_tlm_probe_count (tlm);
  if (id < 0)
    {
      tlm_no_such_probe (tlm, at);
      return NULL;
    }
  size_t counts[DP_TLM_MAX_PROBES];
  dp_tlm_demux_counts (dp_tlm_capture_records (c),
                       dp_tlm_capture_read_max_out (c), counts, np);
  const npy_intp dims[2] = { (npy_intp)np, (npy_intp)counts[id] };
  PyObject      *all     = PyArray_SimpleNew (2, dims, NPY_FLOAT);
  PyObject      *n       = PyArray_SimpleNew (1, &dims[1], NPY_UINT64);
  PyObject      *axis    = NULL;
  PyObject      *out     = NULL;
  if (!all || !n)
    goto done;
  uint64_t *row = (uint64_t *)PyArray_DATA ((PyArrayObject *)n);
  const int rc  = dp_tlm_capture_at (
      c, id, row, (float *)PyArray_DATA ((PyArrayObject *)all), counts[id]);
  if (rc == DP_ERR_MEMORY)
    PyErr_NoMemory ();
  else if (rc != DP_OK)
    PyErr_SetString (PyExc_ValueError, "at: the capture is not closed yet");
  if (rc != DP_OK)
    goto done;
  if (rate > 0.0)
    {
      axis = PyArray_SimpleNew (1, &dims[1], NPY_DOUBLE);
      if (!axis)
        goto done;
      double *t = (double *)PyArray_DATA ((PyArrayObject *)axis);
      for (npy_intp i = 0; i < dims[1]; i++)
        t[i] = (double)row[i] / rate;
    }
  else if (with_idx)
    {
      axis = n;
      Py_INCREF (axis);
    }
  out = PyDict_New ();
  for (size_t p = 0; out && p < np; p++)
    {
      PyObject *v = PySequence_GetItem (all, (Py_ssize_t)p);
      PyObject *e = v && axis ? PyTuple_Pack (2, axis, v) : v;
      if (v && axis)
        Py_DECREF (v);
      if (!e || PyDict_SetItemString (out, dp_tlm_probe_name (tlm, p), e) < 0)
        Py_CLEAR (out);
      Py_XDECREF (e);
    }
done:
  Py_XDECREF (axis);
  Py_XDECREF (n);
  Py_XDECREF (all);
  return out;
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
  static char *_kwlist[]
      = { "n", "index", "blocks", "seconds", "fs", "at", NULL };
  PyObject          *n_obj    = NULL;
  unsigned long long n_raw    = 0;
  int                with_idx = 0, seconds = 0;
  double             fs = 0.0, rate = 0.0;
  PyObject          *blocks = Py_None;
  const char        *at     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|OpOpdz", _kwlist, &n_obj,
                                    &with_idx, &blocks, &seconds, &fs, &at))
    return NULL;
  const double own = dp_tlm_capture_fs (self->handle);
  if (seconds
      && (rate = tlm_seconds_rate (fs, own, with_idx || blocks != Py_None))
             < 0.0)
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

  if (at)
    {
      if (n_raw != 0 || blocks != Py_None)
        {
          PyErr_SetString (PyExc_ValueError,
                           "at: not with n or blocks: it takes the whole "
                           "capture, with index or seconds for its axis");
          return NULL;
        }
      return tlm_read_dict_at (self->handle, at, with_idx, rate);
    }

  const dp_tlm_rec_t *recs  = dp_tlm_capture_records (self->handle);
  size_t              n_out = dp_tlm_capture_read_max_out (self->handle);
  if (n_raw != 0 && n_out > (size_t)n_raw)
    n_out = (size_t)n_raw;

  if (blocks == Py_None)
    return tlm_build_read_dict (tlm, recs, n_out, with_idx, NULL, rate);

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
      else if (!((fs == 0.0 ? own : fs) > 0.0))
        PyErr_SetString (PyExc_ValueError,
                         "blocks: the capture has no sample rate: give fs");
      else if (dp_tlm_stamps (recs, n_out, index, ns, (size_t)rows,
                              fs == 0.0 ? own : fs, stamps)
               != DP_OK)
        PyErr_SetString (PyExc_ValueError,
                         "blocks: give rows, with rising sample indices");
      else
        out = tlm_build_read_dict (tlm, recs, n_out, with_idx, stamps, 0.0);
    }
  PyMem_Free (index);
  PyMem_Free (ns);
  PyMem_Free (stamps);
  return out;
}
