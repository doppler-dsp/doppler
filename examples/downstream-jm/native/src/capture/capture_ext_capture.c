/* jm:generated capture_ext_capture.c */
/*
 * capture_ext_capture.c — Capture type for the capture module.
 *
 * Included by capture_ext.c (the module aggregator).
 * jm regenerates this file on every apply; do not edit it.
 * Hand-written code belongs in capture_ext_capture_extra.c.
 * Do NOT compile this file directly — only capture_ext.c is compiled.
 */
/* ======================================================== */
/* CaptureObject — wraps capture_state_t *       */
/* ======================================================== */

#include "iqtools/capture/capture_core.h"

typedef struct {
    PyObject_HEAD
    capture_state_t *handle;
} CaptureObject;

static void
CaptureObj_dealloc(CaptureObject *self)
{
    if (self->handle)
        capture_destroy(self->handle);
    Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *
CaptureObj_new(PyTypeObject *type, PyObject *args, PyObject *kwds)
{
    /* tp_new allocates only; __init__ reads the arguments. */
    (void)args;
    (void)kwds;
    CaptureObject *self = (CaptureObject *)type->tp_alloc(type, 0);
    if (self)
        self->handle = NULL;
    return (PyObject *)self;
}

static int
CaptureObj_init(CaptureObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    PyObject *path = NULL;  /* fspath -> bytes */

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&", kwlist,
                                     PyUnicode_FSConverter, &path))
    {
        Py_XDECREF(path);
        return -1;
    }
    self->handle = capture_create(PyBytes_AS_STRING(path));
    Py_XDECREF(path);
    if (!self->handle) {
        if (PyErr_Occurred() || PyErr_CheckSignals())
            return -1;
        PyErr_SetString(PyExc_ValueError,
                        "cannot open capture: no such file, or an "
                        "unrecognised file type");
        return -1;
    }
    return 0;
}

static PyObject *
CaptureObj_reset(CaptureObject *self, PyObject *Py_UNUSED(ignored))
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    capture_reset(self->handle);
    Py_RETURN_NONE;
}





/* String-enum tables — order is the C int (the [[enum]] SSOT). */
static const char *const _enum_7_Capture_metadata_source[] = {
    "none",
    "file",
    "supplied",
    NULL,
};


static PyObject *
CaptureObj_read_max_out(CaptureObject *self, PyObject *args)
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    Py_ssize_t n = 0;
    if (!PyArg_ParseTuple(args, "n", &n))
        return NULL;
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    return PyLong_FromSize_t(
        capture_read_max_out(self->handle, (size_t)n));
}

