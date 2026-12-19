

# File dp\_parallel.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_parallel.h**](dp__parallel_8h.md)

[Go to the source code of this file](dp__parallel_8h_source.md)

_A minimal bounded parallel-for over an index range, and a persistent pool with the same contract._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_thread.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include <stdlib.h>`
* `#include <stdatomic.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_pf\_shared\_t**](structdp__pf__shared__t.md) <br>_One parallel-for run: the range, the work, and the shared cursor._  |
| struct | [**dp\_pool**](structdp__pool.md) <br>_dp\_pool\_t's fields; all internal._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct [**dp\_pool**](structdp__pool.md) | [**dp\_pool\_t**](#typedef-dp_pool_t)  <br>_A persistent worker pool for repeated parallel-for runs._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**DP\_THREAD\_FN**](#function-dp_thread_fn) (dp\_pf\_worker, arg) <br> |
|   | [**DP\_THREAD\_FN**](#function-dp_thread_fn) (dp\_pool\_worker, arg) <br> |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_parallel\_for**](#function-dp_parallel_for) (size\_t n, void(\*)(size\_t, void \*) body, void \* ctx, int max\_threads) <br>_Run body(i, ctx) for every i in [0, n) across up to max\_threads workers._  |
|  [**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* | [**dp\_pool\_create**](#function-dp_pool_create) (int max\_threads) <br>_Create a pool of max\_threads workers (the caller counts as one)._  |
|  void | [**dp\_pool\_destroy**](#function-dp_pool_destroy) ([**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* p) <br>_Stop and join the helpers, free the pool._  |
|  void | [**dp\_pool\_run**](#function-dp_pool_run) ([**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* p, size\_t n, void(\*)(size\_t, void \*) body, void \* ctx) <br>_Run body(i, ctx) for every i in [0, n) across the pool's threads._  |
|  int | [**dp\_pool\_threads**](#function-dp_pool_threads) (const [**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* p) <br>_Workers the pool runs work on, the caller included._  |
|  int | [**dp\_threads\_resolve**](#function-dp_threads_resolve) (int nthreads, size\_t cap) <br>_The workers a caller asking for_ `nthreads` _gets, itself included: the one rule a thread count resolves by._ |


























## Detailed Description


doppler is single-threaded C by default; this is the one place that fans a genuinely independent, CPU-bound workload across cores. Why there are two primitives, what each costs and when a caller should use neither is docs/design/dp-parallel.md. The contract is deliberately narrow: run body(i, ctx) for every i in [0, n), possibly concurrently, and return only once all n have completed. body MUST be free of cross-i data races — it may read shared read-only state through ctx and must write only to per-i outputs (a distinct slot per i). Given that, the observable result is bit-identical to the plain serial loop no matter how the work is scheduled.


Portability: the platform split is [**dp\_thread.h**](dp__thread_8h.md)'s (POSIX threads on Linux and macOS, Win32 on Windows), and the contract is the same on all three. Every path to _not_ running parallel — n &lt;= 1, one worker asked for, an automatic count on a single usable core, or no helper that could be created — runs the whole range on the calling thread, so the function always does all the work. An explicit count is honored even where it exceeds the cores. Header-only (static), so a caller needs no separate translation unit; link Threads::Threads on its target. 


    
## Public Types Documentation




### typedef dp\_pool\_t 

_A persistent worker pool for repeated parallel-for runs._ 
```C++
typedef struct dp_pool dp_pool_t;
```



Create with dp\_pool\_create(), run with dp\_pool\_run(), free with dp\_pool\_destroy(). All fields are internal.


From C++ the type is opaque and nothing else in this file is declared: the pool's run state is a C11 `atomic_size_t`, which C++ has only from C++23, and every function here is a `static inline` body. A component that carries a pool holds a `dp_pool_t *`, which means the same in both languages, so its own struct is laid out identically (doppler#3108). 


        

<hr>
## Public Functions Documentation




### function DP\_THREAD\_FN 

```C++
DP_THREAD_FN (
    dp_pf_worker,
    arg
) 
```



A worker drains indices off the shared cursor until the range is exhausted. fetch-add is the whole synchronization story: each index is handed to exactly one worker, so there is no contention on the outputs.


Declared through DP\_THREAD\_FN, so it is also a thread entry point; the caller of dp\_parallel\_for() runs it directly as the last worker. 


        

<hr>



### function DP\_THREAD\_FN 

```C++
DP_THREAD_FN (
    dp_pool_worker,
    arg
) 
```



A pool helper's thread body: park on `wake` until a run has a slot free (`joined` &lt; `want`) or dp\_pool\_destroy() sets `stop`; take the slot, drain the run's cursor with dp\_pf\_worker(), decrement `busy` (signaling `done` at zero), repeat. A helper woken when every slot is taken (a spurious wake, or a signal another helper answered first) parks again without touching `busy`; one that finds a slot still free after draining takes it too, which costs it no wake. The slot count alone separates runs: between runs `joined` equals `want`, and dp\_pool\_run() resets `joined` to 0 under the mutex, so a helper never compares `gen`. Returns only on `stop`. 


        

<hr>
## Public Static Functions Documentation




### function dp\_parallel\_for 

_Run body(i, ctx) for every i in [0, n) across up to max\_threads workers._ 
```C++
static inline void dp_parallel_for (
    size_t n,
    void(*)(size_t, void *) body,
    void * ctx,
    int max_threads
) 
```



max\_threads &lt;= 0 asks for every processor this process may use; 1 forces serial. The calling thread is itself a worker, so total concurrency is max\_threads (max\_threads - 1 helpers spawned + the caller draining alongside them), capped at `n`. Whenever helpers cannot be spawned the caller alone drains the full range, so the range is always completed. Helpers are created and joined within this call.




**Parameters:**


* `n` Number of indices; 0 returns at once. 
* `body` Per-index work. Each index is passed to exactly one call, in no guaranteed order, possibly concurrently. 
* `ctx` Opaque context passed to every body() call. 
* `max_threads` Total worker count including the caller; &lt;= 0 means every usable processor, 1 means serial. 




        

<hr>



### function dp\_pool\_create 

_Create a pool of max\_threads workers (the caller counts as one)._ 
```C++
static inline dp_pool_t * dp_pool_create (
    int max_threads
) 
```



Spawns max\_threads - 1 helper threads that park on a condition variable until dp\_pool\_run(). A helper that fails to start leaves a smaller pool; dp\_pool\_threads() reports the size actually achieved.




**Parameters:**


* `max_threads` Total worker count including the caller; &lt;= 0 means every usable processor; 1 creates no helper. 



**Returns:**

The pool, owned by the caller (free with dp\_pool\_destroy()). Never NULL: the pool's own allocations are fixed-size and abort on OOM. 





        

<hr>



### function dp\_pool\_destroy 

_Stop and join the helpers, free the pool._ 
```C++
static inline void dp_pool_destroy (
    dp_pool_t * p
) 
```





**Parameters:**


* `p` The pool, or NULL (a no-op). Must not be mid-run. 




        

<hr>



### function dp\_pool\_run 

_Run body(i, ctx) for every i in [0, n) across the pool's threads._ 
```C++
static inline void dp_pool_run (
    dp_pool_t * p,
    size_t n,
    void(*)(size_t, void *) body,
    void * ctx
) 
```



Returns once all n have completed; dp\_parallel\_for()'s contract exactly. A NULL pool, a pool with no helpers, or n == 1 runs serially on the caller. Not reentrant: one run at a time, from one thread.


A run uses at most min(n - 1, helpers) helpers besides the caller, and wakes only those: each is signaled once, and the rest stay parked, so a run of two items on a pool of every core costs one wake, not one per helper. A helper that was not yet parked takes a slot by seeing it free under the mutex, without a signal. The call returns once all n are done: it waits for the helpers that took a slot, never for one that had not started by the time the caller found the cursor empty, whose slot is released (so a slow wake costs the run nothing once the work is done). Its cost is moved, not removed: the helper signalled for a released slot still wakes, finds every slot taken and parks again, one wasted wake per released slot, paid on that helper's thread after the call has returned, never on the caller's path.




**Parameters:**


* `p` The pool, or NULL for serial execution. 
* `n` Number of indices; 0 returns at once. 
* `body` Per-index work; each index goes to exactly one call. 
* `ctx` Opaque context passed to every body() call. 




        

<hr>



### function dp\_pool\_threads 

_Workers the pool runs work on, the caller included._ 
```C++
static inline int dp_pool_threads (
    const dp_pool_t * p
) 
```





**Parameters:**


* `p` The pool, or NULL. 



**Returns:**

helpers + 1; 1 for a NULL pool. 





        

<hr>



### function dp\_threads\_resolve 

_The workers a caller asking for_ `nthreads` _gets, itself included: the one rule a thread count resolves by._
```C++
static inline int dp_threads_resolve (
    int nthreads,
    size_t cap
) 
```



&lt;= 0 asks for every processor this process may use (dp\_cpu\_count()). The count is then capped at `cap`, the most workers that could ever be handed work, since one past it would hold a thread and wait, and it is never below 1. A result of 1 means no pool: run on the caller.


dp\_parallel\_for(), dp\_pool\_create(), Corr2D, DelayDoppler and the correlator's search resolve by it. AsyncDsssPool keeps its own copy, because it refuses a negative count (doppler#3771).




**Parameters:**


* `nthreads` The request: 1 serial, &gt; 1 that many, &lt;= 0 every usable processor. 
* `cap` The most useful workers; SIZE\_MAX for no cap, 0 as 1. 



**Returns:**

Workers to run, &gt;= 1. 
```C++
#include <assert.h>
#include <stdint.h>
#include "doppler/dp_parallel.h"
int main (void)
{
  assert (dp_threads_resolve (1, SIZE_MAX) == 1);
  assert (dp_threads_resolve (8, 3) == 3);
  assert (dp_threads_resolve (0, SIZE_MAX) == dp_cpu_count ());
  assert (dp_threads_resolve (-1, 1) == 1);
  assert (dp_threads_resolve (4, 0) == 1);
  return 0;
}
```
 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_parallel.h`

