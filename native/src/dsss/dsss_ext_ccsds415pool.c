/* jm:generated dsss_ext_ccsds415pool.c */
/*
 * dsss_ext_ccsds415pool.c — Ccsds415Pool type for the dsss module.
 *
 * Included by dsss_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in dsss_ext_ccsds415pool_extra.c.
 * Do NOT compile this file directly — only dsss_ext.c is compiled.
 */
/* ======================================================== */
/* Ccsds415PoolObject — wraps dp_async_dsss_pool_state_t *       */
/* ======================================================== */

#include "doppler/async_dsss_pool/async_dsss_pool_core.h"

typedef struct
{
  PyObject_HEAD dp_async_dsss_pool_state_t *handle;
  jm_inflight_t _jm_inflight; /* gh-2272: GIL-free calls running */
  PyObject     *_jm_retain_set_telemetry_tlm; /* keeps tlm's owner alive */
  PyObject     *_frame_owner;
} Ccsds415PoolObject;

static void
Ccsds415PoolObj_dealloc (Ccsds415PoolObject *self)
{
  if (self->handle)
    dp_async_dsss_pool_destroy (self->handle);
  jm_inflight_free (&self->_jm_inflight);
  Py_XDECREF (self->_jm_retain_set_telemetry_tlm);
  Py_XDECREF (self->_frame_owner);
  Py_TYPE (self)->tp_free ((PyObject *)self);
}

static PyObject *
Ccsds415PoolObj_new (PyTypeObject *type, PyObject *args, PyObject *kwds)
{
  /* tp_new allocates only; __init__ reads the arguments. */
  (void)args;
  (void)kwds;
  Ccsds415PoolObject *self = (Ccsds415PoolObject *)type->tp_alloc (type, 0);
  if (self)
    self->handle = NULL;
  return (PyObject *)self;
}

static int
Ccsds415PoolObj_init (Ccsds415PoolObject *self, PyObject *args, PyObject *kwds)
{
  static char *kwlist[]
      = { "code",    "n_receivers", "carrier_freq_hz", "fade_hold_s",
          "threads", "refine",      "sample_rate",     "symbol_rate",
          "frame",   "max_errors",  "target_errors",   "conf",
          NULL };
  PyObject          *code_obj          = NULL;
  PyObject          *n_receivers_obj   = NULL;
  unsigned long long n_receivers_raw   = 3;
  double             carrier_freq_hz   = DP_CCSDS_415_FC_LO;
  double             fade_hold_s       = DP_CCSDS_415_FADE_HOLD_S;
  int                threads           = 0;
  int                refine_raw        = true;
  double             sample_rate       = DP_CCSDS_415_FS;
  double             symbol_rate       = DP_CCSDS_415_SYM_TEST;
  PyObject          *frame_obj         = NULL;
  int                max_errors        = -1;
  PyObject          *target_errors_obj = NULL;
  unsigned long long target_errors_raw = DP_BER_TARGET_ERRORS;
  double             conf              = DP_BER_CONF;

  if (!PyArg_ParseTupleAndKeywords (
          args, kwds, "O|OddipddOiOd", kwlist, &code_obj, &n_receivers_obj,
          &carrier_freq_hz, &fade_hold_s, &threads, &refine_raw, &sample_rate,
          &symbol_rate, &frame_obj, &max_errors, &target_errors_obj, &conf))
    return -1;
  if (n_receivers_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (n_receivers_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      n_receivers_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((n_receivers_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || n_receivers_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "n_receivers: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t                     n_receivers = (size_t)n_receivers_raw;
  bool                       refine      = (int)refine_raw;
  const dp_wfm_frame_desc_t *frame       = NULL;
  if (!frame_obj)
    {
      frame = dp_ccsds_415_frame_default ();
    }
  else if (frame_obj != Py_None)
    {
      PyObject *frame_cap = frame_obj;
      Py_INCREF (frame_cap);
      if (!PyCapsule_CheckExact (frame_cap))
        {
          Py_DECREF (frame_cap);
          frame_cap = PyObject_GetAttrString (frame_obj, "_capsule");
          if (!frame_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return -1;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "frame must be the doppler.wfm.frame_desc capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (frame_obj)->tp_name);
              return -1;
            }
        }
      frame = (const dp_wfm_frame_desc_t *)PyCapsule_GetPointer (
          frame_cap, "doppler.wfm.frame_desc");
      Py_DECREF (frame_cap);
      if (!frame)
        return -1;
    }
  Py_XINCREF (frame_obj);
  Py_XSETREF (self->_frame_owner, frame_obj);
  if (target_errors_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (target_errors_obj);
      if (_ix == NULL)
        {
          return -1;
        }
      target_errors_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((target_errors_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || target_errors_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (
              PyExc_OverflowError,
              "target_errors: %S is out of range for size_t [0, %llu]", _ix,
              (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return -1;
        }
      Py_DECREF (_ix);
    }
  size_t         target_errors = (size_t)target_errors_raw;
  const char    *_why          = NULL;
  PyArrayObject *code_arr
      = jm_array_arg (code_obj, NPY_UINT8, NPY_ARRAY_C_CONTIGUOUS, "code");
  if (!code_arr)
    {
      return -1;
    }
  size_t code_len = (size_t)PyArray_SIZE (code_arr);
  self->handle    = dp_async_dsss_pool_create_ccsds415 (
      (const uint8_t *)PyArray_DATA (code_arr), code_len, n_receivers,
      carrier_freq_hz, fade_hold_s, threads, refine, sample_rate, symbol_rate,
      frame, max_errors, target_errors, conf, &_why);
  Py_DECREF (code_arr);
  if (!self->handle)
    {
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError,
                         "Ccsds415Pool: refused (dp_ccsds_415_rx or the "
                         "pool names the cause)");
      return -1;
    }
  return 0;
}

static PyObject *
Ccsds415PoolObj_push (Ccsds415PoolObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "x", NULL };
  PyObject    *x_obj     = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &x_obj))
    return NULL;
  PyArrayObject *x_arr
      = jm_array_arg (x_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS, "x");
  if (!x_arr)
    {
      return NULL;
    }
  const float _Complex *x     = (const float _Complex *)PyArray_DATA (x_arr);
  size_t                x_len = (size_t)PyArray_SIZE (x_arr);
  if (!self->handle)
    {
      Py_DECREF (x_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  /* nogil: GIL released across the pure-C kernel. Two calls on
   * one object may run at once only if its kernel allows it; a
   * teardown waits for a running call (gh-2272). */
  size_t y;
  void  *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    y = dp_async_dsss_pool_push (_jm_h, x, x_len);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  Py_DECREF (x_arr);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyStructSequence_Field Ccsds415PoolObj_status_fields[] = {
  { "state", "DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is." },
  { "doppler_hz", "Where the emitter is NOW: the carrier loop's estimate, Hz "
                  "(the seed while refining, 0 while searching, frozen where "
                  "it was when lost). Only as good as `locked`: with the "
                  "carrier unlocked, the loop free-runs and this wanders." },
  { "chip_phase",
    "Code phase, chips, at the sample after the last one fed: the live Dll's, "
    "carried over the partial period the chain holds; while refining, the "
    "seed's advanced by the clock dilation since (what the hand-over starts "
    "from), so a refining receiver's signal can be excluded too." },
  { "code_rate",
    "The Dll's code rate, chips per nominal chip (~1.0 at lock), without the "
    "carrier aid; a coasting Dll's is its held rate." },
  { "cn0_dbhz_est", "C/N0 estimate, dB-Hz (the seed's)." },
  { "code_locked", "Presence flag: the Dll's lock detector." },
  { "locked",
    "A guide to how reliable the delivered symbols are. It has latency: those "
    "after it rises are deemed reliable, some before it may be as well, and "
    "some just before it falls may not be. Tracking, with `code_locked`, "
    "`carrier_locked`, `demod_carrier_locked`, `symbol_locked` and "
    "`sync_locked` all up. It says so of a signal at or above `cn0_dbhz`; a "
    "weaker one can decode with this at 0. With a frame that opens with a "
    "gap, take the bits once `polarity_known` is up as well, or take "
    "frames(), which needs neither." },
  { "symbol_locked", "The symbol detector alone, on `lock_metric`: what the "
                     "release and the coast act on, with `code_locked`." },
  { "carrier_locked",
    "The pre-despread carrier loop's lock detector (the NDA tracker), "
    "dp_carrier_nda_get_locked(). 0 in a coast, where it gets no new look." },
  { "demod_carrier_locked",
    "The demodulator's carrier lock detector: the symbol lock by another "
    "name, its own carrier loop being off, dp_mpsk_receiver_get_locked(); 0 "
    "with no demodulator built." },
  { "sync_locked",
    "The demodulator's timing (sync) lock detector, "
    "dp_mpsk_receiver_get_sync_locked(), once the loop's rate has settled too "
    "(dp_ratesync_settle_rule()). Only a symbol that differs from the one "
    "before shows the rate, so on a signal that repeats one symbol from the "
    "start this stays 0, and `locked` with it. 0 with no demodulator built. "
    "With `symbol_locked`, `code_locked`, `carrier_locked` and "
    "`demod_carrier_locked`, the five flags the error-rate window opens on, "
    "each read as up only while `state` is tracking: the flags of a receiver "
    "searching or refining are not its link's (dp_ber_lock_all(); "
    "async-dsss-receiver.md, \"The error-rate window\"). It is the slowest of "
    "the five: at the 415.1 point and 4 dB it comes up 408 ms after the "
    "hand-over (the median; the longest of 80 draws took 892 ms). When the "
    "signal goes it falls with the coast, about 45 ms on, though its detector "
    "alone would take about 260 ms: in a coast the loop runs on noise, and "
    "the rate has to settle again on the signal that returns. Read `locked` "
    "or `symbol_locked` for a loss: about 30 ms, at worst 47 and 59 ms of 160 "
    "measured." },
  { "lock_metric", "cos(2*phi) over the symbols, drives `symbol_locked`." },
  { "lock_threshold", "`symbol_locked` declares strictly above this." },
  { "car_last_error", "Pre-despread loop's residual, rad (slope 1)." },
  { "mpsk_last_error", "Post-despread carrier residual, rad." },
  { "state_samples", "Input samples since `state` was entered." },
  { "both_down_samples",
    "Input samples both flags have been down without a break (the release "
    "clock); in lost it keeps counting -- samples since the flags dropped. "
    "With reacquire, the symbol lock flag's clock alone." },
  { "refused_hits",
    "Hits refused as seeds by the seed domain (a Doppler at or past fs/2), "
    "and seeds the refine declined because neither estimator found a signal, "
    "since create or reset. The search went on over each one's tail." },
  { "carrier_lock_n_noncoh",
    "The carrier lock's non-coherent count, the updates one decision sums "
    "(dp_async_dsss_receiver_get_carrier_lock_n_noncoh()): fixed at create." },
  { "polarity_known", "The symbols' sign is known, so they are not inverted: "
                      "dp_async_dsss_receiver_get_polarity_known(). `locked` "
                      "does not wait for it. Always 0 with the reference off "
                      "(dp_async_dsss_receiver_configure_reference())." },
  { NULL, NULL },
};
static PyStructSequence_Desc Ccsds415PoolObj_status_desc = {
  "doppler.dsss.PoolReceiverStatus",
  "One AsyncDsssPool receiver's status record, read after the controller's "
  "step: state (1 refining, 2 tracking, 3 idle, 4 lost; a pooled receiver "
  "never searches), the live estimates, the five lock flags, the two clocks "
  "in input samples, and whether the symbols' sign is known.",
  Ccsds415PoolObj_status_fields, 20
};
static PyTypeObject *Ccsds415PoolObj_status_type = NULL;

static PyObject *
Ccsds415PoolObj_status (Ccsds415PoolObject *self, PyObject *args,
                        PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &receiver_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (!Ccsds415PoolObj_status_type)
    {
      Ccsds415PoolObj_status_type
          = PyStructSequence_NewType (&Ccsds415PoolObj_status_desc);
      if (!Ccsds415PoolObj_status_type)
        {
          return NULL;
        }
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_async_dsss_receiver_status_t _r
      = dp_async_dsss_pool_status (self->handle, receiver);
  PyObject *_o = PyStructSequence_New (Ccsds415PoolObj_status_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyLong_FromLong ((long)_r.state));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.doppler_hz));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.chip_phase));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.code_rate));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.cn0_dbhz_est));
  PyStructSequence_SET_ITEM (_o, 5, PyLong_FromLong ((long)_r.code_locked));
  PyStructSequence_SET_ITEM (_o, 6, PyLong_FromLong ((long)_r.locked));
  PyStructSequence_SET_ITEM (_o, 7, PyLong_FromLong ((long)_r.symbol_locked));
  PyStructSequence_SET_ITEM (_o, 8, PyLong_FromLong ((long)_r.carrier_locked));
  PyStructSequence_SET_ITEM (_o, 9,
                             PyLong_FromLong ((long)_r.demod_carrier_locked));
  PyStructSequence_SET_ITEM (_o, 10, PyLong_FromLong ((long)_r.sync_locked));
  PyStructSequence_SET_ITEM (_o, 11, PyFloat_FromDouble (_r.lock_metric));
  PyStructSequence_SET_ITEM (_o, 12, PyFloat_FromDouble (_r.lock_threshold));
  PyStructSequence_SET_ITEM (_o, 13, PyFloat_FromDouble (_r.car_last_error));
  PyStructSequence_SET_ITEM (_o, 14, PyFloat_FromDouble (_r.mpsk_last_error));
  PyStructSequence_SET_ITEM (
      _o, 15,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.state_samples));
  PyStructSequence_SET_ITEM (
      _o, 16,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.both_down_samples));
  PyStructSequence_SET_ITEM (
      _o, 17,
      PyLong_FromUnsignedLongLong ((unsigned long long)_r.refused_hits));
  PyStructSequence_SET_ITEM (
      _o, 18,
      PyLong_FromUnsignedLongLong (
          (unsigned long long)_r.carrier_lock_n_noncoh));
  PyStructSequence_SET_ITEM (_o, 19,
                             PyLong_FromLong ((long)_r.polarity_known));
  return _o;
}

