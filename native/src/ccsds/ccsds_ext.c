/*
 * ccsds_ext.c — Python extension module ccsds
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

#include "doppler/ccsds/ccsds_core.h"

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
_bind_asm_bits (PyObject *self, PyObject *Py_UNUSED (args))
{
  (void)self;
  size_t _dim_need = (size_t)(32);
  if (_dim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "asm_bits: output of %zu elements is too large",
                    _dim_need);
      return NULL;
    }
  npy_intp  _dim = (npy_intp)_dim_need;
  PyObject *_out = PyArray_EMPTY (1, &_dim, NPY_UINT8, 0);
  if (!_out)
    {
      return NULL;
    }
  dp_asm_bits ((uint8_t *)PyArray_DATA ((PyArrayObject *)_out));
  return _out;
}

static PyObject *
_bind_ccsds415_chip_rate (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[] = { "fc", NULL };
  double       fc        = 0.0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d", _kwlist, &fc))
    return NULL;
  return PyFloat_FromDouble (dp_ccsds415_chip_rate (fc));
}

static PyStructSequence_Field _jm_fnrec_ccsds415_scene_fields[] = {
  { "chip_rate", "Chips a second, dp_ccsds_415_chip_rate()." },
  { "ratio", "The rate converter's ratio from an emitter at `spc` samples a "
             "chip to the capture: sample_rate / (spc x chip_rate)." },
  { "start_ppm",
    "The Doppler at the first sample in ppm of the carrier, the unit "
    "dp_doppler_channel_create() takes: start_hz / fc x 1e6." },
  { "rate_ppm_s", "R_env in ppm of the carrier a second: "
                  "DP_CCSDS_415_R_ENV_HZ_S / fc x 1e6." },
  { NULL, NULL },
};
static PyStructSequence_Desc _jm_fnrec_ccsds415_scene_desc
    = { "doppler.ccsds.Ccsds415Scene",
        "A scene's derived numbers at the CCSDS 415.1-B-1 point, at one "
        "carrier: chip_rate (chips/s), ratio (the rate converter's, from the "
        "emitter's samples a chip to the capture), start_ppm and rate_ppm_s "
        "(the Doppler's start and rate, ppm of the carrier).",
        _jm_fnrec_ccsds415_scene_fields, 4 };
static PyTypeObject *_jm_fnrec_ccsds415_scene_type = NULL;
static PyObject *
_bind_ccsds415_scene (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]   = { "fc", "spc", "start_hz", "sample_rate", NULL };
  double       fc          = 0.0;
  double       spc         = 0.0;
  double       start_hz    = 0.0;
  double       sample_rate = 11e6;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "ddd|d", _kwlist, &fc, &spc,
                                    &start_hz, &sample_rate))
    return NULL;
  if (!_jm_fnrec_ccsds415_scene_type)
    {
      _jm_fnrec_ccsds415_scene_type
          = PyStructSequence_NewType (&_jm_fnrec_ccsds415_scene_desc);
      if (!_jm_fnrec_ccsds415_scene_type)
        {
          return NULL;
        }
    }
  dp_ccsds_415_scene_t _r = dp_ccsds415_scene (fc, spc, start_hz, sample_rate);
  PyObject *_o = PyStructSequence_New (_jm_fnrec_ccsds415_scene_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.chip_rate));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.ratio));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.start_ppm));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.rate_ppm_s));
  return _o;
}

static PyStructSequence_Field _jm_fnrec_ccsds415_point_fields[] = {
  { "carrier_freq_hz", "The caller's carrier, F_fwd, Hz." },
  { "sample_rate", "The caller's capture rate, samples/s." },
  { "chip_rate", "Chips a second at that carrier: dp_ccsds_415_chip_rate()." },
  { "samples_per_chip",
    "sample_rate / chip_rate; not a whole number in general." },
  { "symbol_rate", "The caller's data symbols a second." },
  { "doppler_uncertainty", "The Doppler uncertainty about best lock, one "
                           "side, Hz: DP_CCSDS_415_SPAN_HZ." },
  { "doppler_rate",
    "The fastest the residual Doppler moves, Hz/s: DP_CCSDS_415_R_ENV_HZ_S." },
  { "floor_esn0_db",
    "The sensitivity floor, Es/N0 dB: DP_CCSDS_415_FLOOR_ESN0_DB." },
  { "cn0_dbhz", "The C/N0 the receiver is sized at, dB-Hz: dp_ccsds_415_cn0() "
                "of floor_esn0_db, at symbol_rate." },
  { "code_only_s", "How long a frame's code-only opening lasts, s: "
                   "code_only_sym / symbol_rate." },
  { "code_len", "Chips a code period: DP_CCSDS_415_SF." },
  { "frame_sym", "Symbols a frame: DP_CCSDS_415_FRAME_SYM." },
  { "code_only_sym", "Of a frame's symbols, the ones of code alone that open "
                     "it: DP_CCSDS_415_CODE_ONLY_SYM." },
  { "carrier_lo_hz", "The band's low end, Hz: DP_CCSDS_415_FC_LO." },
  { "carrier_hi_hz", "The band's high end, Hz: DP_CCSDS_415_FC_HI." },
  { NULL, NULL },
};
static PyStructSequence_Desc _jm_fnrec_ccsds415_point_desc
    = { "doppler.ccsds.Ccsds415Point",
        "The CCSDS 415.1-B-1 specification point's numbers at one carrier and "
        "capture rate. A field that is also an argument of AsyncDsssReceiver "
        "has that argument's name.",
        _jm_fnrec_ccsds415_point_fields, 15 };
static PyTypeObject *_jm_fnrec_ccsds415_point_type = NULL;
static PyObject *
_bind_ccsds415_point (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]   = { "fc", "sample_rate", "symbol_rate", NULL };
  double       fc          = DP_CCSDS_415_FC_LO;
  double       sample_rate = DP_CCSDS_415_FS;
  double       symbol_rate = DP_CCSDS_415_SYM_TEST;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|ddd", _kwlist, &fc,
                                    &sample_rate, &symbol_rate))
    return NULL;
  if (!_jm_fnrec_ccsds415_point_type)
    {
      _jm_fnrec_ccsds415_point_type
          = PyStructSequence_NewType (&_jm_fnrec_ccsds415_point_desc);
      if (!_jm_fnrec_ccsds415_point_type)
        {
          return NULL;
        }
    }
  dp_ccsds_415_point_t _r = dp_ccsds415_point (fc, sample_rate, symbol_rate);
  PyObject *_o = PyStructSequence_New (_jm_fnrec_ccsds415_point_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.carrier_freq_hz));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.sample_rate));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.chip_rate));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.samples_per_chip));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.symbol_rate));
  PyStructSequence_SET_ITEM (_o, 5,
                             PyFloat_FromDouble (_r.doppler_uncertainty));
  PyStructSequence_SET_ITEM (_o, 6, PyFloat_FromDouble (_r.doppler_rate));
  PyStructSequence_SET_ITEM (_o, 7, PyFloat_FromDouble (_r.floor_esn0_db));
  PyStructSequence_SET_ITEM (_o, 8, PyFloat_FromDouble (_r.cn0_dbhz));
  PyStructSequence_SET_ITEM (_o, 9, PyFloat_FromDouble (_r.code_only_s));
  PyStructSequence_SET_ITEM (
      _o, 10, PyLong_FromUnsignedLongLong ((unsigned long long)_r.code_len));
  PyStructSequence_SET_ITEM (
      _o, 11, PyLong_FromUnsignedLongLong ((unsigned long long)_r.frame_sym));
  PyStructSequence_SET_ITEM (
      _o, 12,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.code_only_sym));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.carrier_lo_hz));
  PyStructSequence_SET_ITEM (_o, 14, PyFloat_FromDouble (_r.carrier_hi_hz));
  return _o;
}

static PyObject *
_bind_ccsds415_cn0 (PyObject *self, PyObject *args, PyObject *kwds)
{
  (void)self;
  static char *_kwlist[]   = { "esn0_db", "symbol_rate", NULL };
  double       esn0_db     = 0.0;
  double       symbol_rate = DP_CCSDS_415_SYM_TEST;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "d|d", _kwlist, &esn0_db,
                                    &symbol_rate))
    return NULL;
  return PyFloat_FromDouble (dp_ccsds415_cn0 (esn0_db, symbol_rate));
}

/* ======================================================== */
/* Module                                                    */
/* ======================================================== */

