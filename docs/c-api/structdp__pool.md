

# Struct dp\_pool



[**ClassList**](annotated.md) **>** [**dp\_pool**](structdp__pool.md)



_dp\_pool\_t's fields; all internal._ 

* `#include <dp_parallel.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**busy**](#variable-busy)  <br> |
|  [**dp\_cond\_t**](dp__thread_8h.md#typedef-dp_cond_t) | [**done**](#variable-done)  <br> |
|  unsigned long | [**gen**](#variable-gen)  <br> |
|  int | [**helpers**](#variable-helpers)  <br> |
|  int | [**joined**](#variable-joined)  <br> |
|  [**dp\_mutex\_t**](dp__thread_8h.md#typedef-dp_mutex_t) | [**mu**](#variable-mu)  <br> |
|  int | [**stop**](#variable-stop)  <br> |
|  [**dp\_thread\_t**](dp__thread_8h.md#typedef-dp_thread_t) \* | [**th**](#variable-th)  <br> |
|  [**dp\_cond\_t**](dp__thread_8h.md#typedef-dp_cond_t) | [**wake**](#variable-wake)  <br> |
|  int | [**want**](#variable-want)  <br> |
|  [**dp\_pf\_shared\_t**](structdp__pf__shared__t.md) | [**work**](#variable-work)  <br> |












































## Public Attributes Documentation




### variable busy 

```C++
int dp_pool::busy;
```



slots taken and not yet checked out 
 


        

<hr>



### variable done 

```C++
dp_cond_t dp_pool::done;
```



the caller waits here for the run's end 
 


        

<hr>



### variable gen 

```C++
unsigned long dp_pool::gen;
```



Runs started. No helper reads it: the slot count below separates runs. It stays because test\_correlator\_search tells a pool that has run from a new one by it (a new pool counts 0), which pointer equality alone cannot do once an address may be reused. 


        

<hr>



### variable helpers 

```C++
int dp_pool::helpers;
```



helper threads actually running 
 


        

<hr>



### variable joined 

```C++
int dp_pool::joined;
```



slots taken; == want between runs 
 


        

<hr>



### variable mu 

```C++
dp_mutex_t dp_pool::mu;
```



guards every field below except work.next 


        

<hr>



### variable stop 

```C++
int dp_pool::stop;
```



set by dp\_pool\_destroy(): helpers exit 


        

<hr>



### variable th 

```C++
dp_thread_t* dp_pool::th;
```



helper thread handles (max\_threads - 1 slots; the first `helpers` are live) 


        

<hr>



### variable wake 

```C++
dp_cond_t dp_pool::wake;
```



helpers wait here between runs 
 


        

<hr>



### variable want 

```C++
int dp_pool::want;
```



Slots this run offers: min(n - 1, helpers). A slot is a count, not a helper: one helper may take more than one in a run (it finishes, finds a slot still free, takes it, drains nothing and checks out again), and the accounting holds because slots are fungible. Once the caller has drained the cursor it lowers `want` to `joined`, so a slot no helper took in time is released, not waited for. 


        

<hr>



### variable work 

```C++
dp_pf_shared_t dp_pool::work;
```



the current run's range, body and cursor 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_parallel.h`