static PyObject *
Ccsds415PoolObj_symbols_max_out (Ccsds415PoolObject *self,
                                 PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_async_dsss_pool_symbols_max_out (self->handle));
}

static PyObject *
Ccsds415PoolObj_symbols (Ccsds415PoolObject *self, PyObject *args,
                         PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", "out", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  PyObject          *out_obj      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &receiver_obj,
                                    &out_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_COMPLEX64
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_COMPLEX64,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_pool_symbols_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_async_dsss_pool_symbols_max_out (self->handle)
                ? _omax
                : (dp_async_dsss_pool_symbols_max_out (self->handle));
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t n_out = dp_async_dsss_pool_symbols (
          self->handle, receiver, (float _Complex *)PyArray_DATA (out_arr),
          _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Ccsds415Pool.symbols: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_COMPLEX64,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_async_dsss_pool_symbols_max_out (self->handle);
  size_t _cap  = dp_async_dsss_pool_symbols_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "Ccsds415Pool.symbols: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t n_out
      = dp_async_dsss_pool_symbols (self->handle, receiver, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Ccsds415Pool.symbols: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
Ccsds415PoolObj_frames_max_out (Ccsds415PoolObject *self,
                                PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_async_dsss_pool_frames_max_out (self->handle));
}

static PyArray_Descr *Ccsds415PoolObj_frames_dtype = NULL;

/* The record's numpy dtype, built from the compiler's own layout:
   offsetof/sizeof, never numpy's packing rules, so a padded
   struct cannot silently read every row after the first from the
   wrong bytes. */
static PyArray_Descr *
Ccsds415PoolObj_frames_get_dtype (void)
{
  PyObject      *names = NULL, *formats = NULL;
  PyObject      *offsets = NULL, *spec = NULL;
  PyObject      *numpy = NULL, *record = NULL, *pair = NULL;
  PyArray_Descr *out = NULL;
  if (Ccsds415PoolObj_frames_dtype)
    {
      Py_INCREF (Ccsds415PoolObj_frames_dtype);
      return Ccsds415PoolObj_frames_dtype;
    }
  names = Py_BuildValue ("[ssssssssss]", "at", "n_bits", "data_bits",
                         "checked", "units", "ok", "corrected", "symbols",
                         "inverted", "passed");
  if (!names)
    goto done;
  formats = PyList_New (10);
  if (!formats)
    goto done;
  PyList_SET_ITEM (formats, 0, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 1, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 2, (PyObject *)PyArray_DescrFromType (NPY_UINT64));
  PyList_SET_ITEM (formats, 3, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 4, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 5, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 6, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 7, (PyObject *)PyArray_DescrFromType (NPY_UINT32));
  PyList_SET_ITEM (formats, 8, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  PyList_SET_ITEM (formats, 9, (PyObject *)PyArray_DescrFromType (NPY_UINT8));
  offsets = Py_BuildValue (
      "[nnnnnnnnnn]", (Py_ssize_t)offsetof (dp_frame_reader_row_t, at),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, n_bits),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, data_bits),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, checked),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, units),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, ok),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, corrected),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, symbols),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, inverted),
      (Py_ssize_t)offsetof (dp_frame_reader_row_t, passed));
  if (!offsets)
    goto done;
  spec = Py_BuildValue ("{s:O,s:O,s:O,s:n}", "names", names, "formats",
                        formats, "offsets", offsets, "itemsize",
                        (Py_ssize_t)sizeof (dp_frame_reader_row_t));
  if (!spec)
    goto done;
  /* numpy.record as the row type: rows[0].name reads a field as
     rows[0]["name"] does. The layout is unchanged. */
  numpy = PyImport_ImportModule ("numpy");
  if (!numpy)
    goto done;
  record = PyObject_GetAttrString (numpy, "record");
  if (!record)
    goto done;
  pair = PyTuple_Pack (2, record, spec);
  if (!pair)
    goto done;
  if (!PyArray_DescrConverter (pair, &out))
    out = NULL;
done:
  Py_XDECREF (pair);
  Py_XDECREF (record);
  Py_XDECREF (numpy);
  Py_XDECREF (names);
  Py_XDECREF (formats);
  Py_XDECREF (offsets);
  Py_XDECREF (spec);
  if (out)
    {
      Ccsds415PoolObj_frames_dtype = out;
      Py_INCREF (Ccsds415PoolObj_frames_dtype);
    }
  return out;
}

