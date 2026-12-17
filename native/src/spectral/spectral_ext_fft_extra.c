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

/* ── execute_many: many sequences along one axis of a 2-D array ────────
 *
 * Hand-written for the same reason as the integer executes: the manifest
 * cannot declare an axis argument or an input taken at its own strides
 * (jm 0.142.0; just-makeit#3076).  The C kernel addresses elements, so the
 * binding passes numpy's byte strides through as element strides, a
 * negative one included; a view whose stride is not a whole number of
 * elements is copied first.  An out= is written in place, never through a
 * converted copy (gh-604): it must already be the right dtype, shape and
 * element-aligned strides, and must not overlap the input or the weights.
 */

/* [lo, hi) of the bytes an array's elements can occupy. */
static void
fft_many_extent (PyArrayObject *a, char **lo, char **hi)
{
  char    *b = PyArray_BYTES (a);
  npy_intp s = PyArray_ITEMSIZE (a);
  char    *l = b, *h = b + s;
  for (int d = 0; d < PyArray_NDIM (a); d++)
    {
      npy_intp span = (PyArray_DIM (a, d) - 1) * PyArray_STRIDE (a, d);
      if (PyArray_DIM (a, d) == 0)
        span = 0;
      if (span < 0)
        l += span;
      else
        h += span;
    }
  *lo = l;
  *hi = h;
}

static int
fft_many_overlap (PyArrayObject *a, PyArrayObject *b)
{
  char *al, *ah, *bl, *bh;
  if (!b || PyArray_SIZE (a) == 0 || PyArray_SIZE (b) == 0)
    return 0;
  fft_many_extent (a, &al, &ah);
  fft_many_extent (b, &bl, &bh);
  return al < bh && bl < ah;
}

/* True when every stride is a whole number of elements. */
static int
fft_many_strides_ok (PyArrayObject *a)
{
  for (int d = 0; d < PyArray_NDIM (a); d++)
    if (PyArray_STRIDE (a, d) % (npy_intp)PyArray_ITEMSIZE (a))
      return 0;
  return 1;
}