static PyObject *
CaptureObj_read(CaptureObject *self, PyObject *args, PyObject *kwds)
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    static char *_kwlist[] = {"count", "out", NULL};
    Py_ssize_t n = 1;
    PyObject *out_obj = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|nO",
            _kwlist, &n, &out_obj))
        return NULL;
    if (out_obj && out_obj != Py_None) {
        /* Require the exact dtype AND C-contiguity — either mismatch makes
         * the marshal write into a temp copy, not the caller's buffer. */
        if (!PyArray_Check(out_obj) ||
            PyArray_TYPE((PyArrayObject *)out_obj) != NPY_COMPLEX64 ||
            !PyArray_IS_C_CONTIGUOUS((PyArrayObject *)out_obj) ||
            !PyArray_ISWRITEABLE((PyArrayObject *)out_obj)) {
            PyErr_SetString(PyExc_TypeError,
                "out must be a writable, C-contiguous"
                " ndarray of the output dtype");
            return NULL;
        }
        PyArrayObject *out_arr =
            jm_array_arg(out_obj, NPY_COMPLEX64, NPY_ARRAY_C_CONTIGUOUS | NPY_ARRAY_WRITEABLE, "out");
        if (!out_arr) { return NULL; }
        size_t _cap = (size_t)PyArray_SIZE(out_arr);
        if (!self->handle) {
            Py_DECREF(out_arr);
            PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
            return NULL;
        }
        size_t _omax = capture_read_max_out(self->handle, (size_t)n);
        size_t _min_cap = _omax;
        if (_cap < _min_cap) {
            PyErr_Format(PyExc_ValueError,
                "out has %zu elements, need >= %zu",
                _cap, _min_cap);
            Py_DECREF(out_arr); return NULL;
        }
        if (!self->handle) {
            Py_DECREF(out_arr);
            PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
            return NULL;
        }
        size_t n_out = capture_read(self->handle, (size_t)n, (float _Complex *)PyArray_DATA(out_arr), _cap);
        if ((size_t)(n_out) > (size_t)(_cap)) {
            Py_DECREF(out_arr);
            PyErr_Format(PyExc_RuntimeError,
                "Capture.read: wrote %zu elements into a buffer of %zu",
                (size_t)(n_out), (size_t)(_cap));
            return NULL;
        }
        npy_intp _odim = (npy_intp)n_out;
        PyObject *_oview = PyArray_SimpleNewFromData(
            1, &_odim, NPY_COMPLEX64, PyArray_DATA(out_arr));
        if (!_oview) { Py_DECREF(out_arr); return NULL; }
        if (PyArray_SetBaseObject(
                (PyArrayObject *)_oview,
                (PyObject *)out_arr) < 0) {
            Py_DECREF(out_arr);
            Py_DECREF(_oview);
            return NULL;
        }
        return _oview;
    }
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    size_t _need = (size_t)n;
    size_t _cap = capture_read_max_out(self->handle, (size_t)n);
    (void)_need;
    size_t _adim_need = (size_t)(_cap);
    if (_adim_need > (size_t)NPY_MAX_INTP) {
        PyErr_Format(PyExc_OverflowError,
            "Capture.read: output of %zu elements is too large", _adim_need);
        return NULL;
    }
    npy_intp _adim = (npy_intp)_adim_need;
    PyObject *arr0 = PyArray_SimpleNew(1, &_adim, NPY_COMPLEX64);
    if (!arr0) { return NULL; }
    float _Complex *_d0 = (float _Complex *)PyArray_DATA((PyArrayObject *)arr0);
    if (!self->handle) {
        Py_DECREF(arr0);
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    size_t n_out = capture_read(self->handle, (size_t)n, _d0, _cap);
    if ((size_t)(n_out) > (size_t)(_cap)) {
        Py_DECREF(arr0);
        PyErr_Format(PyExc_RuntimeError,
            "Capture.read: wrote %zu elements into a buffer of %zu",
            (size_t)(n_out), (size_t)(_cap));
        return NULL;
    }
    if ((size_t)n_out == _cap) {
        return arr0;
    }
    npy_intp _odim = (npy_intp)n_out;
    PyArray_Dims _rs0 = {&_odim, 1};
    PyObject *v0 = PyArray_Resize(
        (PyArrayObject *)arr0, &_rs0, 0, NPY_CORDER);
    if (!v0) { Py_DECREF(arr0); return NULL; }
    Py_DECREF(v0);
    return arr0;
}

static PyStructSequence_Field CaptureObj_summary_fields[] = {
    {"num_samples", "Samples the reader decoded from the capture."},
    {"fs_hz", "Sample rate (Hz); 0 if the file never stated it."},
    {"fc_hz", "Centre frequency (Hz); 0 if the file was silent."},
    {NULL, NULL},
};
static PyStructSequence_Desc CaptureObj_summary_desc = {
    "iqtools.capture.CaptureSummary", "A capture at a glance: sample count and the resolved fs/fc.", CaptureObj_summary_fields, 3
};
static PyTypeObject *CaptureObj_summary_type = NULL;