static PyObject *
Ccsds415PoolObj_frames (Ccsds415PoolObject *self, PyObject *args,
                        PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", "out", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  PyObject          *out_obj      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O|O", _kwlist, &receiver_obj,
                                    &out_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact record dtype AND C-contiguity. Compared with
       * EquivTypes against the generated descr: a structured array's type
       * num is NPY_VOID, so a scalar enum cannot say what layout is
       * wanted, and coercing to one would silently reinterpret the
       * caller's buffer. */
      {
        PyArray_Descr *_want = Ccsds415PoolObj_frames_get_dtype ();
        if (!_want)
          {
            return NULL;
          }
        if (!PyArray_Check (out_obj)
            || !PyArray_EquivTypes (PyArray_DESCR ((PyArrayObject *)out_obj),
                                    _want)
            || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
            || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
          {
            PyErr_Format (
                PyExc_TypeError,
                "out must be a writable, C-contiguous ndarray of"
                " dtype %R, not %R",
                _want,
                PyArray_Check (out_obj)
                    ? (PyObject *)PyArray_DESCR ((PyArrayObject *)out_obj)
                    : Py_None);
            Py_DECREF (_want);
            return NULL;
          }
        Py_DECREF (_want);
      }
      PyArrayObject *out_arr = (PyArrayObject *)out_obj;
      Py_INCREF (out_arr);
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_pool_frames_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_async_dsss_pool_frames_max_out (self->handle)
                ? _omax
                : (dp_async_dsss_pool_frames_max_out (self->handle));
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t n_out = dp_async_dsss_pool_frames (
          self->handle, receiver,
          (dp_frame_reader_row_t *)PyArray_DATA (out_arr), _cap);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (
              PyExc_RuntimeError,
              "Ccsds415Pool.frames: wrote %zu elements into a buffer of %zu",
              (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      npy_intp       _odim   = (npy_intp)n_out;
      PyArray_Descr *_vdescr = Ccsds415PoolObj_frames_get_dtype ();
      if (!_vdescr)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      PyObject *_oview
          = PyArray_NewFromDescr (&PyArray_Type, _vdescr, 1, &_odim, NULL,
                                  PyArray_DATA (out_arr), 0, NULL);
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_async_dsss_pool_frames_max_out (self->handle);
  size_t _cap  = dp_async_dsss_pool_frames_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (PyExc_OverflowError,
                    "Ccsds415Pool.frames: output of %zu elements is too large",
                    _adim_need);
      return NULL;
    }
  npy_intp       _adim  = (npy_intp)_adim_need;
  PyArray_Descr *_descr = Ccsds415PoolObj_frames_get_dtype ();
  if (!_descr)
    {
      return NULL;
    }
  PyObject *arr0 = PyArray_NewFromDescr (&PyArray_Type, _descr, 1, &_adim,
                                         NULL, NULL, 0, NULL);
  if (!arr0)
    {
      return NULL;
    }
  dp_frame_reader_row_t *_d0
      = (dp_frame_reader_row_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t n_out = dp_async_dsss_pool_frames (self->handle, receiver, _d0, _cap);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Ccsds415Pool.frames: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
Ccsds415PoolObj_frame_data_max_out (Ccsds415PoolObject *self,
                                    PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_async_dsss_pool_frame_data_max_out (self->handle));
}

static PyObject *
Ccsds415PoolObj_frame_data (Ccsds415PoolObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", "i", "out", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  PyObject          *i_obj        = NULL;
  unsigned long long i_raw        = 0ULL;
  PyObject          *out_obj      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO|O", _kwlist, &receiver_obj,
                                    &i_obj, &out_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (i_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (i_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      i_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((i_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || i_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "i: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t i = (size_t)i_raw;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT8
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_pool_frame_data_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_async_dsss_pool_frame_data_max_out (self->handle)
                ? _omax
                : (dp_async_dsss_pool_frame_data_max_out (self->handle));
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_async_dsss_pool_frame_data (
          self->handle, receiver, i, (uint8_t *)PyArray_DATA (out_arr), _cap,
          &_why);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "Ccsds415Pool.frame_data: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "frame_data failed");
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT8,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_async_dsss_pool_frame_data_max_out (self->handle);
  size_t _cap  = dp_async_dsss_pool_frame_data_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "Ccsds415Pool.frame_data: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t n_out = dp_async_dsss_pool_frame_data (self->handle, receiver, i, _d0,
                                                _cap, &_why);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Ccsds415Pool.frame_data: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "frame_data failed");
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
Ccsds415PoolObj_frame_bits_max_out (Ccsds415PoolObject *self,
                                    PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (
      dp_async_dsss_pool_frame_bits_max_out (self->handle));
}

static PyObject *
Ccsds415PoolObj_frame_bits (Ccsds415PoolObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", "i", "out", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  PyObject          *i_obj        = NULL;
  unsigned long long i_raw        = 0ULL;
  PyObject          *out_obj      = NULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "OO|O", _kwlist, &receiver_obj,
                                    &i_obj, &out_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (i_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (i_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      i_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((i_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || i_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "i: %S is out of range for size_t [0, %llu]", _ix,
                        (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t i = (size_t)i_raw;
  if (out_obj && out_obj != Py_None)
    {
      /* Require the exact dtype AND C-contiguity — either mismatch makes
       * the marshal write into a temp copy, not the caller's buffer. */
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != NPY_UINT8
          || !PyArray_IS_C_CONTIGUOUS ((PyArrayObject *)out_obj)
          || !PyArray_ISWRITEABLE ((PyArrayObject *)out_obj))
        {
          PyErr_SetString (PyExc_TypeError,
                           "out must be a writable, C-contiguous"
                           " ndarray of the output dtype");
          return NULL;
        }
      PyArrayObject *out_arr
          = jm_array_arg (out_obj, NPY_UINT8,
                          NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
      if (!out_arr)
        {
          return NULL;
        }
      size_t _cap = (size_t)PyArray_SIZE (out_arr);
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      size_t _omax = dp_async_dsss_pool_frame_bits_max_out (self->handle);
      size_t _min_cap
          = _omax > dp_async_dsss_pool_frame_bits_max_out (self->handle)
                ? _omax
                : (dp_async_dsss_pool_frame_bits_max_out (self->handle));
      if (_cap < _min_cap)
        {
          PyErr_Format (PyExc_ValueError, "out has %zu elements, need >= %zu",
                        _cap, _min_cap);
          Py_DECREF (out_arr);
          return NULL;
        }
      if (!self->handle)
        {
          Py_DECREF (out_arr);
          PyErr_SetString (PyExc_RuntimeError, "destroyed");
          return NULL;
        }
      const char *_why  = NULL;
      size_t      n_out = dp_async_dsss_pool_frame_bits (
          self->handle, receiver, i, (uint8_t *)PyArray_DATA (out_arr), _cap,
          &_why);
      if ((size_t)(n_out) > (size_t)(_cap))
        {
          Py_DECREF (out_arr);
          PyErr_Format (PyExc_RuntimeError,
                        "Ccsds415Pool.frame_bits: wrote %zu elements into a "
                        "buffer of %zu",
                        (size_t)(n_out), (size_t)(_cap));
          return NULL;
        }
      if (!n_out)
        {
          Py_DECREF (out_arr);
          if (_why)
            PyErr_SetString (PyExc_ValueError, _why);
          else
            PyErr_SetString (PyExc_ValueError, "frame_bits failed");
          return NULL;
        }
      npy_intp  _odim  = (npy_intp)n_out;
      PyObject *_oview = PyArray_SimpleNewFromData (1, &_odim, NPY_UINT8,
                                                    PyArray_DATA (out_arr));
      if (!_oview)
        {
          Py_DECREF (out_arr);
          return NULL;
        }
      if (PyArray_SetBaseObject ((PyArrayObject *)_oview, (PyObject *)out_arr)
          < 0)
        {
          Py_DECREF (out_arr);
          Py_DECREF (_oview);
          return NULL;
        }
      return _oview;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t _need = dp_async_dsss_pool_frame_bits_max_out (self->handle);
  size_t _cap  = dp_async_dsss_pool_frame_bits_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      PyErr_Format (
          PyExc_OverflowError,
          "Ccsds415Pool.frame_bits: output of %zu elements is too large",
          _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_UINT8);
  if (!arr0)
    {
      return NULL;
    }
  uint8_t *_d0 = (uint8_t *)PyArray_DATA ((PyArrayObject *)arr0);
  if (!self->handle)
    {
      Py_DECREF (arr0);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  const char *_why = NULL;
  size_t n_out = dp_async_dsss_pool_frame_bits (self->handle, receiver, i, _d0,
                                                _cap, &_why);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (
          PyExc_RuntimeError,
          "Ccsds415Pool.frame_bits: wrote %zu elements into a buffer of %zu",
          (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if (!n_out)
    {
      Py_DECREF (arr0);
      if (_why)
        PyErr_SetString (PyExc_ValueError, _why);
      else
        PyErr_SetString (PyExc_ValueError, "frame_bits failed");
      return NULL;
    }
  if ((size_t)n_out == _cap)
    {
      return arr0;
    }
  npy_intp     _odim = (npy_intp)n_out;
  PyArray_Dims _rs0  = { &_odim, 1 };
  PyObject *v0 = PyArray_Resize ((PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
  if (!v0)
    {
      Py_DECREF (arr0);
      return NULL;
    }
  Py_DECREF (v0);
  return arr0;
}

static PyObject *
Ccsds415PoolObj_end (Ccsds415PoolObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_async_dsss_pool_end (self->handle);
  Py_RETURN_NONE;
}

static PyStructSequence_Field Ccsds415PoolObj_fer_fields[] = {
  { "p_hat", "Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = "
             "1, 0 at r = 0, NAN when N = 0." },
  { "lo", "Lower confidence limit." },
  { "hi", "Upper confidence limit." },
  { "rel", "Relative standard error `1/sqrt(r)`." },
  { "conf", "Confidence level used." },
  { "errors", "`r`." },
  { "symbols", "`N` (or bits, for a BER)." },
  { NULL, NULL },
};
static PyStructSequence_Desc Ccsds415PoolObj_fer_desc
    = { "doppler.ber.RateInterval",
        "Error-rate point estimate with a Gamma/chi-square confidence "
        "interval. Assert on `lo`, never `p_hat`.",
        Ccsds415PoolObj_fer_fields, 7 };
static PyTypeObject *Ccsds415PoolObj_fer_type = NULL;

static PyObject *
Ccsds415PoolObj_fer (Ccsds415PoolObject *self, PyObject *args, PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &receiver_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (!Ccsds415PoolObj_fer_type)
    {
      Ccsds415PoolObj_fer_type
          = PyStructSequence_NewType (&Ccsds415PoolObj_fer_desc);
      if (!Ccsds415PoolObj_fer_type)
        {
          return NULL;
        }
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_rate_interval_t _r = dp_async_dsss_pool_fer (self->handle, receiver);
  PyObject          *_o = PyStructSequence_New (Ccsds415PoolObj_fer_type);
  if (!_o)
    return NULL;
  PyStructSequence_SET_ITEM (_o, 0, PyFloat_FromDouble (_r.p_hat));
  PyStructSequence_SET_ITEM (_o, 1, PyFloat_FromDouble (_r.lo));
  PyStructSequence_SET_ITEM (_o, 2, PyFloat_FromDouble (_r.hi));
  PyStructSequence_SET_ITEM (_o, 3, PyFloat_FromDouble (_r.rel));
  PyStructSequence_SET_ITEM (_o, 4, PyFloat_FromDouble (_r.conf));
  PyStructSequence_SET_ITEM (
      _o, 5, PyLong_FromUnsignedLongLong ((unsigned long long)_r.errors));
  PyStructSequence_SET_ITEM (
      _o, 6, PyLong_FromUnsignedLongLong ((unsigned long long)_r.symbols));
  return _o;
}

static PyObject *
Ccsds415PoolObj_good_frames (Ccsds415PoolObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &receiver_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t y = dp_async_dsss_pool_good_frames (self->handle, receiver);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
Ccsds415PoolObj_bad_frames (Ccsds415PoolObject *self, PyObject *args,
                            PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &receiver_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t y = dp_async_dsss_pool_bad_frames (self->handle, receiver);
  return PyLong_FromUnsignedLongLong ((unsigned long long)y);
}

static PyObject *
Ccsds415PoolObj_enough (Ccsds415PoolObject *self, PyObject *args,
                        PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char       *_kwlist[]    = { "receiver", NULL };
  PyObject          *receiver_obj = NULL;
  unsigned long long receiver_raw = 0ULL;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "O", _kwlist, &receiver_obj))
    return NULL;
  if (receiver_obj != NULL)
    {
      PyObject *_ix = PyNumber_Index (receiver_obj);
      if (_ix == NULL)
        {
          return NULL;
        }
      receiver_raw = PyLong_AsUnsignedLongLong (_ix);
      if ((receiver_raw == (unsigned long long)-1 && PyErr_Occurred ())
          || receiver_raw > (unsigned long long)SIZE_MAX)
        {
          PyErr_Format (PyExc_OverflowError,
                        "receiver: %S is out of range for size_t [0, %llu]",
                        _ix, (unsigned long long)SIZE_MAX);
          Py_DECREF (_ix);
          return NULL;
        }
      Py_DECREF (_ix);
    }
  size_t receiver = (size_t)receiver_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  int y = dp_async_dsss_pool_enough (self->handle, receiver);
  return PyLong_FromLong ((long)y);
}

static PyObject *
Ccsds415PoolObj_reset (Ccsds415PoolObject *self, PyObject *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  dp_async_dsss_pool_reset (self->handle);
  Py_RETURN_NONE;
}

static PyObject *
Ccsds415PoolObj_set_threads (Ccsds415PoolObject *self, PyObject *args,
                             PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "n", NULL };
  int          n         = 0;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "i", _kwlist, &n))
    return NULL;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  int _rc = dp_async_dsss_pool_set_threads (self->handle, n);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "threads refused: it must be >= 0 (0 = the online "
                    "cores), and 1 while a telemetry context is attached",
                    (long long)_rc);
      return NULL;
    }
  Py_RETURN_NONE;
}

static PyObject *
Ccsds415PoolObj_set_telemetry (Ccsds415PoolObject *self, PyObject *args,
                               PyObject *kwds)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  static char *_kwlist[] = { "tlm", "prefix", "decim", NULL };
  PyObject    *tlm_obj   = Py_None;
  const char  *prefix    = NULL;
  long long    decim_raw = 1;
  if (!PyArg_ParseTupleAndKeywords (args, kwds, "Os|L", _kwlist, &tlm_obj,
                                    &prefix, &decim_raw))
    return NULL;
  dp_tlm_t *tlm = NULL;
  if (tlm_obj != Py_None)
    {
      PyObject *tlm_cap = tlm_obj;
      Py_INCREF (tlm_cap);
      if (!PyCapsule_CheckExact (tlm_cap))
        {
          Py_DECREF (tlm_cap);
          tlm_cap = PyObject_GetAttrString (tlm_obj, "_capsule");
          if (!tlm_cap)
            {
              if (!PyErr_ExceptionMatches (PyExc_AttributeError))
                return NULL;
              PyErr_Clear ();
              PyErr_Format (PyExc_TypeError,
                            "tlm must be the doppler.telemetry.dp_tlm capsule"
                            " or an object exposing it as ._capsule,"
                            " not %s",
                            Py_TYPE (tlm_obj)->tp_name);
              return NULL;
            }
        }
      tlm = (dp_tlm_t *)PyCapsule_GetPointer (tlm_cap,
                                              "doppler.telemetry.dp_tlm");
      Py_DECREF (tlm_cap);
      if (!tlm)
        return NULL;
    }
  if (decim_raw < 0 || decim_raw > (long long)UINT32_MAX)
    {
      PyErr_Format (PyExc_OverflowError,
                    "decim: %lld is out of range for uint32_t [%lld, %lld]",
                    (long long)decim_raw, (long long)0, (long long)UINT32_MAX);
      return NULL;
    }
  uint32_t decim = (uint32_t)decim_raw;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  int _rc
      = dp_async_dsss_pool_set_telemetry (self->handle, tlm, prefix, decim);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "set_telemetry failed: the pool must run on one worker "
                    "(threads 1), decim must be >= 1, and every receiver's "
                    "names must fit the prefix and the context's table",
                    (long long)_rc);
      return NULL;
    }
  /* retain: the kernel keeps `tlm`, so this object keeps its owner
     until the next call replaces it or None detaches it. */
  if (tlm_obj != Py_None)
    Py_INCREF (tlm_obj);
  Py_XSETREF (self->_jm_retain_set_telemetry_tlm,
              tlm_obj != Py_None ? tlm_obj : NULL);
  Py_RETURN_NONE;
}

static PyObject *
Ccsds415PoolObj_state_bytes (Ccsds415PoolObject *self,
                             PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromSize_t (dp_async_dsss_pool_state_bytes (self->handle));
}

static PyObject *
Ccsds415PoolObj_get_state (Ccsds415PoolObject *self,
                           PyObject           *Py_UNUSED (ignored))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t    _n = dp_async_dsss_pool_state_bytes (self->handle);
  PyObject *_b = PyBytes_FromStringAndSize (NULL, (Py_ssize_t)_n);
  if (!_b)
    return NULL;
  dp_async_dsss_pool_get_state (self->handle, PyBytes_AS_STRING (_b));
  return _b;
}

static PyObject *
Ccsds415PoolObj_set_state (Ccsds415PoolObject *self, PyObject *arg)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!PyBytes_Check (arg))
    {
      PyErr_SetString (PyExc_TypeError, "set_state expects bytes");
      return NULL;
    }
  size_t _need = dp_async_dsss_pool_state_bytes (self->handle);
  if ((size_t)PyBytes_GET_SIZE (arg) != _need)
    {
      PyErr_Format (PyExc_ValueError,
                    "state blob size mismatch: got %zd bytes, this object"
                    " needs %zu; it was saved by another version or with"
                    " another configuration, or it is damaged",
                    PyBytes_GET_SIZE (arg), _need);
      return NULL;
    }
  if (dp_async_dsss_pool_set_state (self->handle, PyBytes_AS_STRING (arg))
      != 0)
    {
      PyErr_SetString (PyExc_ValueError, "set_state rejected the blob");
      return NULL;
    }
  Py_RETURN_NONE;
}
static PyObject *
Ccsds415Pool_getprop_threads (Ccsds415PoolObject *self,
                              void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)dp_async_dsss_pool_get_threads (self->handle));
}
static PyObject *
Ccsds415Pool_getprop_n_receivers (Ccsds415PoolObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->n_receivers);
}
static PyObject *
Ccsds415Pool_getprop_samples (Ccsds415PoolObject *self,
                              void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->samples);
}
static PyObject *
Ccsds415Pool_getprop_released_lost (Ccsds415PoolObject *self,
                                    void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->released_lost);
}
static PyObject *
Ccsds415Pool_getprop_released_duplicate (Ccsds415PoolObject *self,
                                         void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->released_duplicate);
}
static PyObject *
Ccsds415Pool_getprop_released_ghost (Ccsds415PoolObject *self,
                                     void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->released_ghost);
}
static PyObject *
Ccsds415Pool_getprop_coherent_bins (Ccsds415PoolObject *self,
                                    void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_pool_get_coherent_bins (self->handle));
}
static PyObject *
Ccsds415Pool_getprop_search_periods (Ccsds415PoolObject *self,
                                     void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)self->handle->search_periods);
}
static PyObject *
Ccsds415Pool_getprop_chip_rate (Ccsds415PoolObject *self,
                                void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->chip_rate));
}
static PyObject *
Ccsds415Pool_getprop_symbol_rate (Ccsds415PoolObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->symbol_rate));
}
static PyObject *
Ccsds415Pool_getprop_sample_rate (Ccsds415PoolObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->sample_rate));
}
static PyObject *
Ccsds415Pool_getprop_m (Ccsds415PoolObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)(self->handle->rx[0]->m));
}
static PyObject *
Ccsds415Pool_getprop_cn0_dbhz (Ccsds415PoolObject *self,
                               void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->cn0_dbhz));
}
static PyObject *
Ccsds415Pool_getprop_pfa (Ccsds415PoolObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->pfa));
}
static PyObject *
Ccsds415Pool_getprop_pd (Ccsds415PoolObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->pd));
}
static PyObject *
Ccsds415Pool_getprop_doppler_uncertainty (Ccsds415PoolObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      (self->handle->rx[0]->acq->search->doppler_uncertainty));
}
static PyObject *
Ccsds415Pool_getprop_segments (Ccsds415PoolObject *self,
                               void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->rx[0]->segments));
}
static PyObject *
Ccsds415Pool_getprop_sps (Ccsds415PoolObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->rx[0]->sps));
}
static PyObject *
Ccsds415Pool_getprop_differential (Ccsds415PoolObject *self,
                                   void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong ((long)(self->handle->rx[0]->differential));
}
static PyObject *
Ccsds415Pool_getprop_refine_max_error_db (Ccsds415PoolObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->refine_max_error_db));
}
static PyObject *
Ccsds415Pool_getprop_refine_samples_per_symbol (Ccsds415PoolObject *self,
                                                void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->rx[0]->refine_samples_per_symbol));
}
static PyObject *
Ccsds415Pool_getprop_refine_design_margin_db (Ccsds415PoolObject *self,
                                              void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->refine_design_margin_db));
}
static PyObject *
Ccsds415Pool_getprop_refine_n_fft (Ccsds415PoolObject *self,
                                   void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->rx[0]->refine_n_fft));
}
static PyObject *
Ccsds415Pool_getprop_refine_zero_pad (Ccsds415PoolObject *self,
                                      void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->rx[0]->refine_zero_pad));
}
static PyObject *
Ccsds415Pool_getprop_refine_sequential (Ccsds415PoolObject *self,
                                        void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)((self->handle->rx[0]->refine_sequential)));
}
static PyObject *
Ccsds415Pool_getprop_refine_max_n_blocks (Ccsds415PoolObject *self,
                                          void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)(self->handle->rx[0]->refine_max_n_blocks));
}
static PyObject *
Ccsds415Pool_getprop_carrier_freq_hz (Ccsds415PoolObject *self,
                                      void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->carrier_freq_hz));
}
static PyObject *
Ccsds415Pool_getprop_reacquire (Ccsds415PoolObject *self,
                                void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)((self->handle->rx[0]->reacquire)));
}
static PyObject *
Ccsds415Pool_getprop_doppler_rate (Ccsds415PoolObject *self,
                                   void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble ((self->handle->rx[0]->doppler_rate));
}
static PyObject *
Ccsds415Pool_getprop_refine (Ccsds415PoolObject *self,
                             void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyBool_FromLong ((long)((self->handle->rx[0]->refine)));
}
static PyObject *
Ccsds415Pool_getprop_fade_hold_s (Ccsds415PoolObject *self,
                                  void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (
      dp_async_dsss_pool_get_fade_hold_s (self->handle));
}
static int
Ccsds415Pool_setprop_fade_hold_s (Ccsds415PoolObject *self, PyObject *value,
                                  void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return -1;
    }
  double v = 0.0;
  if (!PyArg_Parse (value, "d", &v))
    return -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return -1;
    }
  int _rc = dp_async_dsss_pool_set_fade_hold_s (self->handle, v);
  if (_rc != 0)
    {
      PyErr_Format (PyExc_ValueError, "%s (rc=%lld)",
                    "fade_hold_s must be finite and >= 0, and at least one "
                    "sample long with reacquire on",
                    (long long)_rc);
      return -1;
    }
  return 0;
}
static PyObject *
Ccsds415Pool_getprop_max_errors (Ccsds415PoolObject *self,
                                 void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromLong (
      (long)dp_async_dsss_pool_get_max_errors (self->handle));
}
static PyObject *
Ccsds415Pool_getprop_target_errors (Ccsds415PoolObject *self,
                                    void               *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyLong_FromUnsignedLongLong (
      (unsigned long long)dp_async_dsss_pool_get_target_errors (self->handle));
}
static PyObject *
Ccsds415Pool_getprop_conf (Ccsds415PoolObject *self, void *Py_UNUSED (closure))
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  return PyFloat_FromDouble (dp_async_dsss_pool_get_conf (self->handle));
}

