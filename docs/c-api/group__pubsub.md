

# Group pubsub



[**Modules**](modules.md) **>** [**pubsub**](group__pubsub.md)



[More...](#detailed-description)






































## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* | [**dp\_pub\_create**](#function-dp_pub_create) (const char \* endpoint, [**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) sample\_type) <br>_Create a Publisher and connect to_ `endpoint` _._ |
|  [**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* | [**dp\_pub\_create\_tlm**](#function-dp_pub_create_tlm) (const char \* endpoint) <br>_Create a Publisher that emits telemetry frames._  |
|  int | [**dp\_pub\_destroy**](#function-dp_pub_destroy) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx) <br>_Destroy a Publisher context and release all resources._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_flush**](#function-dp_pub_flush) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, int timeout\_ms) <br>_Wait until the server has everything published so far._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_cf32**](#function-dp_pub_send_cf32) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, const float \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send an array of CF32 samples via a Publisher._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_cf64**](#function-dp_pub_send_cf64) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, const double \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send an array of CF64 samples via a Publisher._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_ci16**](#function-dp_pub_send_ci16) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, const int16\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send an array of CI16 samples via a Publisher._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_ci32**](#function-dp_pub_send_ci32) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, const int32\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send an array of CI32 samples via a Publisher._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_ci8**](#function-dp_pub_send_ci8) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, const int8\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send an array of CI8 samples via a Publisher._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_eos**](#function-dp_pub_send_eos) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx) <br>_Tell subscribers the stream has ended._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_pub\_send\_tlm16**](#function-dp_pub_send_tlm16) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, const void \* records, size\_t num\_records, double sample\_rate, double center\_freq) <br>_Send an array of 16-byte telemetry records via a Publisher._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_stream\_drain**](#function-dp_stream_drain) ([**dp\_pub\_t**](group__types.md#typedef-dp_pub_t) \* ctx, int timeout\_ms) <br>_Shut a context down gracefully: drain, then closed._  |
|  [**dp\_sub\_t**](group__types.md#typedef-dp_sub_t) \* | [**dp\_sub\_create**](#function-dp_sub_create) (const char \* endpoint) <br>_Create a Subscriber and connect to_ `endpoint` _._ |
|  int | [**dp\_sub\_destroy**](#function-dp_sub_destroy) ([**dp\_sub\_t**](group__types.md#typedef-dp_sub_t) \* ctx) <br>_Destroy a Subscriber context and release all resources._  |
|  int | [**dp\_sub\_recv**](#function-dp_sub_recv) ([**dp\_sub\_t**](group__types.md#typedef-dp_sub_t) \* ctx, [**dp\_msg\_t**](group__types.md#typedef-dp_msg_t) \*\* msg, [**dp\_header\_t**](structdp__header__t.md) \* header) <br>_Receive one frame from a Subscriber socket (zero-copy)._  |
|  void | [**dp\_sub\_set\_timeout**](#function-dp_sub_set_timeout) ([**dp\_sub\_t**](group__types.md#typedef-dp_sub_t) \* ctx, int timeout\_ms) <br>_Set receive timeout for a Subscriber socket._  |




























## Detailed Description


The Publisher publishes to a subject and fans out every message to all connected Subscribers. Subscribers subscribe and receive every frame published after they connect — a slow or absent subscriber simply misses frames (core NATS PUB/SUB has no queuing/replay). 


    
## Public Functions Documentation




### function dp\_pub\_create 

_Create a Publisher and connect to_ `endpoint` _._
```
dp_pub_t * dp_pub_create (
    const char * endpoint,
    dp_sample_type_t sample_type
) 
```





**Parameters:**


* `endpoint` NATS endpoint, e.g. `"nats://127.0.0.1:4222/iq"`. 
* `sample_type` Sample format that will be sent. 



**Returns:**

Non-NULL context on success, NULL on failure. 





        

<hr>



### function dp\_pub\_create\_tlm 

_Create a Publisher that emits telemetry frames._ 
```
dp_pub_t * dp_pub_create_tlm (
    const char * endpoint
) 
```



A separate constructor because DP\_KIND\_TLM is a frame kind rather than a sample format: there is no BLUE code to pass to [**dp\_pub\_create()**](group__pubsub.md#function-dp_pub_create), and a publisher that emits records does not also emit I/Q. Send with [**dp\_pub\_send\_tlm16()**](group__pubsub.md#function-dp_pub_send_tlm16).




**Parameters:**


* `endpoint` `nats://host:port/subject`. 



**Returns:**

Publisher handle, or NULL on failure. 





        

<hr>



### function dp\_pub\_destroy 

_Destroy a Publisher context and release all resources._ 
```
int dp_pub_destroy (
    dp_pub_t * ctx
) 
```



Does not wait for a send, flush or drain in progress on another thread: see [**dp\_ctx\_retain()**](group__utils.md#function-dp_ctx_retain) for what happens to it.




**Parameters:**


* `ctx` Publisher context (may be NULL). 



**Returns:**

What [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) returns: DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the server has not confirmed everything that was sent. 





        

<hr>



### function dp\_pub\_flush 

_Wait until the server has everything published so far._ 
```
DP_NODISCARD int dp_pub_flush (
    dp_pub_t * ctx,
    int timeout_ms
) 
```



`dp_pub_send_*` hands the frame to the client and returns; the client writes it in the background. That is what makes publishing fast, and it means "the send returned" is not "the server has it". This waits for a round trip, so when it returns DP\_OK everything published before it has arrived.


You do NOT need this before a destroy, which waits for the same answer: see [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release). Call it for a time limit of your own.


It is also the only way to ask the question WITHOUT closing: a long-lived publisher that wants "everything up to here is on the
server" has nothing else to call. (PUSH does not need it — the JetStream publish is server-acked before it returns — and REQ/REP flush on every message already.)


**A drained shutdown does not need one.** [**dp\_stream\_drain()**](group__pubsub.md#function-dp_stream_drain) ends with this same flush as its final phase, so flush belongs at checkpoints a drain does not cover — confirming a batch is on the server before treating it as complete — not in front of a drain.




**Parameters:**


* `ctx` Any send-capable context (dp\_pub\_t / dp\_push\_t / dp\_req\_t / dp\_rep\_t are the same underlying type). 
* `timeout_ms` How long to wait; &lt;= 0 uses 2000 ms. 



**Returns:**

DP\_OK when the server has it, [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) if the budget ran out with data still pending, [**DP\_ERR\_SEND**](clib__common_8h.md#define-dp_err_send) if the connection has broken since the server's last answer with something on its way, which may be lost, DP\_ERR\_INTERRUPTED at a stop, DP\_ERR\_INVALID for a NULL context. With a stop already pending it still tries, for 1 s at most, and so it does in a Python program that Ctrl+C is ending. A send, a flush, a drain and the destroy have that second together. 





        

<hr>



### function dp\_pub\_send\_cf32 

_Send an array of CF32 samples via a Publisher._ 
```
DP_NODISCARD int dp_pub_send_cf32 (
    dp_pub_t * ctx,
    const float _Complex * samples,
    size_t num_samples,
    double sample_rate,
    double center_freq
) 
```





**Parameters:**


* `ctx` The sending context the function's prefix names: a Publisher, Push, Request or Reply socket. 
* `samples` The samples, in the type the function's suffix names: for ci8/ci16/ci32, interleaved integer I/Q pairs, 2×num\_samples elements; for cf32/cf64, num\_samples complex values. 
* `num_samples` Number of complex samples. 
* `sample_rate` Sample rate in Hz. 
* `center_freq` Centre frequency in Hz. 



**Returns:**

DP\_OK (0) on success, negative error code on failure; DP\_ERR\_INTERRUPTED when a stop came while it waited for a server that had stopped reading; DP\_ERR\_TOO\_LARGE when the payload, num\_samples times the element size, would not fit the header's 32-bit payload\_bytes. The limit is checked before multiplying, so a count whose byte size wraps is refused, not sent.   





        

<hr>



### function dp\_pub\_send\_cf64 

_Send an array of CF64 samples via a Publisher._ 
```
DP_NODISCARD int dp_pub_send_cf64 (
    dp_pub_t * ctx,
    const double _Complex * samples,
    size_t num_samples,
    double sample_rate,
    double center_freq
) 
```





**Parameters:**


* `ctx` The sending context the function's prefix names: a Publisher, Push, Request or Reply socket. 
* `samples` The samples, in the type the function's suffix names: for ci8/ci16/ci32, interleaved integer I/Q pairs, 2×num\_samples elements; for cf32/cf64, num\_samples complex values. 
* `num_samples` Number of complex samples. 
* `sample_rate` Sample rate in Hz. 
* `center_freq` Centre frequency in Hz. 



**Returns:**

DP\_OK (0) on success, negative error code on failure; DP\_ERR\_INTERRUPTED when a stop came while it waited for a server that had stopped reading; DP\_ERR\_TOO\_LARGE when the payload, num\_samples times the element size, would not fit the header's 32-bit payload\_bytes. The limit is checked before multiplying, so a count whose byte size wraps is refused, not sent.   





        

<hr>



### function dp\_pub\_send\_ci16 

_Send an array of CI16 samples via a Publisher._ 
```
DP_NODISCARD int dp_pub_send_ci16 (
    dp_pub_t * ctx,
    const int16_t * samples,
    size_t num_samples,
    double sample_rate,
    double center_freq
) 
```





**Parameters:**


* `ctx` The sending context the function's prefix names: a Publisher, Push, Request or Reply socket. 
* `samples` The samples, in the type the function's suffix names: for ci8/ci16/ci32, interleaved integer I/Q pairs, 2×num\_samples elements; for cf32/cf64, num\_samples complex values. 
* `num_samples` Number of complex samples. 
* `sample_rate` Sample rate in Hz. 
* `center_freq` Centre frequency in Hz. 



**Returns:**

DP\_OK (0) on success, negative error code on failure; DP\_ERR\_INTERRUPTED when a stop came while it waited for a server that had stopped reading; DP\_ERR\_TOO\_LARGE when the payload, num\_samples times the element size, would not fit the header's 32-bit payload\_bytes. The limit is checked before multiplying, so a count whose byte size wraps is refused, not sent.   





        

<hr>



### function dp\_pub\_send\_ci32 

_Send an array of CI32 samples via a Publisher._ 
```
DP_NODISCARD int dp_pub_send_ci32 (
    dp_pub_t * ctx,
    const int32_t * samples,
    size_t num_samples,
    double sample_rate,
    double center_freq
) 
```





**Parameters:**


* `ctx` The sending context the function's prefix names: a Publisher, Push, Request or Reply socket. 
* `samples` The samples, in the type the function's suffix names: for ci8/ci16/ci32, interleaved integer I/Q pairs, 2×num\_samples elements; for cf32/cf64, num\_samples complex values. 
* `num_samples` Number of complex samples. 
* `sample_rate` Sample rate in Hz. 
* `center_freq` Centre frequency in Hz. 



**Returns:**

DP\_OK (0) on success, negative error code on failure; DP\_ERR\_INTERRUPTED when a stop came while it waited for a server that had stopped reading; DP\_ERR\_TOO\_LARGE when the payload, num\_samples times the element size, would not fit the header's 32-bit payload\_bytes. The limit is checked before multiplying, so a count whose byte size wraps is refused, not sent. 





        

<hr>



### function dp\_pub\_send\_ci8 

_Send an array of CI8 samples via a Publisher._ 
```
DP_NODISCARD int dp_pub_send_ci8 (
    dp_pub_t * ctx,
    const int8_t * samples,
    size_t num_samples,
    double sample_rate,
    double center_freq
) 
```





**Parameters:**


* `ctx` The sending context the function's prefix names: a Publisher, Push, Request or Reply socket. 
* `samples` The samples, in the type the function's suffix names: for ci8/ci16/ci32, interleaved integer I/Q pairs, 2×num\_samples elements; for cf32/cf64, num\_samples complex values. 
* `num_samples` Number of complex samples. 
* `sample_rate` Sample rate in Hz. 
* `center_freq` Centre frequency in Hz. 



**Returns:**

DP\_OK (0) on success, negative error code on failure; DP\_ERR\_INTERRUPTED when a stop came while it waited for a server that had stopped reading; DP\_ERR\_TOO\_LARGE when the payload, num\_samples times the element size, would not fit the header's 32-bit payload\_bytes. The limit is checked before multiplying, so a count whose byte size wraps is refused, not sent.   





        

<hr>



### function dp\_pub\_send\_eos 

_Tell subscribers the stream has ended._ 
```
DP_NODISCARD int dp_pub_send_eos (
    dp_pub_t * ctx
) 
```



Publishes a zero-payload DP\_KIND\_EOS frame. A receiving `*_recv` reports [**DP\_ERR\_EOF**](clib__common_8h.md#define-dp_err_eof) instead of handing back an empty frame, so a consumer learns the sender finished rather than inferring it from silence — which is the inference this whole contract exists to remove.


**Send it before [**dp\_stream\_drain()**](group__pubsub.md#function-dp_stream_drain), not after.** A drain cannot be reversed and refuses sends once it reaches its publish-flushing phase, so an EOS issued after one may simply not go. The ordered shutdown is: stop producing, send EOS, drain, destroy.


**With a server that has stopped reading it waits for room, as a send does.** A stop that is still set gives the whole ending 1 s: see [**dp\_pub\_flush()**](group__pubsub.md#function-dp_pub_flush). After [**dp\_resume()**](dp__interrupt_8h.md#function-dp_resume), a second stop is what ends a [**dp\_pub\_send\_eos()**](group__pubsub.md#function-dp_pub_send_eos) that cannot get out, and the drain ends at its limit.


**What it does NOT promise.** PUB/SUB is at-most-once (§9), so this frame can be dropped like any other: it turns the common case from "wait forever" into "finish promptly", not from unreliable into guaranteed, and a subscriber that must not hang on a lost marker still needs a timeout. PUSH/PULL delivers it at-least-once, so it may arrive more than once and a handler must be idempotent.




**Parameters:**


* `ctx` Any send-capable context. 



**Returns:**

DP\_OK once handed to the client, [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) for a NULL context, [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed) if the context is already draining or closed. 





        

<hr>



### function dp\_pub\_send\_tlm16 

_Send an array of 16-byte telemetry records via a Publisher._ 
```
DP_NODISCARD int dp_pub_send_tlm16 (
    dp_pub_t * ctx,
    const void * records,
    size_t num_records,
    double sample_rate,
    double center_freq
) 
```



The payload is `num_records` packed [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) (see [**dp\_tlm/dp\_tlm\_core.h**](dp__tlm__core_8h.md)) — the header's num\_samples counts records and its kind is DP\_KIND\_TLM. Kept `const void *` so the wire layer stays decoupled from the telemetry component; the dp\_tlm\_sink\_\* helper ([**stream/tlm\_sink.h**](tlm__sink_8h.md)) is the intended caller.




**Parameters:**


* `ctx` Publisher context. 
* `records` Packed 16-byte records. 
* `num_records` Record count. 
* `sample_rate` Wire-header field; 0.0 if not meaningful. 
* `center_freq` Wire-header field; 0.0 if not meaningful. 



**Returns:**

DP\_OK (0) on success, negative error code on failure. 





        

<hr>



### function dp\_stream\_drain 

_Shut a context down gracefully: drain, then closed._ 
```
DP_NODISCARD int dp_stream_drain (
    dp_pub_t * ctx,
    int timeout_ms
) 
```



The ordered shutdown, and the one a signal handler's exit path wants. The client stops accepting new deliveries, lets what is in flight finish, flushes everything pending, and then closes.


**It waits for the connection to reach CLOSED before returning**, and that is the part worth having in the library rather than in every caller: `natsConnection_Drain` returns immediately and does the work in the background, so a process that exits when it returns abandons exactly the work the drain was for. Getting that wrong looks like success.


Against [**dp\_pub\_flush()**](group__pubsub.md#function-dp_pub_flush): flush answers "does the server have what I
published", and the context keeps working afterwards. Drain answers "let everything finish, then stop", and the context is finished when it returns — call the matching `*_destroy` next, which is then just the free.


**Drain last, after your application has stopped producing.** A drain cannot be reversed, and a send issued while one is in progress is racing its phases: it may slip through while subscriptions drain, or be refused once the connection reaches its publish-flushing phase. Do not publish a "shutting down" notice after calling this and assume it went.


Because this waits for CLOSED, a single-threaded caller does not have to reason about that race: once it has returned, a send is refused with [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed), deterministically. The race is real only for a thread still publishing while another drains.


Size `timeout_ms` to the slowest thing the drain has to wait for, with margin: cutting a drain off mid-write every deploy is worse than waiting. doppler's own receive is synchronous — there is no message handler to finish — so the wait is dominated by flushing whatever is still buffered, and the 5 s default is generous for a link that is keeping up. A slow or congested link, or a large backlog, wants more.




**Parameters:**


* `ctx` Any context. 
* `timeout_ms` How long to wait for CLOSED; &lt;= 0 uses 5000 ms. 



**Returns:**

DP\_OK once closed, [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) if the budget ran out before the server had everything (destroy the context next: that waits for the rest as long as data is moving), [**DP\_ERR\_SEND**](clib__common_8h.md#define-dp_err_send) if the connection has broken since the server's last answer with something on its way, DP\_ERR\_INTERRUPTED at a stop, DP\_ERR\_INVALID for a NULL context. With a stop already pending it still tries, for 1 s at most. 





        

<hr>



### function dp\_sub\_create 

_Create a Subscriber and connect to_ `endpoint` _._
```
dp_sub_t * dp_sub_create (
    const char * endpoint
) 
```



Subscribes to all topics (empty topic filter). When this returns the server knows the subscription, so what is sent from then on arrives.




**Parameters:**


* `endpoint` NATS endpoint, e.g. `"nats://127.0.0.1:4222/iq"`. 



**Returns:**

Non-NULL context on success, NULL on failure. 





        

<hr>



### function dp\_sub\_destroy 

_Destroy a Subscriber context and release all resources._ 
```
int dp_sub_destroy (
    dp_sub_t * ctx
) 
```



Does not wait for a receive in progress on another thread: see [**dp\_ctx\_retain()**](group__utils.md#function-dp_ctx_retain) for what happens to it.




**Parameters:**


* `ctx` Subscriber context (may be NULL). 



**Returns:**

What [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) returns: DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the server has not confirmed everything that was sent. 





        

<hr>



### function dp\_sub\_recv 

_Receive one frame from a Subscriber socket (zero-copy)._ 
```
int dp_sub_recv (
    dp_sub_t * ctx,
    dp_msg_t ** msg,
    dp_header_t * header
) 
```



On success, `*msg` is set to a message handle whose data buffer is valid until [**dp\_msg\_free()**](group__msg.md#function-dp_msg_free) is called. Use [**dp\_msg\_data()**](group__msg.md#function-dp_msg_data) to access the sample pointer.




**Parameters:**


* `ctx` Subscriber context. 
* `msg` Set to a zero-copy message handle. 
* `header` Set to the frame metadata. 



**Returns:**

DP\_OK on success, [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) on timeout, [**DP\_ERR\_EOF**](clib__common_8h.md#define-dp_err_eof) when the sender has finished (no message is produced, so there is nothing to free), [**DP\_ERR\_CLOSED**](clib__common_8h.md#define-dp_err_closed) when the context is destroyed on another thread meanwhile, negative on error. 





        

<hr>



### function dp\_sub\_set\_timeout 

_Set receive timeout for a Subscriber socket._ 
```
void dp_sub_set_timeout (
    dp_sub_t * ctx,
    int timeout_ms
) 
```



One [**dp\_sub\_recv()**](group__pubsub.md#function-dp_sub_recv) has ONE deadline, however many messages it reads: a chunked frame takes several, and the timeout bounds them all. Once the deadline has passed, a message already queued is not taken  it waits for the next call. The clock is the NATS client's own (nats\_Now(): the wall clock, in milliseconds), the one its waits are timed with. A timeout of 0 still looks once, for 1 ms.




**Parameters:**


* `ctx` Subscriber context. 
* `timeout_ms` Timeout in milliseconds (-1 = infinite, 0 = non-blocking). 




        

<hr>

------------------------------


