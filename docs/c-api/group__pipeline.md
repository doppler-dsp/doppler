

# Group pipeline



[**Modules**](modules.md) **>** [**pipeline**](group__pipeline.md)



[More...](#detailed-description)






































## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_pull\_t**](group__types.md#typedef-dp_pull_t) \* | [**dp\_pull\_create**](#function-dp_pull_create) (const char \* endpoint) <br>_Create a Pull consumer and connect to_ `endpoint` _._ |
|  int | [**dp\_pull\_destroy**](#function-dp_pull_destroy) ([**dp\_pull\_t**](group__types.md#typedef-dp_pull_t) \* ctx) <br>_Destroy a Pull context and release all resources._  |
|  int | [**dp\_pull\_recv**](#function-dp_pull_recv) ([**dp\_pull\_t**](group__types.md#typedef-dp_pull_t) \* ctx, [**dp\_msg\_t**](group__types.md#typedef-dp_msg_t) \*\* msg, [**dp\_header\_t**](structdp__header__t.md) \* header) <br>_Receive one frame from a Pull socket (zero-copy)._  |
|  void | [**dp\_pull\_set\_timeout**](#function-dp_pull_set_timeout) ([**dp\_pull\_t**](group__types.md#typedef-dp_pull_t) \* ctx, int timeout\_ms) <br>_Set receive timeout for a Pull socket._  |
|  [**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* | [**dp\_push\_create**](#function-dp_push_create) (const char \* endpoint, [**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) sample\_type) <br>_Create a Push producer and connect to_ `endpoint` _._ |
|  int | [**dp\_push\_destroy**](#function-dp_push_destroy) ([**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* ctx) <br>_Destroy a Push context and release all resources._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_push\_send\_cf32**](#function-dp_push_send_cf32) ([**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* ctx, const float \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CF32 samples via a Push socket._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_push\_send\_cf64**](#function-dp_push_send_cf64) ([**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* ctx, const double \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CF64 samples via a Push socket._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_push\_send\_ci16**](#function-dp_push_send_ci16) ([**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* ctx, const int16\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI16 samples via a Push socket._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_push\_send\_ci32**](#function-dp_push_send_ci32) ([**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* ctx, const int32\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI32 samples via a Push socket._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_push\_send\_ci8**](#function-dp_push_send_ci8) ([**dp\_push\_t**](group__types.md#typedef-dp_push_t) \* ctx, const int8\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI8 samples via a Push socket._  |




























## Detailed Description


Push sockets distribute work across all connected Pull workers in a round-robin fashion. Unlike PUB/SUB, each frame is delivered to exactly one Pull consumer. 


    
## Public Functions Documentation




### function dp\_pull\_create 

_Create a Pull consumer and connect to_ `endpoint` _._
```
dp_pull_t * dp_pull_create (
    const char * endpoint
) 
```



On the NATS work-queue tier a worker may start before any producer: it provisions the JetStream work-queue stream itself, with the same configuration [**dp\_push\_create()**](group__pipeline.md#function-dp_push_create) would, and adopts a stream that already exists (including a pre-provisioned one) as-is.




**Parameters:**


* `endpoint` NATS endpoint, e.g. `"nats://127.0.0.1:4222/work"`. 



**Returns:**

Non-NULL context on success, NULL on failure. 





        

<hr>



### function dp\_pull\_destroy 

_Destroy a Pull context and release all resources._ 
```
int dp_pull_destroy (
    dp_pull_t * ctx
) 
```



Does not wait for a receive in progress on another thread: see [**dp\_ctx\_retain()**](group__utils.md#function-dp_ctx_retain) for what happens to it.




**Parameters:**


* `ctx` Pull context (may be NULL). 



**Returns:**

What [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) returns: DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the server has not confirmed everything that was sent. 





        

<hr>



### function dp\_pull\_recv 

_Receive one frame from a Pull socket (zero-copy)._ 
```
int dp_pull_recv (
    dp_pull_t * ctx,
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



### function dp\_pull\_set\_timeout 

_Set receive timeout for a Pull socket._ 
```
void dp_pull_set_timeout (
    dp_pull_t * ctx,
    int timeout_ms
) 
```





**Parameters:**


* `ctx` Pull context. 
* `timeout_ms` Timeout in milliseconds (-1 = infinite, 0 = non-blocking). 




        

<hr>



### function dp\_push\_create 

_Create a Push producer and connect to_ `endpoint` _._
```
dp_push_t * dp_push_create (
    const char * endpoint,
    dp_sample_type_t sample_type
) 
```





**Parameters:**


* `endpoint` NATS endpoint, e.g. `"nats://127.0.0.1:4222/work"`. 
* `sample_type` Sample format that will be sent. 



**Returns:**

Non-NULL context on success, NULL on failure.




**Note:**

On the NATS (`nats://`) work-queue tier the per-frame payload must fit one message: `header + data <= server max_payload` (default 1 MiB). Unlike PUB/SUB, PUSH does not chunk (the work-queue load-balances frames across workers, which cannot reassemble a split frame), so an oversized `dp_push_send_*` returns [**DP\_ERR\_TOO\_LARGE**](clib__common_8h.md#define-dp_err_too_large). Raise the broker `max_payload` for larger durable frames, or use PUB/SUB (which chunks). 





        

<hr>



### function dp\_push\_destroy 

_Destroy a Push context and release all resources._ 
```
int dp_push_destroy (
    dp_push_t * ctx
) 
```



Does not wait for a send in progress on another thread: see [**dp\_ctx\_retain()**](group__utils.md#function-dp_ctx_retain) for what happens to it.




**Parameters:**


* `ctx` Push context (may be NULL). 



**Returns:**

What [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) returns: DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the server has not confirmed everything that was sent. 





        

<hr>



### function dp\_push\_send\_cf32 

_Send CF32 samples via a Push socket._ 
```
DP_NODISCARD int dp_push_send_cf32 (
    dp_push_t * ctx,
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



### function dp\_push\_send\_cf64 

_Send CF64 samples via a Push socket._ 
```
DP_NODISCARD int dp_push_send_cf64 (
    dp_push_t * ctx,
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



### function dp\_push\_send\_ci16 

_Send CI16 samples via a Push socket._ 
```
DP_NODISCARD int dp_push_send_ci16 (
    dp_push_t * ctx,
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



### function dp\_push\_send\_ci32 

_Send CI32 samples via a Push socket._ 
```
DP_NODISCARD int dp_push_send_ci32 (
    dp_push_t * ctx,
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



### function dp\_push\_send\_ci8 

_Send CI8 samples via a Push socket._ 
```
DP_NODISCARD int dp_push_send_ci8 (
    dp_push_t * ctx,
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

------------------------------