static PyGetSetDef Ccsds415Pool_getset[] = {
  { "threads", (getter)Ccsds415Pool_getprop_threads, NULL,
    "Workers push() steps the receivers on, the calling thread included: what "
    "set_threads() asked for, at most n_receivers + 1 (1 for one receiver), "
    "and the online cores for 0. Where a dwell of the search ends, the search "
    "uses the requested count instead.\n",
    NULL },
  { "n_receivers", (getter)Ccsds415Pool_getprop_n_receivers, NULL,
    "Receivers, fixed at create.\n", NULL },
  { "samples", (getter)Ccsds415Pool_getprop_samples, NULL,
    "Input samples pushed since create or reset: the pool's shared clock.\n",
    NULL },
  { "released_lost", (getter)Ccsds415Pool_getprop_released_lost, NULL,
    "Tracks that ended by the release rule, or by end().\n", NULL },
  { "released_duplicate", (getter)Ccsds415Pool_getprop_released_duplicate,
    NULL, "Duplicate holders it reset.\n", NULL },
  { "released_ghost", (getter)Ccsds415Pool_getprop_released_ghost, NULL,
    "Sidelobe ghosts it reset.\n", NULL },
  { "coherent_bins", (getter)Ccsds415Pool_getprop_coherent_bins, NULL,
    "The receivers' slow-time depth D, epochs per coherent block "
    "(dp_async_dsss_receiver_get_coherent_bins()); alike for all.\n",
    NULL },
  { "search_periods", (getter)Ccsds415Pool_getprop_search_periods, NULL,
    "Code periods the search was fed since create or reset: what one search "
    "cost.\n"
    "\n"
    "It advances only while a receiver is idle, because the search is fed "
    "then; with none idle it holds, so a pool whose receivers all hold a "
    "signal reads the same count push after push. It counts whole groups of "
    "periods (the controller steps a group at a time), and reset() sets it "
    "back to 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Ccsds415Pool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold\n"
    ">>> pool = Ccsds415Pool(np.asarray(Gold().generate(1023), np.uint8),\n"
    "...                     n_receivers=1, threads=1)\n"
    ">>> pool.search_periods\n"
    "0\n",
    NULL },
  { "chip_rate", (getter)Ccsds415Pool_getprop_chip_rate, NULL,
    "Chips a second the receiver was built for; worked out from the carrier "
    "where 0 was given.\n",
    NULL },
  { "symbol_rate", (getter)Ccsds415Pool_getprop_symbol_rate, NULL,
    "The constructor's `symbol_rate`.\n", NULL },
  { "sample_rate", (getter)Ccsds415Pool_getprop_sample_rate, NULL,
    "Samples a second it is fed; worked out where 0 was given.\n", NULL },
  { "m", (getter)Ccsds415Pool_getprop_m, NULL, "The constructor's `m`.\n",
    NULL },
  { "cn0_dbhz", (getter)Ccsds415Pool_getprop_cn0_dbhz, NULL,
    "Design C/N0, dB-Hz; worked out from symbol_rate where 0 was given.\n",
    NULL },
  { "pfa", (getter)Ccsds415Pool_getprop_pfa, NULL,
    "The constructor's `pfa`.\n", NULL },
  { "pd", (getter)Ccsds415Pool_getprop_pd, NULL, "The constructor's `pd`.\n",
    NULL },
  { "doppler_uncertainty", (getter)Ccsds415Pool_getprop_doppler_uncertainty,
    NULL, "The constructor's `doppler_uncertainty`.\n", NULL },
  { "segments", (getter)Ccsds415Pool_getprop_segments, NULL,
    "The constructor's `segments`.\n", NULL },
  { "sps", (getter)Ccsds415Pool_getprop_sps, NULL,
    "The constructor's `sps`.\n", NULL },
  { "differential", (getter)Ccsds415Pool_getprop_differential, NULL,
    "The constructor's `differential`.\n", NULL },
  { "refine_max_error_db", (getter)Ccsds415Pool_getprop_refine_max_error_db,
    NULL, "The constructor's `refine_max_error_db`.\n", NULL },
  { "refine_samples_per_symbol",
    (getter)Ccsds415Pool_getprop_refine_samples_per_symbol, NULL,
    "The constructor's `refine_samples_per_symbol`.\n", NULL },
  { "refine_design_margin_db",
    (getter)Ccsds415Pool_getprop_refine_design_margin_db, NULL,
    "The constructor's `refine_design_margin_db`.\n", NULL },
  { "refine_n_fft", (getter)Ccsds415Pool_getprop_refine_n_fft, NULL,
    "The constructor's `refine_n_fft`.\n", NULL },
  { "refine_zero_pad", (getter)Ccsds415Pool_getprop_refine_zero_pad, NULL,
    "The constructor's `refine_zero_pad`.\n", NULL },
  { "refine_sequential", (getter)Ccsds415Pool_getprop_refine_sequential, NULL,
    "The constructor's `refine_sequential`.\n", NULL },
  { "refine_max_n_blocks", (getter)Ccsds415Pool_getprop_refine_max_n_blocks,
    NULL, "The constructor's `refine_max_n_blocks`.\n", NULL },
  { "carrier_freq_hz", (getter)Ccsds415Pool_getprop_carrier_freq_hz, NULL,
    "The constructor's `carrier_freq_hz`.\n", NULL },
  { "reacquire", (getter)Ccsds415Pool_getprop_reacquire, NULL,
    "The constructor's `reacquire`.\n", NULL },
  { "doppler_rate", (getter)Ccsds415Pool_getprop_doppler_rate, NULL,
    "The constructor's `doppler_rate`.\n", NULL },
  { "refine", (getter)Ccsds415Pool_getprop_refine, NULL,
    "The constructor's `refine`.\n", NULL },
  { "fade_hold_s", (getter)Ccsds415Pool_getprop_fade_hold_s,
    (setter)Ccsds415Pool_setprop_fade_hold_s,
    "The hold time in force, seconds: `fade_hold_s`.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    On assignment, if ``dp_async_dsss_pool_set_fade_hold_s`` refuses\n"
    "    the value by returning non-zero. The exception message is\n"
    "    ``fade_hold_s must be finite and >= 0, and at least one sample long\n"
    "    with reacquire on``, with the return code appended.\n",
    NULL },
  { "max_errors", (getter)Ccsds415Pool_getprop_max_errors, NULL,
    "Wrong bits a frame's marker may have and still be found, the same for "
    "every receiver.\n",
    NULL },
  { "target_errors", (getter)Ccsds415Pool_getprop_target_errors, NULL,
    "Bad frames after which `enough` reads true.\n", NULL },
  { "conf", (getter)Ccsds415Pool_getprop_conf, NULL,
    "Confidence of fer()'s interval.\n", NULL },
  { NULL, NULL, NULL, NULL, NULL }
};