static PyObject *
CaptureObj_summary(CaptureObject *self, PyObject *Py_UNUSED(ignored))
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    if (!CaptureObj_summary_type) {
        CaptureObj_summary_type = PyStructSequence_NewType(&CaptureObj_summary_desc);
        if (!CaptureObj_summary_type) return NULL;
    }
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    capture_summary_t _r = capture_summary(self->handle);
    PyObject *_o = PyStructSequence_New(CaptureObj_summary_type);
    if (!_o) return NULL;
    PyStructSequence_SET_ITEM(_o, 0, PyLong_FromUnsignedLongLong((unsigned long long)_r.num_samples));
    PyStructSequence_SET_ITEM(_o, 1, PyFloat_FromDouble(_r.fs_hz));
    PyStructSequence_SET_ITEM(_o, 2, PyFloat_FromDouble(_r.fc_hz));
    return _o;
}
static PyObject *
Capture_getprop_fs(CaptureObject *self, void *Py_UNUSED(closure))
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    return PyFloat_FromDouble(capture_get_fs(self->handle));
}
static PyObject *
Capture_getprop_fc(CaptureObject *self, void *Py_UNUSED(closure))
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    return PyFloat_FromDouble(capture_get_fc(self->handle));
}
static PyObject *
Capture_getprop_num_samples(CaptureObject *self, void *Py_UNUSED(closure))
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    return PyLong_FromUnsignedLongLong((unsigned long long)capture_get_num_samples(self->handle));
}
static PyObject *
Capture_getprop_metadata_source(CaptureObject *self, void *Py_UNUSED(closure))
{
    if (!self->handle) {
        PyErr_SetString(PyExc_RuntimeError, "Capture is destroyed");
        return NULL;
    }
    long _v = (long)(capture_get_metadata_source(self->handle));
    if (_v < 0 || _v >= 3) {
        PyErr_Format(PyExc_ValueError,
            "metadata_source holds out-of-range metadata_source value %ld"
            " (valid: 0..2)", _v);
        return NULL;
    }
    return PyUnicode_FromString(_enum_7_Capture_metadata_source[_v]);
}

static PyGetSetDef Capture_getset[] = {
    { "fs", (getter)Capture_getprop_fs, NULL, "Sample rate in Hz. Read from the file for BLUE/SigMF; supplied by you for a `RawCapture`.\n", NULL },
    { "fc", (getter)Capture_getprop_fc, NULL, "Centre frequency in Hz. Read from the file for BLUE/SigMF; supplied by you for a `RawCapture`.\n", NULL },
    { "num_samples", (getter)Capture_getprop_num_samples, NULL, "Total samples in the capture.\n", NULL },
    { "metadata_source", (getter)Capture_getprop_metadata_source, NULL, "Where `fs`/`fc` came from -- `\"file\"` when the capture declared them (BLUE, SigMF), `\"supplied\"` when you passed them to `RawCapture`, or `\"none\"` when neither. This is the property the view exists to make honest: with a plain `Capture` over a headerless file the numbers are defaults, and without this you cannot tell a default from a reading.\n", NULL },
    {NULL, NULL, NULL, NULL, NULL}
};

static PyObject *
CaptureObj_destroy(CaptureObject *self, PyObject *Py_UNUSED(ignored))
{
    if (self->handle) {
        capture_destroy(self->handle);
        self->handle = NULL;
    }
    Py_RETURN_NONE;
}

static PyObject *
CaptureObj_enter(CaptureObject *self, PyObject *Py_UNUSED(ignored))
{
    Py_INCREF(self);
    return (PyObject *)self;
}

static PyObject *
CaptureObj_exit(CaptureObject *self, PyObject *args)
{
    (void)args;
    if (self->handle) {
        capture_destroy(self->handle);
        self->handle = NULL;
    }
    Py_RETURN_NONE;
}

