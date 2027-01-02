/* interrupt_host.c -- how Python joins doppler's waits (#4269).
 *
 * CPython notices Ctrl+C in a C handler that only leaves a note, and runs the
 * Python handler when the main thread next executes Python code. A call that
 * waits in C keeps it from getting there, so the wait asks: this is the
 * question, installed once by doppler.interrupt into the state every doppler
 * extension shares.
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <pythread.h>

#include "doppler/dp_interrupt.h"
#include "doppler/dp_interrupt_private.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"

int dp_interrupt_host_install (PyObject *m);

/* threading.main_thread()'s, the one thread Python runs handlers on. Written
   at import, and again in a forked child, where the thread that forked is the
   main one; both before a wait can read it. */
static unsigned long main_ident;

static PyObject *
note_main_thread (PyObject *self, PyObject *args)
{
  (void)self;
  (void)args;
  PyObject *threading = PyImport_ImportModule ("threading");
  PyObject *t  = threading
                     ? PyObject_CallMethod (threading, "main_thread", NULL)
                     : NULL;
  PyObject *id = t ? PyObject_GetAttrString (t, "ident") : NULL;
  if (id)
    main_ident = PyLong_AsUnsignedLong (id);
  Py_XDECREF (id);
  Py_XDECREF (t);
  Py_XDECREF (threading);
  if (PyErr_Occurred ())
    return NULL;
  Py_RETURN_NONE;
}

/* Run Python's handlers. 1 when one raised, or an exception was there. */
static int
python_raises (void)
{
  const PyGILState_STATE g = PyGILState_Ensure ();
  const int stop = PyErr_Occurred () != NULL || PyErr_CheckSignals () != 0;
  PyGILState_Release (g);
  return stop;
}

/* A KeyboardInterrupt that nobody caught ends the interpreter. What closes
   then closes with no exception left to see, so this is noted as it begins,
   before the handlers of `atexit`, which may close something too. Not asked
   for later: a GUI's loop leaves the last one there and goes on. Nor at a
   prompt, where it may be hours old. */
static int unhandled;

static PyObject *
note_unhandled (PyObject *self, PyObject *args)
{
  (void)self;
  (void)args;
  PyObject *last = PySys_GetObject ("last_value"); /* borrowed, as ps1 is */
  unhandled = last && !PySys_GetObject ("ps1")
              && PyErr_GivenExceptionMatches (last, PyExc_KeyboardInterrupt);
  Py_RETURN_NONE;
}

/* Whether this call comes from cleaning up after Ctrl+C: from `__exit__`, an
   `except` or a `finally`. Python holds the exception it deals with there, and
   one raised on top of it, by sys.exit() say, has it as its context. */
static int
python_unwinds (void)
{
  const PyGILState_STATE g = PyGILState_Ensure ();
  PyObject              *type, *exc, *tb;
  PyErr_GetExcInfo (&type, &exc, &tb);
  Py_XDECREF (type);
  Py_XDECREF (tb);
  int yes = unhandled;
  while (exc && PyExceptionInstance_Check (exc) && !yes)
    {
      yes = PyErr_GivenExceptionMatches (exc, PyExc_KeyboardInterrupt);
      PyObject *next = PyException_GetContext (exc);
      Py_DECREF (exc);
      exc = next;
    }
  Py_XDECREF (exc);
  PyGILState_Release (g);
  return yes;
}

static int
ask_python (dp_interrupt_ask_t ask)
{
  /* Any other thread is told "go on" without taking the GIL: Python has
     nothing for it, and a worker must not queue behind the main thread. */
  if (PyThread_get_thread_ident () != main_ident)
    return 0;
  if (ask == DP_INTERRUPT_RAISED)
    {
      const PyGILState_STATE g   = PyGILState_Ensure ();
      const int              has = PyErr_Occurred () != NULL;
      PyGILState_Release (g);
      return has;
    }
  if (ask == DP_INTERRUPT_UNWINDING)
    return python_unwinds ();
  if (ask == DP_INTERRUPT_SIGNALLED)
    {
      /* Interrupt heard the signal, and passes it on to Python's handler: on
         Windows, or on another thread, that is still on its way. A signal
         Python has no handler for costs this wait once. */
      const uint64_t end
          = dp_mono_ns () + dp_interrupt_latency_ms () * UINT64_C (1000000);
      while (!python_raises () && dp_mono_ns () < end)
        dp_thread_sleep_us (1000);
      return 1;
    }
  if (ask == DP_INTERRUPT_SPINNING)
    {
      static uint64_t asked_ns; /* the main thread's alone */
      const uint64_t  now = dp_mono_ns ();
      if (now - asked_ns < dp_interrupt_latency_ms () * UINT64_C (1000000))
        return 0;
      asked_ns = now;
    }
  /* A handler that raises leaves its exception on this thread, where the
     binding finds it when the wait is over. One that does not raise has run,
     and the wait goes on. */
  return python_raises ();
}

/* The module's `module_init_fn`: called by its PyInit_, last. */
int
dp_interrupt_host_install (PyObject *m)
{
  static PyMethodDef def
      = { "_note_main_thread", note_main_thread, METH_NOARGS, NULL };
  static PyMethodDef at_exit
      = { "_note_unhandled", note_unhandled, METH_NOARGS, NULL };
  (void)m;
  PyObject *note = PyCFunction_New (&def, NULL);
  PyObject *r    = note ? PyObject_CallNoArgs (note) : NULL;
#ifndef _WIN32
  /* After `threading`, which registered its own when it was imported above
     and has to have picked the new main thread first. */
  PyObject *os = r ? PyImport_ImportModule ("os") : NULL;
  Py_CLEAR (r);
  PyObject *reg = os ? PyObject_GetAttrString (os, "register_at_fork") : NULL;
  PyObject *kw  = reg ? Py_BuildValue ("{s:O}", "after_in_child", note) : NULL;
  PyObject *none = kw ? PyTuple_New (0) : NULL;
  r              = none ? PyObject_Call (reg, none, kw) : NULL;
  Py_XDECREF (none);
  Py_XDECREF (kw);
  Py_XDECREF (reg);
  Py_XDECREF (os);
#endif
  Py_XDECREF (note);
  if (!r)
    return -1;
  Py_DECREF (r);
  /* `atexit` runs what was registered last first, so the program's own come
     before this module's. `threading` has a list that runs before all of
     them, which concurrent.futures uses too. It is private: where it is gone,
     or already closed, a close in the program's own takes its time. */
  note = PyCFunction_New (&at_exit, NULL);
  static const char *const lists[][2]
      = { { "threading", "_register_atexit" }, { "atexit", "register" } };
  for (int k = 0; k < 2; k++)
    {
      PyObject *mod = note ? PyImport_ImportModule (lists[k][0]) : NULL;
      r = mod ? PyObject_CallMethod (mod, lists[k][1], "O", note) : NULL;
      Py_XDECREF (mod);
      if (!r && k == 1)
        {
          Py_XDECREF (note);
          return -1;
        }
      if (!r)
        PyErr_Clear ();
      Py_XDECREF (r);
    }
  Py_DECREF (note);
  dp_interrupt_set_host (ask_python);
  return 0;
}