static PyObject *
Ccsds415PoolObj_destroy (Ccsds415PoolObject *self,
                         PyObject           *Py_UNUSED (ignored))
{
  if (self->handle)
    {
      void *_jm_st = self->handle;
      self->handle = NULL;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->handle = _jm_st;
          return NULL;
        }
      dp_async_dsss_pool_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyObject *
Ccsds415PoolObj_enter (Ccsds415PoolObject *self, PyObject *Py_UNUSED (ignored))
{
  Py_INCREF (self);
  return (PyObject *)self;
}

static PyObject *
Ccsds415PoolObj_exit (Ccsds415PoolObject *self, PyObject *args)
{
  (void)args;
  if (self->handle)
    {
      void *_jm_st = self->handle;
      self->handle = NULL;
      /* gh-2272: a GIL-free call may still be running on this
         object; new ones are refused from here, so wait for those. */
      if (jm_inflight_wait (&self->_jm_inflight) < 0)
        {
          self->handle = _jm_st;
          return NULL;
        }
      dp_async_dsss_pool_destroy (_jm_st);
    }
  Py_RETURN_NONE;
}

static PyMethodDef Ccsds415PoolObj_methods[] = {

  { "push", (PyCFunction)(void *)Ccsds415PoolObj_push,
    METH_VARARGS | METH_KEYWORDS,
    "push(x) -> int\n"
    "\n"
    "Step every receiver on one block, running the controller at every\n"
    "group of code periods it completes.\n"
    "\n"
    "Hands every whole group of DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN code\n"
    "periods it completes to the search and every receiver, one period a\n"
    "call (header steps 1 and 2), keeps each one's symbols for symbols(),\n"
    "and after each group releases the lost, resolves duplicates, releases\n"
    "ghosts, seeds the idle receivers and sets the search's levers (step 3).\n"
    "The samples past the last whole group are kept for the next push.\n"
    "Accepts any block size, and state carries across calls: the result is a\n"
    "function of the stream, not of its blocking.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "x : npt.NDArray[np.complex64]\n"
    "    Input cf32 samples.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The receivers holding a signal (refining or tracking) at the end of\n"
    "    the block.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,\n"
    "...                      symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                      doppler_uncertainty=500.0, threads=1, "
    "frame=None)\n"
    ">>> pool.push(np.zeros(2046, dtype=np.complex64))\n"
    "0\n" },
  { "status", (PyCFunction)(void *)Ccsds415PoolObj_status,
    METH_VARARGS | METH_KEYWORDS,
    "status(receiver) -> PoolReceiverStatus record (state, doppler_hz, "
    "chip_phase, code_rate, cn0_dbhz_est, code_locked, locked, symbol_locked, "
    "carrier_locked, demod_carrier_locked, sync_locked, lock_metric, "
    "lock_threshold, car_last_error, mpsk_last_error, state_samples, "
    "both_down_samples, refused_hits, carrier_lock_n_noncoh, polarity_known)\n"
    "\n"
    "Receiver receiver's status, now.\n"
    "\n"
    "dp_async_dsss_receiver_status() of that receiver, as of the last whole\n"
    "code period fed, after the controller's step on it: a receiver the\n"
    "controller released reads idle. A receiver past the pool returns a\n"
    "zeroed record with `state` DP_ASYNC_DSSS_POOL_NO_RECEIVER.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "PoolReceiverStatus\n"
    "    The status record.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,\n"
    "...                      symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                      doppler_uncertainty=500.0, threads=1, "
    "frame=None)\n"
    ">>> (pool.status(0).state, pool.status(2).state)  # 3 idle; 2 is past\n"
    "(3, -1)\n" },
  { "symbols", (PyCFunction)(void *)Ccsds415PoolObj_symbols,
    METH_VARARGS | METH_KEYWORDS,
    "symbols(receiver, out) -> ndarray\n"
    "\n"
    "The symbols receiver receiver emitted during the last push().\n"
    "\n"
    "Empty for a receiver that was idle, refining or lost throughout the\n"
    "push, and for a receiver past the pool. Tracking emits symbols whether\n"
    "or not they are a signal's (dp_async_dsss_receiver_steps()): read\n"
    "status().locked for that. A push replaces them, and set_state() and\n"
    "reset() clear them.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "out : npt.NDArray[np.complex64] | None\n"
    "    Output symbols.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.complex64]\n"
    "    Symbols written.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,\n"
    "...                      symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                      doppler_uncertainty=500.0, threads=1, "
    "frame=None)\n"
    ">>> _ = pool.push(np.zeros(2046, dtype=np.complex64))\n"
    ">>> pool.symbols(0).size                    # idle: nothing yet\n"
    "0\n" },
  { "symbols_max_out", (PyCFunction)Ccsds415PoolObj_symbols_max_out,
    METH_NOARGS,
    "symbols_max_out() -> int\n"
    "\n"
    "The most symbols symbols() can return: the largest count any\n"
    "receiver emitted during the last push().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The largest per-receiver symbol count from the last push(); 0\n"
    "    before the first push and after reset() or set_state().\n" },
  { "frames", (PyCFunction)(void *)Ccsds415PoolObj_frames,
    METH_VARARGS | METH_KEYWORDS,
    "frames(receiver, out) -> ndarray\n"
    "\n"
    "The good frames of one receiver that ended in the last push(), one\n"
    "row each.\n"
    "\n"
    "The rows are dp_async_dsss_receiver_frames()'s: `at` is the input\n"
    "sample the frame's marker begins at, counted from the first sample the\n"
    "pool was given, and alike for all receivers. A push replaces the rows,\n"
    "and set_state() and reset() clear them.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "out : npt.NDArray[Any] | None\n"
    "    Receives the rows.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[Any]\n"
    "    Rows written; 0 for a receiver past the pool and for a pool with no\n"
    "    frame.\n"
    "\n"
    "    One row per `dp_frame_reader_row_t` record, with fields:\n"
    "\n"
    "    at : int\n"
    "        the marker's first bit, counted from creation or reset()\n"
    "    n_bits : int\n"
    "        bits in the frame as described, the fields ahead of the marker "
    "included\n"
    "    data_bits : int\n"
    "        bits in its data field, 0 without one\n"
    "    checked : int\n"
    "        stages undone, as FrameCheck has it\n"
    "    units : int\n"
    "        checks made: one a CRC, one a codeword; 0 when nothing in the "
    "frame can be checked\n"
    "    ok : int\n"
    "        checks that came out good\n"
    "    corrected : int\n"
    "        codewords that needed and received repair\n"
    "    symbols : int\n"
    "        symbol errors repaired: margin being spent\n"
    "    inverted : int\n"
    "        the stream was complemented there\n"
    "    passed : int\n"
    "        1 when its check passed; 0 when it has none\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> f = pool.frames(0)\n"
    ">>> f[\"data_bits\"].tolist()\n"
    "[16, 16, 16]\n"
    ">>> np.round(np.diff(f[\"at\"]) * 3000 / fs).tolist()    # in symbols\n"
    "[491.0, 491.0]\n" },
  { "frames_max_out", (PyCFunction)Ccsds415PoolObj_frames_max_out, METH_NOARGS,
    "frames_max_out() -> int\n"
    "\n"
    "The most rows frames() can return: the largest count any receiver\n"
    "has for the last push().\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The number of rows.\n" },
  { "frame_data", (PyCFunction)(void *)Ccsds415PoolObj_frame_data,
    METH_VARARGS | METH_KEYWORDS,
    "frame_data(receiver, i, out) -> ndarray\n"
    "\n"
    "A frame's payload: the bits of its data field, decoded.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "i : int\n"
    "    The frame's row in dp_async_dsss_pool_frames().\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Receives the bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written, or 0 with why set: no such receiver, or what\n"
    "    dp_async_dsss_receiver_frame_data() refuses.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or ``frame_data\n"
    "    failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> [np.packbits(pool.frame_data(0, i)).tobytes() for i in range(3)]\n"
    "[b'CD', b'EF', b'GH']\n" },
  { "frame_data_max_out", (PyCFunction)Ccsds415PoolObj_frame_data_max_out,
    METH_NOARGS,
    "frame_data_max_out() -> int\n"
    "\n"
    "Room for the data of any frame of the last push(), in bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The length of the longest.\n" },
  { "frame_bits", (PyCFunction)(void *)Ccsds415PoolObj_frame_bits,
    METH_VARARGS | METH_KEYWORDS,
    "frame_bits(receiver, i, out) -> ndarray\n"
    "\n"
    "The whole frame, decoded, as dp_async_dsss_receiver_frame_bits()\n"
    "gives it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "i : int\n"
    "    The frame's row in dp_async_dsss_pool_frames().\n"
    "out : npt.NDArray[np.uint8] | None\n"
    "    Receives the bits, one per byte.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "NDArray[np.uint8]\n"
    "    Bits written, or 0 with why set: no such receiver, or what\n"
    "    dp_async_dsss_receiver_frame_bits() refuses.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call writes no output. Its return value is a count, so a\n"
    "    zero-length result is a REFUSAL rather than an empty answer. The\n"
    "    exception message is the reason the C call gives, or ``frame_bits\n"
    "    failed`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> frame.read_field(pool.frame_bits(0, 0), \"scid\")\n"
    "42\n" },
  { "frame_bits_max_out", (PyCFunction)Ccsds415PoolObj_frame_bits_max_out,
    METH_NOARGS,
    "frame_bits_max_out() -> int\n"
    "\n"
    "Room for any whole frame of the last push(), in bits.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The length of the longest.\n" },
  { "end", (PyCFunction)Ccsds415PoolObj_end, METH_NOARGS,
    "end() -> None\n"
    "\n"
    "The recording is over: bring out what is still inside, and make\n"
    "every receiver's good_frames(), bad_frames() and fer() final.\n"
    "\n"
    "dp_async_dsss_receiver_end() on each receiver that holds a signal,\n"
    "after the samples push() was still holding back. Read frames() once\n"
    "more after it. Every receiver is then free, and the counts go on;\n"
    "`released_lost` counts each signal this let go. What is pushed next is\n"
    "searched afresh, also when no receiver held a signal yet.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> n = int(4 * frame.nbits / 3000 * fs)      # four frames, no more\n"
    ">>> _ = pool.push(tx.steps(n))\n"
    ">>> len(pool.frames(0))\n"
    "2\n"
    ">>> pool.end()\n"
    ">>> np.packbits(pool.frame_data(0, 0)).tobytes()  # the last one\n"
    "b'GH'\n"
    ">>> pool.good_frames(0), pool.bad_frames(0)\n"
    "(3, 0)\n" },
  { "fer", (PyCFunction)(void *)Ccsds415PoolObj_fer,
    METH_VARARGS | METH_KEYWORDS,
    "fer(receiver) -> RateInterval record (p_hat, lo, hi, rel, conf, errors, "
    "symbols)\n"
    "\n"
    "One receiver's frame error rate, with its exact interval:\n"
    "dp_async_dsss_receiver_fer(), a lower limit.\n"
    "\n"
    "It runs from creation or the last reset() over every signal the\n"
    "receiver has held, through the pool's releases. While two receivers\n"
    "hold one signal, until the pool drops one, both count its frames.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "RateInterval\n"
    "    The rate with its interval; 0 to 1 while no frame was counted, and\n"
    "    for a receiver past the pool.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> r = pool.fer(0)\n"
    ">>> (r.errors, r.symbols)      # none bad of three\n"
    "(0, 3)\n" },
  { "good_frames", (PyCFunction)(void *)Ccsds415PoolObj_good_frames,
    METH_VARARGS | METH_KEYWORDS,
    "good_frames(receiver) -> int\n"
    "\n"
    "Frames one receiver gave out whose check passed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The count since creation or the last reset(); 0 for a receiver past\n"
    "    the pool.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> pool.good_frames(0)\n"
    "3\n" },
  { "bad_frames", (PyCFunction)(void *)Ccsds415PoolObj_bad_frames,
    METH_VARARGS | METH_KEYWORDS,
    "bad_frames(receiver) -> int\n"
    "\n"
    "Frames one receiver found whose check failed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    The count since creation or the last reset(); 0 for a receiver past\n"
    "    the pool.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> pool.bad_frames(0)\n"
    "0\n" },
  { "enough", (PyCFunction)(void *)Ccsds415PoolObj_enough,
    METH_VARARGS | METH_KEYWORDS,
    "enough(receiver) -> int\n"
    "\n"
    "Non-zero once one receiver has counted `target_errors` bad frames,\n"
    "enough for its fer() to be a good estimate.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "receiver : int\n"
    "    0 to n_receivers - 1.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    0 or 1; 0 for a receiver past the pool.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.ccsds import ccsds415_chip_rate\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Ccsds415Frame, Gold, Synth\n"
    ">>> code, frame = Gold().generate(1023), Ccsds415Frame(2)\n"
    ">>> fs = 2 * ccsds415_chip_rate(2.2e9)\n"
    ">>> data = np.unpackbits(np.frombuffer(b\"ABCDEFGH\", np.uint8))\n"
    ">>> tx = Synth(type=\"dsss\", fs=fs, sps=2, symbol_rate=3000.0,\n"
    "...            data_code=code, frame=frame, data=data)\n"
    ">>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)\n"
    ">>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes\n"
    ">>> pool.enough(0)          # it waits for 200 bad frames\n"
    "0\n" },
  { "reset", (PyCFunction)Ccsds415PoolObj_reset, METH_NOARGS,
    "reset() -> None\n"
    "\n"
    "Every receiver back to idle and the search to no exclusions; the\n"
    "clock, the release counts, the search's period count and the ghost\n"
    "history back to 0.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> pool = AsyncDsssPool(code, chip_rate=3.069e6, symbol_rate=2700.0,\n"
    "...                      sample_rate=6.138e6, doppler_uncertainty=500.0, "
    "threads=1,\n"
    "...                      frame=None)\n"
    ">>> _ = pool.push(np.zeros(2046, dtype=np.complex64))\n"
    ">>> pool.samples\n"
    "2046\n"
    ">>> pool.reset()\n"
    ">>> pool.samples\n"
    "0\n" },
  { "set_threads", (PyCFunction)(void *)Ccsds415PoolObj_set_threads,
    METH_VARARGS | METH_KEYWORDS,
    "set_threads(n) -> None\n"
    "\n"
    "Set the workers push() steps the receivers on.\n"
    "\n"
    "The receivers' results do not change with it (header step 2); only the\n"
    "time a push takes does. A mutator's value, so it travels in the state\n"
    "blob (#2022).\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n : int\n"
    "    1 = serial, 0 = the online cores. Beside the receivers at most\n"
    "    n_receivers + 1 run (1 for one receiver); where a dwell of the\n"
    "    search ends, the search uses the requested count.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``threads refused: it must be >= 0 (0 = the online cores), and 1\n"
    "    while a telemetry context is attached``, with the return code\n"
    "    appended (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,\n"
    "...                      symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                      doppler_uncertainty=500.0, frame=None)\n"
    ">>> pool.set_threads(1)\n"
    ">>> pool.threads\n"
    "1\n" },
  { "set_telemetry", (PyCFunction)(void *)Ccsds415PoolObj_set_telemetry,
    METH_VARARGS | METH_KEYWORDS,
    "set_telemetry(tlm, prefix, decim) -> None\n"
    "\n"
    "Attach (or detach) a telemetry context across every receiver.\n"
    "\n"
    "Receiver i reports under \"<prefix>.r<i>\" exactly as\n"
    "dp_async_dsss_receiver_set_telemetry() describes, on the one context. A\n"
    "context is single-producer, so this needs one producer: it is refused\n"
    "unless push() runs on one worker (get_threads() 1), and while a context\n"
    "is attached set_threads() refuses more. Parallel telemetry, one context\n"
    "per receiver, is doppler#2547.\n"
    "\n"
    "A record is on the pushed sample its event closed on, however the input\n"
    "is cut into pushes; dp_tlm_set_now() before a push names its first\n"
    "sample. What a push leaves over, less than a group of code periods,\n"
    "runs with the next push and keeps its samples: where a caller's numbers\n"
    "jump between the two, it counts as lying directly before the new push.\n"
    "\n"
    "Whole or nothing: every receiver's names must fit before any registers\n"
    "on tlm (they are first attached to a scratch context), and a refusal\n"
    "leaves the pool on its previous context, or detached. The attachment is\n"
    "a request kept on the pool, so a receiver the controller resets keeps\n"
    "reporting under the same names.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "tlm : object | None\n"
    "    Context to attach, or NULL to detach every receiver.\n"
    "prefix : str\n"
    "    Probe-name prefix; NULL means \"pool\".\n"
    "decim : int, default 1\n"
    "    Emit every decim-th event on each probe; >= 1.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If the C call returns a non-zero status. The exception message is\n"
    "    ``set_telemetry failed: the pool must run on one worker (threads\n"
    "    1), decim must be >= 1, and every receiver's names must fit the\n"
    "    prefix and the context's table``, with the return code appended\n"
    "    (gh-869).\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import AsyncDsssPool\n"
    ">>> from doppler.telemetry import Telemetry\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)\n"
    ">>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,\n"
    "...                      symbol_rate=2700.0, sample_rate=6.138e6,\n"
    "...                      doppler_uncertainty=500.0, threads=1, "
    "frame=None)\n"
    ">>> tlm = Telemetry(1 << 16)\n"
    ">>> pool.set_telemetry(tlm, \"pool\")\n"
    ">>> sorted(p for p in tlm.probe_names if p.endswith(\".state\"))\n"
    "['pool.r0.state', 'pool.r1.state']\n" },
  { "state_bytes", (PyCFunction)Ccsds415PoolObj_state_bytes, METH_NOARGS,
    "Size in bytes of this object's serialized state.\n"
    "\n"
    "The exact length `get_state` returns and `set_state` requires. It\n"
    "depends on how the object was constructed (state arrays are sized at\n"
    "construction), so read it from the instance rather than assuming a\n"
    "constant.\n"
    "\n"
    "Raises ``RuntimeError`` if the Ccsds415Pool has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "int\n"
    "    Byte length of one serialized state blob.\n" },
  { "get_state", (PyCFunction)Ccsds415PoolObj_get_state, METH_NOARGS,
    "Serialize this object's mutable state to bytes.\n"
    "\n"
    "Captures the state that evolves as the object runs, including any value\n"
    "a setter changed after construction, so a blob taken now and restored\n"
    "later resumes from this point. Construction parameters are not\n"
    "restored: restore into an object built the same way. A core may check\n"
    "some of them and refuse a blob built differently.\n"
    "\n"
    "The blob is opaque and always `state_bytes()` long. Its layout is an\n"
    "implementation detail of the C core and is not a stable format across\n"
    "builds.\n"
    "\n"
    "Raises ``RuntimeError`` if the Ccsds415Pool has already been destroyed.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "bytes\n"
    "    Opaque snapshot, `state_bytes()` bytes long.\n" },
  { "set_state", (PyCFunction)Ccsds415PoolObj_set_state, METH_O,
    "Restore mutable state from a `get_state()` blob.\n"
    "\n"
    "Overwrites the live state in place, including any value a setter\n"
    "changed after construction. Construction parameters are not restored:\n"
    "restore into an object built the same way. Length is validated against\n"
    "`state_bytes()` before the blob is handed to the C core, which may\n"
    "reject it too: a core may check some construction parameters and refuse\n"
    "a blob built differently.\n"
    "\n"
    "Raises ``TypeError`` if *blob* is not bytes, ``ValueError`` if its\n"
    "length differs from `state_bytes()` or the core rejects it, and\n"
    "``RuntimeError`` if the Ccsds415Pool has already been destroyed.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "blob : bytes\n"
    "    A `get_state()` blob from this type, exactly `state_bytes()` "
    "long.\n" },
  { "destroy", (PyCFunction)Ccsds415PoolObj_destroy, METH_NOARGS,
    "Release the underlying C resources immediately.\n"
    "\n"
    "Ordinarily unnecessary: the resources are freed when the object is\n"
    "garbage-collected. Call this to release them at a definite point\n"
    "instead, or use the object as a context manager, which calls it on\n"
    "exit.\n"
    "\n"
    "Idempotent: calling it again on an already-released object does\n"
    "nothing. Every other method raises ``RuntimeError`` once it has run.\n" },
  { "__enter__", (PyCFunction)Ccsds415PoolObj_enter, METH_NOARGS,
    "Enter a context manager, returning this object.\n"
    "\n"
    "Lets a Ccsds415Pool be used in a `with` statement so its C resources\n"
    "are released deterministically on exit rather than at collection time.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "Ccsds415Pool\n"
    "    This same object, not a copy.\n" },
  { "__exit__", (PyCFunction)Ccsds415PoolObj_exit, METH_VARARGS,
    "Exit a context manager, releasing the Ccsds415Pool.\n"
    "\n"
    "Equivalent to calling `destroy()`. Returns ``None``, so an exception\n"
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

static PyTypeObject Ccsds415PoolObjType = {
  PyVarObject_HEAD_INIT (NULL, 0).tp_name = "doppler.dsss.Ccsds415Pool",
  .tp_basicsize                           = sizeof (Ccsds415PoolObject),
  .tp_dealloc = (destructor)Ccsds415PoolObj_dealloc,
  .tp_flags   = Py_TPFLAGS_DEFAULT,
  .tp_doc
  = "Receive several satellites' CCSDS 415.1-B-1 links at once and read their "
    "frames, with only the settings that link leaves open. Each receiver is "
    "as Ccsds415Receiver builds one; the numbers are "
    "doppler/ccsds/ccsds_415.h's. Every method is AsyncDsssPool's.\n"
    "\n"
    "dp_async_dsss_pool_create() with the arguments dp_ccsds_415_rx() fills, "
    "as\n"
    "dp_async_dsss_receiver_create_ccsds415() reads them for one receiver, "
    "and\n"
    "like that receiver each of these finds its bits' sign in the frame's\n"
    "code-only window (dp_async_dsss_receiver_configure_reference()).\n"
    "status().polarity_known says when; until then its symbols may be "
    "inverted.\n"
    "A released receiver forgets the sign, so the next signal it takes "
    "starts\n"
    "without one.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "code : NDArray[np.uint8]\n"
    "    The mission's spreading code, one chip a byte (0/1): 1,023 chips.\n"
    "n_receivers : int, default 3\n"
    "    Receivers in the pool.\n"
    "carrier_freq_hz : float, default DP_CCSDS_415_FC_LO\n"
    "    The carrier, F_fwd, Hz: 2.2e9 to 2.8e9 at the point.\n"
    "fade_hold_s : float, default DP_CCSDS_415_FADE_HOLD_S\n"
    "    How long a receiver holds on when its signal disappears, in "
    "seconds:\n"
    "    0.3 by default. After that it lets go and is free for another "
    "signal. 0\n"
    "    never lets go.\n"
    "threads : int, default 0\n"
    "    Worker threads; 0 is the pool's own choice.\n"
    "refine : bool, default True\n"
    "    The refine stage on (true) or off.\n"
    "sample_rate : float, default DP_CCSDS_415_FS\n"
    "    The rate of the samples push() is fed, complex samples a second. "
    "The\n"
    "    error rate is measured at 11 MSa/s only.\n"
    "symbol_rate : float, default DP_CCSDS_415_SYM_TEST\n"
    "    Data symbols a second: 3,000, the rate the point is tested at, by\n"
    "    default. It sets the design C/N0, 4 dB of Es/N0 at this rate. With\n"
    "    refine on it takes about 1,450 to 3,100 at 2.2 GHz and 1,550 to "
    "3,950\n"
    "    at 2.8 GHz; without it the least is higher.\n"
    "frame : Any, default dp_ccsds_415_frame_default ()\n"
    "    What a frame of the signal looks like, a FrameDesc. The default is\n"
    "    Ccsds415Frame(), one period of the point. None reads no frames, and\n"
    "    leaves the symbols' sign unknown.\n"
    "max_errors : int, default -1\n"
    "    Leave it alone. Most wrong bits a frame's marker may have and still "
    "be\n"
    "    found; -1 works it out from the frame.\n"
    "target_errors : int, default DP_BER_TARGET_ERRORS\n"
    "    Leave it alone. Bad frames after which enough reads true.\n"
    "conf : float, default DP_BER_CONF\n"
    "    Leave it alone. Confidence of fer()'s interval.\n"
    "\n"
    "Raises\n"
    "------\n"
    "ValueError\n"
    "    If construction fails. The exception message is the reason the\n"
    "    constructor gives, or ``Ccsds415Pool: refused (dp_ccsds_415_rx or "
    "the\n"
    "    pool names the cause)`` when it gives none.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> import numpy as np\n"
    ">>> from doppler.dsss import Ccsds415Pool\n"
    ">>> from doppler.wfm import Gold\n"
    ">>> code = np.asarray(Gold().generate(1023), np.uint8)\n"
    ">>> pool = Ccsds415Pool(code, n_receivers=2, carrier_freq_hz=2.8e9)\n"
    ">>> pool.n_receivers\n"
    "2\n",
  .tp_methods = Ccsds415PoolObj_methods,
  .tp_getset  = Ccsds415Pool_getset,
  .tp_new     = Ccsds415PoolObj_new,
  .tp_init    = (initproc)Ccsds415PoolObj_init,
};
