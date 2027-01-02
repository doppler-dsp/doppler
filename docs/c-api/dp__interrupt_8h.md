

# File dp\_interrupt.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_interrupt.h**](dp__interrupt_8h.md)

[Go to the source code of this file](dp__interrupt_8h_source.md)

_Asking a blocking wait to stop, whatever it is waiting on._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include <signal.h>`
* `#include <stddef.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_interrupt**](#function-dp_interrupt) (void) <br>_Ask every blocking wait in this process to stop._  |
|  unsigned | [**dp\_interrupt\_latency\_ms**](#function-dp_interrupt_latency_ms) (void) <br>_The interrupt latency in force._  |
|  int | [**dp\_interrupt\_on\_signal**](#function-dp_interrupt_on_signal) (int sig) <br>_Install a handler for_ `sig` _that calls_[_**dp\_interrupt()**_](dp__interrupt_8h.md#function-dp_interrupt) _._ |
|  int | [**dp\_interrupt\_poll**](#function-dp_interrupt_poll) (int pending) <br>_Whether a wait should end: what it asks between two slices._  |
|  int | [**dp\_interrupt\_poll\_spinning**](#function-dp_interrupt_poll_spinning) (void) <br>[_**dp\_interrupt\_poll()**_](dp__interrupt_8h.md#function-dp_interrupt_poll) _for a wait that spins instead of sleeping._ |
|  unsigned | [**dp\_interrupt\_signals**](#function-dp_interrupt_signals) (int sig) <br>_How often a signal has come since_ [_**dp\_interrupt\_on\_signal()**_](dp__interrupt_8h.md#function-dp_interrupt_on_signal) _._ |
|  int | [**dp\_interrupted**](#function-dp_interrupted) (void) <br>_Whether a stop is pending._  |
|  int | [**dp\_restore\_signal**](#function-dp_restore_signal) (int sig) <br>_Put back whatever handler_ [_**dp\_interrupt\_on\_signal()**_](dp__interrupt_8h.md#function-dp_interrupt_on_signal) _displaced._ |
|  void | [**dp\_resume**](#function-dp_resume) (void) <br>_Clear the interrupt, so blocking waits block again._  |
|  void | [**dp\_set\_interrupt\_latency\_ms**](#function-dp_set_interrupt_latency_ms) (unsigned ms) <br>_How soon a blocking wait must notice an interrupt._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_INTERRUPT\_LATENCY\_DEFAULT\_MS**](dp__interrupt_8h.md#define-dp_interrupt_latency_default_ms)  `100u`<br>_Default interrupt latency, in milliseconds._  |
| define  | [**DP\_INTERRUPT\_MAX\_SIGNALS**](dp__interrupt_8h.md#define-dp_interrupt_max_signals)  `8u`<br>_Most signals this facility will handle at once._  |

## Detailed Description


doppler moves samples over three transports — a NATS subject, a double-mapped ring, and a capture file — and every one of them has a consumer-side wait that a caller may need to abandon. This is the one flag all three consult, so that Ctrl+C means the same thing wherever the samples are coming from.


It lives in the core library rather than in the optional stream component because two of its three callers are core: a file writer and a ring buffer are available in a build with no NATS at all. It was in `native/src/stream/stream_core.c` until it acquired that second caller, which is also when it turned out to have no NATS dependency to begin with — a `volatile sig_atomic_t` and four accessors over libc.


ONE flag per PROCESS, and in Python that takes a rendezvous. Each extension module links this file statically and CPython imports extensions `RTLD_LOCAL`, so every `.so` would otherwise hold its own copy  doppler#976, where a stop requested through `doppler.interrupt` left a ring wait in `doppler.buffer` spinning on a different variable. The state and the two accessors that share it live in `dp_interrupt.c`; their names carry the `dp_interrupt_guard` prefix because the declared COMPONENT is what just-makeit binds, and it generates the capsule hand-off into every module's `PyInit_` from that declaration. Nothing here is a C caller's concern: one archive means one copy.


See `docs/design/io-termination.md` for the contract this is one third of; the other two are end-of-stream and durable completion. 


    
## Public Functions Documentation




### function dp\_interrupt 

_Ask every blocking wait in this process to stop._ 
```C++
void dp_interrupt (
    void
) 
```



For a stop from code: another thread, a timer, a button. For Ctrl+C and the other stop signals there is one handler, this library's, and [**dp\_interrupt\_on\_signal()**](dp__interrupt_8h.md#function-dp_interrupt_on_signal) installs it.


Sets a lock-free atomic and does nothing else, so it is safe to call from any thread, and from a signal handler.


The flag is **sticky**: one handler firing may have to release several parked loops, so it stays set until [**dp\_resume()**](dp__interrupt_8h.md#function-dp_resume) clears it. One request ends every wait at once; a second one adds nothing.



```C++
dp_interrupt_on_signal (SIGINT);  // Ctrl+C asks for the same stop
dp_interrupt ();
int stop = dp_interrupted ();     // 1: every wait ends now
dp_resume ();
dp_restore_signal (SIGINT);
if (stop != 1)
  return 1;
```
 


        

<hr>



### function dp\_interrupt\_latency\_ms 

_The interrupt latency in force._ 
```C++
unsigned dp_interrupt_latency_ms (
    void
) 
```





**Returns:**

Milliseconds. 





        

<hr>



### function dp\_interrupt\_on\_signal 

_Install a handler for_ `sig` _that calls_[_**dp\_interrupt()**_](dp__interrupt_8h.md#function-dp_interrupt) _._
```C++
int dp_interrupt_on_signal (
    int sig
) 
```



Uses `sigaction` and **chains** to whatever handler was already installed, so adding this to a program does not silently disable the one it had.


On **Windows** this registers a console control handler, and Ctrl+C asks the program to stop there too: it does not end the process, even when the program has no handler of its own. Who else hears it:



* A handler installed with `signal()` before this call still runs, an embedded interpreter's included.
* One registered with `SetConsoleCtrlHandler()` before this call does **not** run, and nor does a `signal()` handler that belongs to a different C runtime (a program linked to the static one, using a `doppler.dll` linked to the shared one). Neither can be seen from here, and passing the event on unheard would end the process.
* One installed with `signal()` after this call is asked first and answers alone, so nothing here is asked to stop: install none.




Three signals map:



|`sig`   |Windows event(s)    |
|-----|-----|
|`SIGINT`   |`CTRL_C_EVENT`    |
|`SIGBREAK`   |`CTRL_BREAK_EVENT`    |
|`SIGTERM`   |`CTRL_CLOSE` \| `CTRL_LOGOFF` \| `CTRL_SHUTDOWN`   |








**Warning:**

`SIGTERM` is **not** parity: Windows never raises it (only `raise()` does), so mapping it onto the close/logoff/shutdown family is this library's choice about what "a supervisor is
         asking us to stop" means. Any other signal is refused with [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) rather than accepted and never fired, and delivery is console-scoped  a process with no console attached receives none of these.




**Warning:**

Close, logoff and shutdown leave the program a **limited time**, which is Windows' to set: about 5 s after the console window is closed. The flag is set at once, and the process is held open for that long, so a program that sees the flag and returns from `main` ends cleanly. One that is still running when the time is up is ended, and a capture open then is left as a killed one is. A program that arms `SIGTERM` and never looks at the flag makes its window take that long to close. A handler registered with `SetConsoleCtrlHandler()` before this call is not reached by these events either. One registered after it is called first and must return FALSE: if it returns TRUE, Windows ends the process, and the program gets neither the flag nor the time. A `SIGBREAK` handler installed with `signal()` after this call ends the program in the same way, although nobody pressed Ctrl+Break: install it before.


Install it EARLY — before opening transports, not after. A signal arriving before this call is not ignored, it terminates the process, and that window is real: measured at ~5 ms for a dynamically linked binary, which is long enough for a supervisor's stop signal to land inside it.




**Parameters:**


* `sig` Signal number, e.g. `SIGINT`. 



**Returns:**

DP\_OK, or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) if the handler could not be installed or all handler slots are in use. 





        

<hr>



### function dp\_interrupt\_poll 

_Whether a wait should end: what it asks between two slices._ 
```C++
int dp_interrupt_poll (
    int pending
) 
```



[**dp\_interrupted()**](dp__interrupt_8h.md#function-dp_interrupted), and in a Python process also whether Python has something to raise: a Ctrl+C there ends the wait with no Interrupt armed, and the call comes back as a KeyboardInterrupt. Python is asked on its main thread alone, the only one it delivers signals to, and the wait must not hold a lock that another Python thread may want. A C program has nothing more to ask: there this is [**dp\_interrupted()**](dp__interrupt_8h.md#function-dp_interrupted).


Ask while the wait has taken nothing yet. A Python call that ends with an exception returns no data, so what it already took would be lost.



```C++
dp_resume ();
int go = dp_interrupt_poll (0);    // 0: keep waiting
dp_interrupt ();
int stop = dp_interrupt_poll (0);  // 1: give up
int tail = dp_interrupt_poll (1);  // 0: it delivers what is left
dp_resume ();
if (go != 0 || stop != 1 || tail != 0)
  return 1;
```





**Parameters:**


* `pending` 0 for a wait that any stop ends. 1 overlooks the stop: for a wait that began with one pending and has work to finish, as [**dp\_stream\_drain()**](group__pubsub.md#function-dp_stream_drain) delivers what was sent. It keeps a time limit of its own, and then passes 0. 



**Returns:**

1 when the wait should end, 0 to go on. 





        

<hr>



### function dp\_interrupt\_poll\_spinning 

[_**dp\_interrupt\_poll()**_](dp__interrupt_8h.md#function-dp_interrupt_poll) _for a wait that spins instead of sleeping._
```C++
int dp_interrupt_poll_spinning (
    void
) 
```



May be asked on every turn: the flag is read each time, and Python is asked once in [**dp\_interrupt\_latency\_ms()**](dp__interrupt_8h.md#function-dp_interrupt_latency_ms).




**Returns:**

1 when the wait should end, 0 to go on. 





        

<hr>



### function dp\_interrupt\_signals 

_How often a signal has come since_ [_**dp\_interrupt\_on\_signal()**_](dp__interrupt_8h.md#function-dp_interrupt_on_signal) _._
```C++
unsigned dp_interrupt_signals (
    int sig
) 
```



The stop flag says that somebody asked, and one request is as good as ten. This is for a program that lets the second one do more, such as end at once. Nothing in doppler's own waits reads it: they end on the first.


It counts the arrivals of this one signal, from the moment its handler was installed; installing it again changes nothing, and [**dp\_restore\_signal()**](dp__interrupt_8h.md#function-dp_restore_signal) ends the count. [**dp\_interrupt()**](dp__interrupt_8h.md#function-dp_interrupt) is no signal and doesn't count, and [**dp\_resume()**](dp__interrupt_8h.md#function-dp_resume) clears the flag but not the count.



```C++
#include "doppler/dp_interrupt.h"
#include <signal.h>

int
main (void)
{
  dp_interrupt_on_signal (SIGINT);
  unsigned before = dp_interrupt_signals (SIGINT); // 0
  dp_restore_signal (SIGINT);
  return before != 0;
}
```





**Parameters:**


* `sig` Signal number, as for [**dp\_interrupt\_on\_signal()**](dp__interrupt_8h.md#function-dp_interrupt_on_signal). On Windows the console events that stand for it are counted: Ctrl+C for `SIGINT`, Ctrl+Break for `SIGBREAK`, and closing the window, logging off and shutting down for `SIGTERM`. 



**Returns:**

The count; 0 when no handler is installed for it. 





        

<hr>



### function dp\_interrupted 

_Whether a stop is pending._ 
```C++
int dp_interrupted (
    void
) 
```



The check a hand-written loop makes between blocks. It reads one flag, so it costs nothing to ask often.



```C++
dp_resume ();
int none = dp_interrupted ();   // 0
dp_interrupt ();
dp_interrupt ();
int stop = dp_interrupted ();   // 1, however often it was asked for
dp_resume ();
if (none != 0 || stop != 1 || dp_interrupted () != 0)
  return 1;
```





**Returns:**

1 when a stop is pending, 0 otherwise. 





        

<hr>



### function dp\_restore\_signal 

_Put back whatever handler_ [_**dp\_interrupt\_on\_signal()**_](dp__interrupt_8h.md#function-dp_interrupt_on_signal) _displaced._
```C++
int dp_restore_signal (
    int sig
) 
```





**Parameters:**


* `sig` Signal number previously passed to [**dp\_interrupt\_on\_signal()**](dp__interrupt_8h.md#function-dp_interrupt_on_signal). 



**Returns:**

DP\_OK, or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) if `sig` was never installed. 





        

<hr>



### function dp\_resume 

_Clear the interrupt, so blocking waits block again._ 
```C++
void dp_resume (
    void
) 
```




<hr>



### function dp\_set\_interrupt\_latency\_ms 

_How soon a blocking wait must notice an interrupt._ 
```C++
void dp_set_interrupt_latency_ms (
    unsigned ms
) 
```



A wait that cannot be woken is taken in slices, with the flag checked between them. This is the size of that slice, expressed as the thing a caller actually cares about — the worst-case delay between [**dp\_interrupt()**](dp__interrupt_8h.md#function-dp_interrupt) and the wait returning — rather than as an implementation detail.


It is a knob because the right answer is not the library's to know. A human pressing Ctrl+C cannot perceive 100 ms; a control loop that must hand back within one symbol period can, and a battery-powered sensor would rather wake once a second than ten times. The cost is one wakeup per slice on an otherwise idle waiter.


Process-wide, like the flag it serves. Takes effect on the next slice, so a wait already blocked adopts it within one old slice.




**Parameters:**


* `ms` Milliseconds; 0 selects [**DP\_INTERRUPT\_LATENCY\_DEFAULT\_MS**](dp__interrupt_8h.md#define-dp_interrupt_latency_default_ms). 




        

<hr>
## Macro Definition Documentation





### define DP\_INTERRUPT\_LATENCY\_DEFAULT\_MS 

_Default interrupt latency, in milliseconds._ 
```C++
#define DP_INTERRUPT_LATENCY_DEFAULT_MS `100u`
```



Ten wakeups a second on an idle waiter, and a delay no human perceives when they press Ctrl+C. It is a default rather than a constant of the design: see [**dp\_set\_interrupt\_latency\_ms()**](dp__interrupt_8h.md#function-dp_set_interrupt_latency_ms). 


        

<hr>



### define DP\_INTERRUPT\_MAX\_SIGNALS 

_Most signals this facility will handle at once._ 
```C++
#define DP_INTERRUPT_MAX_SIGNALS `8u`
```



Not a budget anyone reasoned about  it is "more signals than a
program sensibly interrupts on". Public because a guard records what it armed in a fixed array of this size, and the two must agree. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_interrupt.h`

