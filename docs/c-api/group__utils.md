

# Group utils



[**Modules**](modules.md) **>** [**utils**](group__utils.md)
















## Modules

| Type | Name |
| ---: | :--- |
| module | [**Interrupting a blocking receive (DEPRECATED)**](group__interrupt.md) <br> |




## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_reasm\_stats\_t**](structdp__reasm__stats__t.md) <br>_What reassembling chunked frames has lost on a receiving context._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_ctx\_delete\_stream**](#function-dp_ctx_delete_stream) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx) <br>_Delete the work-queue stream backing_ `ctx's` _subject._ |
|  const char \* | [**dp\_ctx\_last\_error**](#function-dp_ctx_last_error) (const [**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx) <br>_The backend's own account of the last failure on_ `ctx` _._ |
|  int | [**dp\_ctx\_release**](#function-dp_ctx_release) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx) <br>_Drop a hold taken with_ [_**dp\_ctx\_retain()**_](group__utils.md#function-dp_ctx_retain) _._ |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_ctx\_retain**](#function-dp_ctx_retain) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx) <br>_Hold a context, so that it outlives a destroy on another thread._  |
|  void | [**dp\_ctx\_set\_timestamp\_ns**](#function-dp_ctx_set_timestamp_ns) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, uint64\_t timestamp\_ns) <br>_Override the_ `timestamp_ns` _the NEXT send on_`ctx` _will stamp, instead of a fresh_[_**dp\_get\_timestamp\_ns()**_](group__utils.md#function-dp_get_timestamp_ns) _read._ |
|  size\_t | [**dp\_element\_size**](#function-dp_element_size) ([**dp\_frame\_kind\_t**](group__types.md#enum-dp_frame_kind_t) kind, [**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) format) <br>_Bytes per payload element for a frame of this kind._  |
|  uint64\_t | [**dp\_get\_timestamp\_ns**](#function-dp_get_timestamp_ns) (void) <br>_Return the current wall-clock time as nanoseconds since the UNIX epoch._  |
|  const char \* | [**dp\_host\_rep**](#function-dp_host_rep) (void) <br>_This machine's byte-order tag:_ [_**DP\_REP\_LE**_](group__wire.md#define-dp_rep_le) _or_[_**DP\_REP\_BE**_](group__wire.md#define-dp_rep_be) _._ |
|  size\_t | [**dp\_sample\_size**](#function-dp_sample_size) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_Return the byte size of one complex sample for_ `type` _._ |
|  int | [**dp\_sample\_type\_is\_valid**](#function-dp_sample_type_is_valid) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_True when_ `type` _is a sample type this build knows._ |
|  const char \* | [**dp\_sample\_type\_str**](#function-dp_sample_type_str) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_Return a short string name for_ `type` _("CI8", "CI16", "CI32", "CF32", "CF64")._ |
|  const char \* | [**dp\_strerror**](#function-dp_strerror) (int err) <br>_Return a human-readable description of an error code._  |
|  int | [**dp\_sub\_reasm\_stats**](#function-dp_sub_reasm_stats) (const [**dp\_sub\_t**](group__types.md#typedef-dp_sub_t) \* ctx, [**dp\_reasm\_stats\_t**](structdp__reasm__stats__t.md) \* out) <br>_Read_ `ctx's` _chunk-reassembly losses into_`out` _._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WORK\_QUEUE\_MAX\_ACK\_PENDING**](group__utils.md#define-dp_work_queue_max_ack_pending)  `1000`<br>_Unacked frames a Pull consumer may hold before the server stops._  |
| define  | [**DP\_WORK\_QUEUE\_MAX\_AGE\_NS**](group__utils.md#define-dp_work_queue_max_age_ns)  `(3600LL \* 1000000000LL)`<br>_Retention bound doppler gives a work queue it creates itself._  |

## Public Functions Documentation




### function dp\_ctx\_delete\_stream 

_Delete the work-queue stream backing_ `ctx's` _subject._
```
int dp_ctx_delete_stream (
    dp_pub_t * ctx
) 
```



Administrative, and deliberately never automatic: a work queue is shared infrastructure, and outliving any one producer is the feature, so closing a context must not end it. Call this only when the caller owns the queue's lifetime  a test that made the subject up, or a tool tearing down what it provisioned.


Every frame still in the queue is destroyed with it, acked or not.




**Parameters:**


* `ctx` A context whose endpoint names the queue. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (see [**dp\_ctx\_last\_error()**](group__utils.md#function-dp_ctx_last_error)). 





        

<hr>



### function dp\_ctx\_last\_error 

_The backend's own account of the last failure on_ `ctx` _._
```
const char * dp_ctx_last_error (
    const dp_pub_t * ctx
) 
```



`dp_strerror()` names the CLASS of error doppler returned; this names what the transport said, which is the part that distinguishes a slow broker from an absent one. Every non-OK publish status collapses into DP\_ERR\_SEND, so without this a caller sees "Send error" and has nothing to act on.




**Parameters:**


* `ctx` Any context. 



**Returns:**

A NUL-terminated detail string, or "" when the last call succeeded or the backend offered nothing. Owned by `ctx` and valid until the next call on it; copy to keep. 





        

<hr>



### function dp\_ctx\_release 

_Drop a hold taken with_ [_**dp\_ctx\_retain()**_](group__utils.md#function-dp_ctx_retain) _._
```
int dp_ctx_release (
    dp_pub_t * ctx
) 
```



**The last one to go does the whole teardown, on the calling thread**: it waits until the server has everything that was sent, closes the connection and frees the context. So do not call it while holding a lock that others need. Read [**dp\_ctx\_last\_error()**](group__utils.md#function-dp_ctx_last_error) before it, not after: the string is the context's.


**The wait lasts as long as data is moving**, however slow the link. With nothing sent since the server's last answer there is none. It ends with [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) once nothing has moved for 1 s, or if the connection has broken since that answer, also when it is back, and with [**DP\_ERR\_INTERRUPTED**](clib__common_8h.md#define-dp_err_interrupted) at a stop. With a stop already pending it has 1 s in all, and so it has in a Python program that Ctrl+C is ending, with no flag set: close inside the `with` or the `except`, and one press is enough. Not where Python does not show that exception: under `asyncio.run()` from Python 3.11 on, after a handler of your own that calls `sys.exit()`, and on another thread. There the wait lasts as long as data is moving, and a second press ends it, or a third where the main thread is in that other one's `join()`. A flush or a drain that was given up is not waited for again: then this is [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) at once. The context is freed all the same. Those two answers mean "not confirmed", not "lost": everything may have arrived, or the end of it may be gone.


Whether data is moving is the operating system's answer: what the other end of the connection has not confirmed shrinks. A system that does not say (Linux, macOS, and Windows 10 and later do) leaves what this library still holds itself. That is less, so there the wait can end while the system is still sending. A tunnel (`ssh -L`) or a proxy is such an other end: it has confirmed what the server has yet to get, and takes more in large steps. Over a slow link of that kind the wait can end while data moves, and the end is lost. For both, [**dp\_stream\_drain()**](group__pubsub.md#function-dp_stream_drain) first, with the time it may take.


(The wait needs a thread. In a process that cannot start one, the close runs here, asks once, and has no limit.)




**Parameters:**


* `ctx` A context the caller holds; NULL is a no-op. 



**Returns:**

DP\_OK, or as above if this was the last hold. It is also DP\_OK while another thread's call still has a hold, for the close is then that call's. 





        

<hr>



### function dp\_ctx\_retain 

_Hold a context, so that it outlives a destroy on another thread._ 
```
DP_NODISCARD int dp_ctx_retain (
    dp_pub_t * ctx
) 
```



Two threads can share a context: one blocked in a receive or a send, another that destroys it. What a destroy does to the first depends on where that thread is:



* **Inside a call: safe on its own.** Every send, receive, ack, end of stream, flush, drain and [**dp\_ctx\_delete\_stream()**](group__utils.md#function-dp_ctx_delete_stream) holds the context while it runs. The destroy closes the context and returns without waiting for the call. A receive returns [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed) within about one interrupt latency ([**dp\_interrupt\_latency\_ms()**](dp__interrupt_8h.md#function-dp_interrupt_latency_ms), 100 ms by default). A frame it was already being handed is still delivered; if that was a Pull's, its ack is refused and the broker redelivers it. A send, a flush or a drain that is waiting for the server returns [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed) as soon, and what it was sending may not have arrived. An ack runs to its own end. Whichever finishes last frees the context, and returns that much later: up to the second [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) can take.
* **Between two calls: it needs a hold.** A thread that will call again has only a pointer, which the destroy may have freed. Give that thread a hold BEFORE it can race the destroy; its next call then returns [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed) instead of reading freed memory.




A hold keeps the memory, not the socket's use: after the destroy every call is refused. It does not make one context safe for two senders, or two receivers, at once.


A second destroy of the same context does nothing, and is safe only while the caller still holds it. Without a hold the first may have freed it.




**Parameters:**


* `ctx` Any context, one the caller knows is still valid: not yet destroyed, or held by someone else. 



**Returns:**

DP\_OK, and the caller owes one [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release); [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed) if `ctx` is already destroyed, or DP\_ERR\_INVALID for NULL, and nothing is owed.



```
// header-code: no-run=needs a NATS broker on 127.0.0.1:4222
dp_sub_t *sub = dp_sub_create ("nats://127.0.0.1:4222/iq");
if (sub && dp_ctx_retain (sub) == DP_OK) // the receiving thread's hold
  {
    // ... start the thread here, passing it `sub`. It runs:
    //   while (dp_sub_recv (sub, &msg, &hdr) == DP_OK) ...
    //   dp_ctx_release (sub);
    dp_sub_destroy (sub); // returns at once; the receive is refused
    dp_ctx_release (sub); // the thread's, when its loop has ended
  }
```
 


        

<hr>



### function dp\_ctx\_set\_timestamp\_ns 

_Override the_ `timestamp_ns` _the NEXT send on_`ctx` _will stamp, instead of a fresh_[_**dp\_get\_timestamp\_ns()**_](group__utils.md#function-dp_get_timestamp_ns) _read._
```
void dp_ctx_set_timestamp_ns (
    dp_pub_t * ctx,
    uint64_t timestamp_ns
) 
```



One-shot: consumed (and cleared) by the very next send call on this context, also when that send is refused (an empty frame, one too large): a refused send leaves no timestamp for the one after it. Lets a hop that already knows a more precise or truer origin time (e.g. a value derived from [**dp\_sample\_clock\_stamp\_at()**](timing__core_8h.md#function-dp_sample_clock_stamp_at) over an upstream message's own header, or a passthrough of that upstream header's own `timestamp_ns`) propagate it downstream instead of every hop silently re-stamping "now" and losing the connection to when the samples actually occurred. `ctx` accepts any socket role (dp\_pub\_t / dp\_push\_t / dp\_req\_t / dp\_rep\_t are the same underlying context type).




**Parameters:**


* `ctx` Allocated send-capable context (any role). 
* `timestamp_ns` Nanoseconds since the UNIX epoch to stamp on the next send. 




        

<hr>



### function dp\_element\_size 

_Bytes per payload element for a frame of this kind._ 
```
size_t dp_element_size (
    dp_frame_kind_t kind,
    dp_sample_type_t format
) 
```



For DP\_KIND\_IQ that is [**dp\_sample\_size()**](group__utils.md#function-dp_sample_size) of `format`; for DP\_KIND\_TLM it is 16, one packed record, and `format` is not consulted because a record stream has no BLUE code.




**Parameters:**


* `kind` What the payload is (dp\_frame\_kind\_t). 
* `format` Sample format, for an I/Q frame. 



**Returns:**

Bytes per element, or 0 when the pair is not something this build can send or decode. 





        

<hr>



### function dp\_get\_timestamp\_ns 

_Return the current wall-clock time as nanoseconds since the UNIX epoch._ 
```
uint64_t dp_get_timestamp_ns (
    void
) 
```



Uses CLOCK\_REALTIME. Useful for timestamping samples before calling a send function, or for measuring round-trip latency.




**Returns:**

Nanoseconds since epoch. 





        

<hr>



### function dp\_host\_rep 

_This machine's byte-order tag:_ [_**DP\_REP\_LE**_](group__wire.md#define-dp_rep_le) _or_[_**DP\_REP\_BE**_](group__wire.md#define-dp_rep_be) _._
```
const char * dp_host_rep (
    void
) 
```



Four characters, not NUL-terminated. Derived at run time rather than compiled in, so a big-endian build tags its frames honestly instead of inheriting a constant nobody revisited.




**Returns:**

Pointer to a static 4-byte tag; never NULL, never freed. 





        

<hr>



### function dp\_sample\_size 

_Return the byte size of one complex sample for_ `type` _._
```
size_t dp_sample_size (
    dp_sample_type_t type
) 
```





**Parameters:**


* `type` Sample type enum value. 



**Returns:**

Byte count (e.g. 2 for CI8, 4 for CI16, 8 for CI32/CF32, 16 for CF64). 





        

<hr>



### function dp\_sample\_type\_is\_valid 

_True when_ `type` _is a sample type this build knows._
```
int dp_sample_type_is_valid (
    dp_sample_type_t type
) 
```



Derived from [**dp\_sample\_size()**](group__utils.md#function-dp_sample_size), so there is one table: a type with no size is not a type. Ask this rather than range-testing the enum  the values are append-only and a RETIRED one (2, the former CF128) sits inside the range while being invalid, so `type <= CF32` accepts a value nothing can send or decode.




**Parameters:**


* `type` Sample type enum value. 



**Returns:**

Non-zero when the type is known, 0 otherwise. 





        

<hr>



### function dp\_sample\_type\_str 

_Return a short string name for_ `type` _("CI8", "CI16", "CI32", "CF32", "CF64")._
```
const char * dp_sample_type_str (
    dp_sample_type_t type
) 
```





**Parameters:**


* `type` Sample type enum value. 



**Returns:**

Statically allocated, null-terminated string. 





        

<hr>



### function dp\_strerror 

_Return a human-readable description of an error code._ 
```
const char * dp_strerror (
    int err
) 
```





**Parameters:**


* `err` Negative error code returned by any dp\_\* function. 



**Returns:**

Statically allocated, null-terminated string. 





        

<hr>



### function dp\_sub\_reasm\_stats 

_Read_ `ctx's` _chunk-reassembly losses into_`out` _._
```
int dp_sub_reasm_stats (
    const dp_sub_t * ctx,
    dp_reasm_stats_t * out
) 
```



Only a SUB reassembles (PUB is the only role that chunks), so only a SUB's counts move; any other receiving context reads all zeros, as does a SUB that never received a chunked frame. A frame that IS returned is complete and exact. Chunks of two frames are not merged, because a frame is identified by its whole header (sequence, timestamp, rate, centre frequency, format) and its chunk geometry, not by its sequence alone  unless two publishers' headers are bit-identical, which the same explicit timestamp\_ns can make them (#2017).


Read it from the receiving thread: a receive in progress on another thread updates the counts without a lock.




**Parameters:**


* `ctx` Any receiving context; only a SUB's counts move. 
* `out` Filled on success. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID for a NULL argument.



```
// header-code: no-run=needs a NATS broker on 127.0.0.1:4222
dp_sub_t *sub = dp_sub_create ("nats://127.0.0.1:4222/iq");
dp_sub_set_timeout (sub, 1000);
dp_msg_t   *msg = NULL;
dp_header_t hdr;
if (sub && dp_sub_recv (sub, &msg, &hdr) == DP_OK)
  dp_msg_free (msg);
dp_reasm_stats_t st;
if (dp_sub_reasm_stats (sub, &st) == DP_OK && st.abandoned > 0)
  printf ("%llu partial frames given up\n",
          (unsigned long long)st.abandoned);
dp_sub_destroy (sub);
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_WORK\_QUEUE\_MAX\_ACK\_PENDING 

_Unacked frames a Pull consumer may hold before the server stops._ 
```
#define DP_WORK_QUEUE_MAX_ACK_PENDING `1000`
```



A Pull is an explicit-ack consumer: past this many frames delivered and not yet acked ([**dp\_msg\_ack()**](group__msg.md#function-dp_msg_ack)), the server hands out no NEW frames, only redeliveries of the pending ones, each an AckWait after the last. That is the backpressure a work queue applies to a slow consumer, and the reason a consumer that never acks stalls at exactly this count.


Python reads it as `doppler.stream.WORK_QUEUE_MAX_ACK_PENDING`, so a consumer that reasons about redeliveries names this value rather than restating it. 


        

<hr>



### define DP\_WORK\_QUEUE\_MAX\_AGE\_NS 

_Retention bound doppler gives a work queue it creates itself._ 
```
#define DP_WORK_QUEUE_MAX_AGE_NS `(3600LL * 1000000000LL)`
```



A work queue drops a frame when a consumer ACKS it, so a frame nobody consumes is kept forever  and the stream is file-backed. Created with no limits, a producer with no consumer is an unbounded disk sink (doppler#1136: 40 GB of residue from repeated test runs). An AGE bound is the one limit that cannot silently drop a frame a live consumer was about to take, unlike MaxBytes or MaxMsgs.


One hour, in nanoseconds. To choose differently, PRE-PROVISION the stream: doppler adopts an existing one as-is rather than reconfiguring it, which is how a Helm-created R=3 stream already works. 


        

<hr>

------------------------------


