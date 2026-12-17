/*
 * spectral_ext_fft_extra.c — the FFT methods jm cannot render.
 *
 * execute_ci16 / execute_ci8 take interleaved int16 / int8 I/Q, a shape the
 * manifest cannot declare (gh-428). jm owns the rest of the type
 * (spectral_ext_fft.c, fragment = "generated"); these are registered by the
 * `[[fft.extra_methods]]` rows in objects/fft.toml, which give each its
 * PyMethodDef row, prototype and .pyi member (gh-1997). This file is
 * included by the module aggregator AFTER the generated types, so
 * `FFTObject` is in scope; jm never writes it.
 *
 * Both release the GIL around the kernel in the form jm writes for a
 * `nogil` method, so a teardown waits for them through the same
 * jm_inflight counter (gh-2272).
 */

/* The one refusal message for the interleaved-integer path, whichever check
 * caught it.  It counts in the caller's unit -- int values, two to a complex
 * sample -- because "not FFT.n" is wrong by a factor of two for an array
 * that must hold 2 * FFT.n of them. */
static PyObject *
fft_int_length_error (size_t plan_n, int is8, Py_ssize_t n_vals)
{
  PyErr_Format (PyExc_ValueError,
                "execute_%s takes exactly one frame: 2 * FFT.n = %zu "
                "interleaved I/Q values, got %zd",
                is8 ? "ci8" : "ci16", 2 * plan_n, n_vals);
  return NULL;
}

/* Integer-IQ executes (ci16/ci8): interleaved int16/int8 I/Q in, CF32 out.
 * The int->float convert is folded into the FFT input read (no separate cvt
 * pass).  Hand-written: not manifest-declared (jm has no params shape for a
 * fused dtype-convert-on-read execute), so it must be re-added by hand after
 * any delete-and-regenerate of this fragment -- see
 * docs/dev/contributing/adding-a-module.md. The result is NumPy-owned (a fresh
 * array per call), matching the generated siblings above; the old
 * view-onto-a-reused-buffer form was the gh-219 UAF. */
static PyObject *
FFTObj_execute_int (FFTObject *self, PyObject *args, int is8)
{
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  PyObject *in_obj = NULL;
  if (!PyArg_ParseTuple (args, "O", &in_obj))
    return NULL;
  PyArrayObject *in_arr = (PyArrayObject *)PyArray_FROM_OTF (
      in_obj, is8 ? NPY_INT8 : NPY_INT16, NPY_ARRAY_C_CONTIGUOUS);
  if (!in_arr)
    return NULL;
  /* The conversion can run Python code, and with it another thread's
   * close(), so the handle is checked again. The plan length is read
   * now, with the GIL held: a close() during the GIL-free kernel below
   * clears the handle before it waits, so it is not read after. */
  if (!self->handle)
    {
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  size_t plan_n = self->handle->n;
  /* interleaved I/Q: 2 ints per complex sample.  An odd count is not
   * whole pairs, and halving it would round 2n+1 down to a valid frame and
   * silently drop the last value (#1933).  The kernel counts complex
   * samples, so it cannot see this; the binding refuses it here. */
  Py_ssize_t n_vals = PyArray_SIZE (in_arr);
  if (n_vals % 2)
    {
      Py_DECREF (in_arr);
      return fft_int_length_error (plan_n, is8, n_vals);
    }
  Py_ssize_t n     = n_vals / 2;
  size_t     _need = (size_t)n;
  size_t     _cap  = dp_fft_execute_cf32_max_out (self->handle);
  if (!_cap || _cap < _need)
    _cap = _need;
  size_t _adim_need = (size_t)(_cap);
  if (_adim_need > (size_t)NPY_MAX_INTP)
    {
      Py_DECREF (in_arr);
      PyErr_Format (PyExc_OverflowError,
                    "%s: output of %zu elements is too large",
                    is8 ? "FFT.execute_ci8" : "FFT.execute_ci16", _adim_need);
      return NULL;
    }
  npy_intp  _adim = (npy_intp)_adim_need;
  PyObject *arr0  = PyArray_SimpleNew (1, &_adim, NPY_COMPLEX64);
  if (!arr0)
    {
      Py_DECREF (in_arr);
      return NULL;
    }
  float _Complex *_d0 = (float _Complex *)PyArray_DATA ((PyArrayObject *)arr0);
  /* nogil: the same GIL release jm writes for the manifest-declared
   * executes, by hand because this overload has no manifest shape
   * (gh-428). One object per thread; a teardown waits (gh-2272). The
   * handle is re-checked because the array conversion above can run
   * Python code, and with it another thread's close(). */
  if (!self->handle)
    {
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  const void *_ng0 = PyArray_DATA (in_arr);
  size_t      n_out;
  void       *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    n_out = is8 ? dp_fft_execute_ci8 (_jm_h, (const int8_t *)_ng0, (size_t)n,
                                      _d0)
                : dp_fft_execute_ci16 (_jm_h, (const int16_t *)_ng0, (size_t)n,
                                       _d0);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (n_out == SIZE_MAX)
    {
      /* n_in != n: the kernel refused (#1925), nothing was written. */
      Py_DECREF (arr0);
      Py_DECREF (in_arr);
      return fft_int_length_error (plan_n, is8, n_vals);
    }
  Py_DECREF (in_arr);
  if ((size_t)(n_out) > (size_t)(_cap))
    {
      Py_DECREF (arr0);
      PyErr_Format (PyExc_RuntimeError,
                    "%s: wrote %zu elements into a buffer of %zu",
                    is8 ? "FFT.execute_ci8" : "FFT.execute_ci16",
                    (size_t)(n_out), (size_t)(_cap));
      return NULL;
    }
  if ((size_t)n_out == _cap)
    return arr0;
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
FFTObj_execute_ci16 (PyObject *self, PyObject *args)
{
  return FFTObj_execute_int ((FFTObject *)self, args, 0);
}

static PyObject *
FFTObj_execute_ci8 (PyObject *self, PyObject *args)
{
  return FFTObj_execute_int ((FFTObject *)self, args, 1);
}