static PyObject *
FFTObj_execute_many (FFTObject *self, PyObject *args, PyObject *kw, int is64)
{
  static char *kwlist[] = { "x", "axis", "weights", "out", NULL };
  const char  *name     = is64 ? "execute_many_cf64" : "execute_many_cf32";
  const int    typ      = is64 ? NPY_COMPLEX128 : NPY_COMPLEX64;
  PyObject    *x_obj = NULL, *w_obj = Py_None, *out_obj = Py_None;
  int          axis = -1;
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      return NULL;
    }
  if (!PyArg_ParseTupleAndKeywords (args, kw, "O|iOO", kwlist, &x_obj, &axis,
                                    &w_obj, &out_obj))
    return NULL;
  /* The input as it is when it already is complex of the right width and
     aligned: a strided view stays a view.  Anything else is converted. */
  PyArrayObject *x
      = (PyArrayObject *)PyArray_FROM_OTF (x_obj, typ, NPY_ARRAY_ALIGNED);
  PyArrayObject *w = NULL, *out = NULL;
  PyObject      *ret = NULL;
  if (!x)
    return NULL;
  if (PyArray_NDIM (x) != 2)
    {
      PyErr_Format (PyExc_ValueError, "%s takes a 2-D array, got %d-D", name,
                    PyArray_NDIM (x));
      goto done;
    }
  if (axis < -2 || axis > 1)
    {
      PyErr_Format (PyExc_ValueError, "%s: axis %d is not 0, 1, -1 or -2",
                    name, axis);
      goto done;
    }
  if (!fft_many_strides_ok (x))
    {
      PyArrayObject *c = (PyArrayObject *)PyArray_NewCopy (x, NPY_CORDER);
      if (!c)
        goto done;
      Py_DECREF (x);
      x = c;
    }
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      goto done;
    }
  const int      ax = axis < 0 ? axis + 2 : axis, other = 1 - ax;
  const size_t   n = self->handle->n, es = PyArray_ITEMSIZE (x);
  const npy_intp len = PyArray_DIM (x, ax), count = PyArray_DIM (x, other);
  if (len < 1 || (size_t)len > n)
    {
      PyErr_Format (PyExc_ValueError,
                    "%s: axis %d holds %zd samples; a sequence is 1 to "
                    "FFT.n = %zu samples, zero-padded to n",
                    name, axis, (Py_ssize_t)len, n);
      goto done;
    }
  if (w_obj != Py_None)
    {
      w = (PyArrayObject *)PyArray_FROM_OTF (w_obj, typ, NPY_ARRAY_IN_ARRAY);
      if (!w)
        goto done;
      if (PyArray_NDIM (w) != 1 || PyArray_DIM (w, 0) != len)
        {
          PyErr_Format (PyExc_ValueError,
                        "%s: weights must be 1-D with one weight a sample "
                        "(%zd), got shape of %d dimension(s), size %zd",
                        name, (Py_ssize_t)len, PyArray_NDIM (w),
                        (Py_ssize_t)PyArray_SIZE (w));
          goto done;
        }
    }
  npy_intp shape[2];
  shape[ax]    = (npy_intp)n;
  shape[other] = count;
  if (out_obj == Py_None)
    {
      out = (PyArrayObject *)PyArray_SimpleNew (2, shape, typ);
      if (!out)
        goto done;
    }
  else
    {
      if (!PyArray_Check (out_obj)
          || PyArray_TYPE ((PyArrayObject *)out_obj) != typ
          || PyArray_NDIM ((PyArrayObject *)out_obj) != 2
          || PyArray_DIM ((PyArrayObject *)out_obj, ax) != shape[ax]
          || PyArray_DIM ((PyArrayObject *)out_obj, other) != count)
        {
          PyErr_Format (PyExc_ValueError,
                        "%s: out must be a %s array of shape (%zd, %zd)", name,
                        is64 ? "complex128" : "complex64",
                        (Py_ssize_t)shape[0], (Py_ssize_t)shape[1]);
          goto done;
        }
      out = (PyArrayObject *)out_obj;
      Py_INCREF (out);
      if (PyArray_FailUnlessWriteable (out, "out") < 0)
        goto done;
      if (!PyArray_ISALIGNED (out) || !fft_many_strides_ok (out)
          || (PyArray_STRIDE (out, ax) == 0 && shape[ax] > 1)
          || (PyArray_STRIDE (out, other) == 0 && count > 1))
        {
          PyErr_Format (PyExc_ValueError,
                        "%s: out must be aligned, with strides a non-zero "
                        "whole number of elements",
                        name);
          goto done;
        }
      if (fft_many_overlap (out, x) || fft_many_overlap (out, w))
        {
          PyErr_Format (PyExc_ValueError,
                        "%s: out must not overlap x or weights", name);
          goto done;
        }
    }
  if (count == 0)
    {
      ret = (PyObject *)out;
      out = NULL;
      goto done;
    }
  const ptrdiff_t is  = PyArray_STRIDE (x, ax) / (npy_intp)es;
  const ptrdiff_t id  = PyArray_STRIDE (x, other) / (npy_intp)es;
  const ptrdiff_t os  = PyArray_STRIDE (out, ax) / (npy_intp)es;
  const ptrdiff_t od  = PyArray_STRIDE (out, other) / (npy_intp)es;
  const void     *xin = PyArray_DATA (x);
  const void     *win = w ? PyArray_DATA (w) : NULL;
  void           *dst = PyArray_DATA (out);
  size_t          got;
  /* Re-checked: the conversions above can run Python code, and with it
     another thread's close(). */
  if (!self->handle)
    {
      PyErr_SetString (PyExc_RuntimeError, "destroyed");
      goto done;
    }
  void *_jm_h = self->handle;
  jm_inflight_enter (&self->_jm_inflight);
  Py_BEGIN_ALLOW_THREADS
    got = is64 ? dp_fft_execute_many_cf64 (
                     _jm_h, (const double _Complex *)xin, (size_t)len,
                     (size_t)count, is, id, (const double _Complex *)win,
                     (double _Complex *)dst, os, od, (size_t)count * n)
               : dp_fft_execute_many_cf32 (
                     _jm_h, (const float _Complex *)xin, (size_t)len,
                     (size_t)count, is, id, (const float _Complex *)win,
                     (float _Complex *)dst, os, od, (size_t)count * n);
  Py_END_ALLOW_THREADS
  jm_inflight_leave (&self->_jm_inflight);
  if (got == SIZE_MAX)
    {
      /* Every geometry the kernel refuses was refused above; this is the
         backstop, with nothing written. */
      PyErr_Format (PyExc_ValueError, "%s: the geometry was refused", name);
      goto done;
    }
  ret = (PyObject *)out;
  out = NULL;
done:
  Py_XDECREF (x);
  Py_XDECREF (w);
  Py_XDECREF (out);
  return ret;
}

static PyObject *
FFTObj_execute_many_cf32 (PyObject *self, PyObject *args, PyObject *kw)
{
  return FFTObj_execute_many ((FFTObject *)self, args, kw, 0);
}

static PyObject *
FFTObj_execute_many_cf64 (PyObject *self, PyObject *args, PyObject *kw)
{
  return FFTObj_execute_many ((FFTObject *)self, args, kw, 1);
}