static PyMethodDef ccsds_module_methods[] = {
  { "asm_bits", _bind_asm_bits, METH_NOARGS,
    "The CCSDS Attached Sync Marker, 0x1ACFFC1D, as 32 unpacked bits — "
    "`out[0]` is the first bit on the wire (the top of 0x1A). Pass it to "
    "`doppler.detection.SyncFinder` to acquire a CADU in a bit stream; it is "
    "NOT randomised, so it reads the same in every frame and in exactly one "
    "polarity, which is what makes it the thing that reports a 180-degree "
    "carrier ambiguity.\n"
    "\n"
    "`out[0]` is the first bit on the wire — figure 9-1 of 131.0-B numbers\n"
    "the marker's bit 0 as the most significant bit of 0x1A. One bit per\n"
    "byte, the convention every frame path here passes around.\n"
    "\n"
    "The thing a Python receiver ACQUIRES on: pair it with\n"
    "`doppler.detection.SyncFinder` to find where a CADU starts in a bit\n"
    "stream, then slice and `Frame.check()` it. The marker is deliberately\n"
    "NOT randomised (10.4's NOTE: \"The ASM was not randomized and is not\n"
    "derandomized\"), so it reads the same in every frame and in exactly one\n"
    "polarity — which is what makes it the only thing in a CADU that can\n"
    "report a 180-degree carrier ambiguity.\n"
    "\n"
    "A function rather than a constant a caller expands, because an\n"
    "MSB-first expansion written out twice is a transcription that can\n"
    "disagree with itself. This tree's own doctests were the second copy\n"
    "until doppler#900, and this alias exists so the third copy is not a\n"
    "Python one: it delegates to `dp_ccsds_tm_asm_bits`, which is where the\n"
    "expansion is written and where `test_ccsds_tm_asm` holds it to the\n"
    "published pattern.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Output.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ccsds import asm_bits\n"
    ">>> b = asm_bits()\n"
    ">>> b.size, b[:8].tolist()          # 0x1A, first bit at the top\n"
    "(32, [0, 0, 0, 1, 1, 0, 1, 0])\n"
    ">>> int(\"\".join(map(str, b.tolist())), 2) == 0x1ACFFC1D\n"
    "True\n" },
  { "ccsds415_chip_rate", (PyCFunction)(void *)_bind_ccsds415_chip_rate,
    METH_VARARGS | METH_KEYWORDS,
    "Chips a second at carrier `fc` (Hz) at the CCSDS 415.1-B-1 point: F_fwd "
    "x 31 / (221 x 96), table 4-1. Computed in C with fast math off, so every "
    "compiler and this function give the same bits.\n"
    "\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> ccsds415_chip_rate(2.2e9)\n"
    "3214555.052790347\n"
    "\n"
    "An alias over dp_ccsds_415_chip_rate(), which owns the arithmetic; the\n"
    "point's other numbers and the scene helper are\n"
    "doppler/ccsds/ccsds_415.h.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fc : float\n"
    "    The carrier, F_fwd, Hz.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    The chip rate, chips/s.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "printf (\"%.6f\\n\", dp_ccsds415_chip_rate (2.8e9));   // "
    "4091251.885370\n" },
  { "ccsds415_scene", (PyCFunction)(void *)_bind_ccsds415_scene,
    METH_VARARGS | METH_KEYWORDS,
    "The numbers a scene at the CCSDS 415.1-B-1 point is built from, at "
    "carrier `fc` (Hz), for an emitter at `spc` samples a chip whose Doppler "
    "starts at `start_hz`: the chip rate, the rate converter's ratio to a "
    "capture at `sample_rate` samples a second, and the Doppler's start and "
    "rate in ppm of the carrier (the unit `DopplerChannel` takes). Computed "
    "in C with fast math off, so this and `dp_ccsds_415_scene()` give the "
    "same bits.\n"
    "\n"
    ">>> from doppler.ccsds import ccsds415_scene\n"
    ">>> s = ccsds415_scene(2.2e9, 2.0, -13.75)\n"
    ">>> s.chip_rate, s.ratio\n"
    "(3214555.052790347, 1.7109677419354838)\n"
    ">>> s.start_ppm, s.rate_ppm_s\n"
    "(-0.0062499999999999995, 0.005)\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fc : float\n"
    "    The carrier, F_fwd, Hz.\n"
    "spc : float\n"
    "    The emitter's samples a chip, > 0.\n"
    "start_hz : float\n"
    "    The Doppler at the scene's first sample, Hz.\n"
    "sample_rate : float, default 11e6\n"
    "    The capture rate, samples/s, > 0.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Ccsds415Scene\n"
    "    The scene's numbers, a dp_ccsds_415_scene_t.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "dp_ccsds_415_scene_t s = dp_ccsds415_scene (2.2e9, 2.0, -13.75, 11e6);\n"
    "printf (\"%.17g\\n\", s.ratio);   // 1.7109677419354838\n" },
  { "ccsds415_point", (PyCFunction)(void *)_bind_ccsds415_point,
    METH_VARARGS | METH_KEYWORDS,
    "The CCSDS 415.1-B-1 specification point's numbers at carrier `fc` (Hz), "
    "for a capture at `sample_rate` samples a second and data at "
    "`symbol_rate` symbols a second, as one record: what a program needs to "
    "build a signal at the point, or to size an object for it. The constants "
    "are `doppler/ccsds/ccsds_415.h`'s. Nothing is refused: "
    "`doppler.dsss.Ccsds415Receiver` says which carriers and rates it can be "
    "built at.\n"
    "\n"
    ">>> from doppler.ccsds import ccsds415_point\n"
    ">>> p = ccsds415_point()\n"
    ">>> p.chip_rate, p.symbol_rate, p.code_len\n"
    "(3214555.052790347, 3000.0, 1023)\n"
    ">>> p.code_only_sym, p.frame_sym\n"
    "(275, 1000)\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fc : float, default DP_CCSDS_415_FC_LO\n"
    "    The carrier, F_fwd, Hz, > 0.\n"
    "sample_rate : float, default DP_CCSDS_415_FS\n"
    "    The capture's rate, complex samples/s, > 0.\n"
    "symbol_rate : float, default DP_CCSDS_415_SYM_TEST\n"
    "    Data symbols a second, > 0; Python's default is the rate the point\n"
    "    is tested at, 3,000.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Ccsds415Point\n"
    "    The point's numbers, a dp_ccsds_415_point_t.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "dp_ccsds_415_point_t p = dp_ccsds415_point (2.8e9, 11e6, 3000.0);\n"
    "printf (\"%zu of %zu\\n\", p.code_only_sym, p.frame_sym);   // 275 of "
    "1000\n" },
  { "ccsds415_cn0", (PyCFunction)(void *)_bind_ccsds415_cn0,
    METH_VARARGS | METH_KEYWORDS,
    "C/N0 in dB-Hz of an Es/N0 (dB) at `symbol_rate` symbols a second, by "
    "default the 3,000 the CCSDS 415.1-B-1 point is tested at: `esn0_db + 10 "
    "log10(symbol_rate)`.\n"
    "\n"
    ">>> from doppler.ccsds import ccsds415_cn0\n"
    ">>> round(ccsds415_cn0(4.0), 4)\n"
    "38.7712\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "esn0_db : float\n"
    "    Es/N0, dB.\n"
    "symbol_rate : float, default DP_CCSDS_415_SYM_TEST\n"
    "    Data symbols a second, > 0; Python's default is the rate the\n"
    "    415.1-B-1 point is tested at, 3,000.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "    C/N0, dB-Hz.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "printf (\"%.4f\\n\", dp_ccsds415_cn0 (4.0, 3000.0));   // 38.7712\n" },
  { NULL, NULL, 0, NULL }
};

static PyModuleDef ccsds_moduledef = {
  PyModuleDef_HEAD_INIT,
  .m_name = "ccsds",
  .m_doc
  = "CCSDS 131.0-B TM Synchronization and Channel Coding — the literals the "
    "standard picked, beside the general layer rather than inside it.\n"
    "\n"
    "`asm_bits()` is the Attached Sync Marker as bits, which is what a "
    "receiver acquires on: pair it with `doppler.detection.SyncFinder` to "
    "find where a CADU starts in a bit stream. The standard's *transforms* "
    "are not here and are not coming here — describe a CADU with "
    "`doppler.wfm.FrameDesc` and the outer code, the randomiser and the inner "
    "code run through the general assembler.\n"
    "\n"
    "So the rule for this module is narrow: a literal a mission copies out of "
    "the\n"
    "Blue Book belongs here; a transform does not.\n"
    "\n"
    "It also carries the CCSDS 415.1-B-1 specification point the async DSSS\n"
    "receiver is specified for: `ccsds415_point()` is its numbers at a "
    "carrier and\n"
    "a capture rate, as one record read from `doppler/ccsds/ccsds_415.h`, "
    "and\n"
    "`doppler.dsss.Ccsds415Receiver` is the receiver built there. The "
    "receiver's\n"
    "runs at this point are "
    "`docs/design/async-dsss-receiver-measurements.md`;\n"
    "its certification record holds its limits at this point, in an 11 MSa/s\n"
    "capture (`docs/design/async-dsss-receiver.md` §1, The specification, "
    "whose\n"
    "paragraph on what the certification covers lists them).\n"
    "\n"
    "The marker is also the only thing in a CADU that can report a "
    "180-degree\n"
    "carrier ambiguity. It is not randomised (131.0-B 10.4: \"The ASM was "
    "not\n"
    "randomized and is not derandomized\"), so it reads the same in every "
    "frame\n"
    "and in exactly one polarity, while everything else in the frame can be\n"
    "complemented and still pass: Reed-Solomon is linear and the all-ones "
    "vector\n"
    "is itself a codeword, so a global flip lands on another codeword.\n"
    "`SyncFinder`'s `inverted` is what sees it.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> from doppler.ccsds import asm_bits\n"
    ">>> b = asm_bits()\n"
    ">>> int(\"\".join(map(str, b.tolist())), 2) == 0x1ACFFC1D\n"
    "True\n"
    "\n"
    "It is what a receiver acquires on:\n"
    "\n"
    ">>> import numpy as np\n"
    ">>> from doppler.detection import SyncFinder\n"
    ">>> stream = np.random.default_rng(1220).integers(0, 2, 500, "
    "dtype=np.uint8)\n"
    ">>> stream[173 : 173 + b.size] = b\n"
    ">>> f = SyncFinder(np.asarray(b))\n"
    ">>> hit = f.find(stream, max_errors=f.max_errors_for(96, pfa=1e-3))\n"
    ">>> (hit.found, hit.offset, hit.inverted)\n"
    "(1, 173, 0)\n",
  .m_size    = -1,
  .m_methods = ccsds_module_methods,
};

PyMODINIT_FUNC
PyInit_ccsds (void)
{
  import_array ();
  if (!_jm_fnrec_ccsds415_scene_type)
    {
      _jm_fnrec_ccsds415_scene_type
          = PyStructSequence_NewType (&_jm_fnrec_ccsds415_scene_desc);
      if (!_jm_fnrec_ccsds415_scene_type)
        return NULL;
    }
  if (!_jm_fnrec_ccsds415_point_type)
    {
      _jm_fnrec_ccsds415_point_type
          = PyStructSequence_NewType (&_jm_fnrec_ccsds415_point_desc);
      if (!_jm_fnrec_ccsds415_point_type)
        return NULL;
    }
  PyObject *m = PyModule_Create (&ccsds_moduledef);
  if (!m)
    return NULL;
  if (PyModule_AddObject (m, "Ccsds415Scene",
                          (PyObject *)_jm_fnrec_ccsds415_scene_type)
      < 0)
    {
      Py_DECREF (_jm_fnrec_ccsds415_scene_type);
      Py_DECREF (m);
      return NULL;
    }
  if (PyModule_AddObject (m, "Ccsds415Point",
                          (PyObject *)_jm_fnrec_ccsds415_point_type)
      < 0)
    {
      Py_DECREF (_jm_fnrec_ccsds415_point_type);
      Py_DECREF (m);
      return NULL;
    }
  return m;
}