static PyMethodDef CaptureObj_methods[] = {
    {"reset",    (PyCFunction)CaptureObj_reset,    METH_NOARGS,
     "Reset state to post-create defaults.\n"},

    {"read", (PyCFunction)(void *)CaptureObj_read, METH_VARARGS | METH_KEYWORDS,
     "read(count=1, out=None) -> ndarray\n"
     "\n"
     "Read up to `count` samples as unit-scale complex64; an empty array at end of file.\n"
     "\n"
     "Parameters\n"
     "----------\n"
     "count : int\n"
     "    How many output samples to ask for. The call may return fewer; size\n"
     "    an `out=` buffer with the matching `_max_out()` when you need the\n"
     "    worst case.\n"
     "out : npt.NDArray[np.complex64] | None\n"
     "    Optional pre-allocated output buffer. When given, the result is\n"
     "    written into it and the returned array is a view of exactly the\n"
     "    samples produced; when omitted, a fresh array is allocated.\n"
     "\n"
     "Returns\n"
     "-------\n"
     "NDArray[np.complex64]\n"
     "    Output.\n"
     "\n"
     "Examples\n"
     "--------\n"
     "    >>> import numpy as np\n"
     "    >>> from iqtools.capture import Capture\n"
     "    >>> obj = Capture(path=...)\n"
     "    >>> y = obj.read(4)\n"
     "    >>> y.dtype\n"
     "    dtype('complex64')\n"},
    {"read_max_out", (PyCFunction)CaptureObj_read_max_out,
     METH_VARARGS, "read_max_out(n) -> int\n"
     "\n"
     "Largest number of samples read() can return for n inputs.\n"
     "\n"
     "Size an `out=` buffer with this before calling read(), or use it to\n"
     "allocate one up front. The bound is this object's own: what it depends\n"
     "on is a property of the algorithm, so a header block on the C function\n"
     "capture_read_max_out replaces this text.\n"
     "\n"
     "Parameters\n"
     "----------\n"
     "n : int\n"
     "    Number of input samples read() will be given.\n"
     "\n"
     "Returns\n"
     "-------\n"
     "int\n"
     "    Upper bound on the output length; the actual call may return fewer.\n"},
    {"summary", (PyCFunction)CaptureObj_summary, METH_NOARGS,
     "summary() -> CaptureSummary record (num_samples, fs_hz, fc_hz)\n"
     "\n"
     "Returns one CaptureSummary record.\n"
     "\n"
     "Returns\n"
     "-------\n"
     "CaptureSummary\n"
     "    Output.\n"
     "\n"
     "Examples\n"
     "--------\n"
     "    >>> from iqtools.capture import Capture\n"
     "    >>> obj = Capture(path=...)\n"
     "    >>> rec = obj.summary()\n"
     "    >>> rec.num_samples is not None\n"
     "    True\n"},
    {"destroy",  (PyCFunction)CaptureObj_destroy,  METH_NOARGS,
     "Release the underlying C resources immediately.\n"
     "\n"
     "Ordinarily unnecessary: the resources are freed when the object is\n"
     "garbage-collected. Call this to release them at a definite point\n"
     "instead, or use the object as a context manager, which calls it on\n"
     "exit.\n"
     "\n"
     "Idempotent: calling it again on an already-released object does\n"
     "nothing. Every other method raises ``RuntimeError`` once it has run.\n"},
    {"__enter__", (PyCFunction)CaptureObj_enter,   METH_NOARGS,
     "Enter a context manager, returning this object.\n"
     "\n"
     "Lets a Capture be used in a `with` statement so its C resources are\n"
     "released deterministically on exit rather than at collection time.\n"
     "\n"
     "Returns\n"
     "-------\n"
     "Capture\n"
     "    This same object, not a copy.\n"},
    {"__exit__",  (PyCFunction)CaptureObj_exit,    METH_VARARGS,
     "Exit a context manager, releasing the Capture.\n"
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
     "    Traceback object, or None. Ignored.\n"},
    {NULL, NULL, 0, NULL}
};

static PyTypeObject CaptureObjType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name      = "iqtools.capture.Capture",
    .tp_basicsize = sizeof(CaptureObject),
    .tp_dealloc   = (destructor)CaptureObj_dealloc,
    .tp_flags     = Py_TPFLAGS_DEFAULT,
    .tp_doc       = "Capture component.\n"
     "\n"
     "Parameters\n"
     "----------\n"
     "path : str | os.PathLike\n"
     "    path constructor parameter (required).\n"
     "\n"
     "Raises\n"
     "------\n"
     "ValueError\n"
     "    If construction fails. The exception message is ``cannot open capture:\n"
     "    no such file, or an unrecognised file type``.\n",
    .tp_methods   = CaptureObj_methods,
    .tp_getset    = Capture_getset,
    .tp_new       = CaptureObj_new,
    .tp_init      = (initproc)CaptureObj_init,
};
