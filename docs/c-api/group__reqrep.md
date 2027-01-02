

# Group reqrep



[**Modules**](modules.md) **>** [**reqrep**](group__reqrep.md)



[More...](#detailed-description)






































## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* | [**dp\_rep\_create**](#function-dp_rep_create) (const char \* endpoint) <br>_Create a Replier and connect to_ `endpoint` _._ |
|  int | [**dp\_rep\_destroy**](#function-dp_rep_destroy) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx) <br>_Destroy a Replier context and release all resources._  |
|  int | [**dp\_rep\_recv**](#function-dp_rep_recv) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, [**dp\_msg\_t**](group__types.md#typedef-dp_msg_t) \*\* msg, size\_t \* size) <br>_Block until an incoming request arrives on the Replier (zero-copy)._  |
|  int | [**dp\_rep\_recv\_signal**](#function-dp_rep_recv_signal) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, [**dp\_msg\_t**](group__types.md#typedef-dp_msg_t) \*\* msg, [**dp\_header\_t**](structdp__header__t.md) \* header) <br>_Receive a signal frame request (zero-copy)._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_rep\_send**](#function-dp_rep_send) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, const void \* data, size\_t size) <br>_Send the reply to the most recent request._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_rep\_send\_cf32**](#function-dp_rep_send_cf32) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, const float \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CF32 signal frame as a reply._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_rep\_send\_cf64**](#function-dp_rep_send_cf64) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, const double \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CF64 signal frame as a reply._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_rep\_send\_ci16**](#function-dp_rep_send_ci16) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, const int16\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI16 signal frame as a reply._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_rep\_send\_ci32**](#function-dp_rep_send_ci32) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, const int32\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI32 signal frame as a reply._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_rep\_send\_ci8**](#function-dp_rep_send_ci8) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, const int8\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI8 signal frame as a reply._  |
|  void | [**dp\_rep\_set\_timeout**](#function-dp_rep_set_timeout) ([**dp\_rep\_t**](group__types.md#typedef-dp_rep_t) \* ctx, int timeout\_ms) <br>_Set receive timeout for a Replier socket._  |
|  [**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* | [**dp\_req\_create**](#function-dp_req_create) (const char \* endpoint) <br>_Create a Requester and connect to_ `endpoint` _._ |
|  int | [**dp\_req\_destroy**](#function-dp_req_destroy) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx) <br>_Destroy a Requester context and release all resources._  |
|  int | [**dp\_req\_recv**](#function-dp_req_recv) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, [**dp\_msg\_t**](group__types.md#typedef-dp_msg_t) \*\* msg, size\_t \* size) <br>_Receive the reply to a previously sent request (zero-copy)._  |
|  int | [**dp\_req\_recv\_signal**](#function-dp_req_recv_signal) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, [**dp\_msg\_t**](group__types.md#typedef-dp_msg_t) \*\* msg, [**dp\_header\_t**](structdp__header__t.md) \* header) <br>_Receive a signal frame reply (zero-copy)._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_req\_send**](#function-dp_req_send) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, const void \* data, size\_t size) <br>_Send raw bytes as a request._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_req\_send\_cf32**](#function-dp_req_send_cf32) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, const float \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CF32 signal frame as a request._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_req\_send\_cf64**](#function-dp_req_send_cf64) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, const double \_Complex \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CF64 signal frame as a request._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_req\_send\_ci16**](#function-dp_req_send_ci16) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, const int16\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI16 signal frame as a request._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_req\_send\_ci32**](#function-dp_req_send_ci32) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, const int32\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI32 signal frame as a request._  |
|  [**DP\_NODISCARD**](clib__common_8h.md#define-dp_nodiscard) int | [**dp\_req\_send\_ci8**](#function-dp_req_send_ci8) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, const int8\_t \* samples, size\_t num\_samples, double sample\_rate, double center\_freq) <br>_Send CI8 signal frame as a request._  |
|  void | [**dp\_req\_set\_timeout**](#function-dp_req_set_timeout) ([**dp\_req\_t**](group__types.md#typedef-dp_req_t) \* ctx, int timeout\_ms) <br>_Set receive timeout for a Requester socket._  |




























## Detailed Description


Strict synchronous request/reply. The Requester sends a message and must call recv before sending again. Useful for control plane messages (e.g. tuning commands, metadata queries) and signal-frame RPC. 


    
## Public Functions Documentation




### function dp\_rep\_create 

_Create a Replier and connect to_ `endpoint` _._
```
dp_rep_t * dp_rep_create (
    const char * endpoint
) 
```



When this returns the server knows it, so a request sent from then on arrives.




**Parameters:**


* `endpoint` NATS endpoint, e.g. `"nats://127.0.0.1:4222/ctrl"`. 



**Returns:**

Non-NULL context on success, NULL on failure. 





        

<hr>



### function dp\_rep\_destroy 

_Destroy a Replier context and release all resources._ 
```
int dp_rep_destroy (
    dp_rep_t * ctx
) 
```



Does not wait for a send or receive in progress on another thread: see [**dp\_ctx\_retain()**](group__utils.md#function-dp_ctx_retain) for what happens to it.




**Parameters:**


* `ctx` Replier context (may be NULL). 



**Returns:**

What [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) returns: DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the server has not confirmed everything that was sent. 





        

<hr>



### function dp\_rep\_recv 

_Block until an incoming request arrives on the Replier (zero-copy)._ 
```
int dp_rep_recv (
    dp_rep_t * ctx,
    dp_msg_t ** msg,
    size_t * size
) 
```





**Parameters:**


* `ctx` Replier context. 
* `msg` Set to a zero-copy message handle. 
* `size` Set to the request byte count. 



**Returns:**

DP\_OK on success. 





        

<hr>



### function dp\_rep\_recv\_signal 

_Receive a signal frame request (zero-copy)._ 
```
int dp_rep_recv_signal (
    dp_rep_t * ctx,
    dp_msg_t ** msg,
    dp_header_t * header
) 
```





**Parameters:**


* `ctx` Replier context. 
* `msg` Set to a zero-copy message handle. 
* `header` Set to the frame metadata. 



**Returns:**

DP\_OK on success, DP\_ERR\_TIMEOUT on timeout, negative on error. 





        

<hr>



### function dp\_rep\_send 

_Send the reply to the most recent request._ 
```
DP_NODISCARD int dp_rep_send (
    dp_rep_t * ctx,
    const void * data,
    size_t size
) 
```





**Parameters:**


* `ctx` Replier context. 
* `data` Pointer to reply payload bytes. 
* `size` Byte count. 



**Returns:**

DP\_OK on success, negative error code on failure; DP\_ERR\_TOO\_LARGE, with nothing sent, when `size` is above INT\_MAX, the most one NATS message can carry. It is refused before narrowing to nats.c's int length, which sent a truncated or empty message with DP\_OK. 





        

<hr>



### function dp\_rep\_send\_cf32 

_Send CF32 signal frame as a reply._ 
```
DP_NODISCARD int dp_rep_send_cf32 (
    dp_rep_t * ctx,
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



### function dp\_rep\_send\_cf64 

_Send CF64 signal frame as a reply._ 
```
DP_NODISCARD int dp_rep_send_cf64 (
    dp_rep_t * ctx,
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



### function dp\_rep\_send\_ci16 

_Send CI16 signal frame as a reply._ 
```
DP_NODISCARD int dp_rep_send_ci16 (
    dp_rep_t * ctx,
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



### function dp\_rep\_send\_ci32 

_Send CI32 signal frame as a reply._ 
```
DP_NODISCARD int dp_rep_send_ci32 (
    dp_rep_t * ctx,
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



### function dp\_rep\_send\_ci8 

_Send CI8 signal frame as a reply._ 
```
DP_NODISCARD int dp_rep_send_ci8 (
    dp_rep_t * ctx,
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



### function dp\_rep\_set\_timeout 

_Set receive timeout for a Replier socket._ 
```
void dp_rep_set_timeout (
    dp_rep_t * ctx,
    int timeout_ms
) 
```





**Parameters:**


* `ctx` Replier context. 
* `timeout_ms` Timeout in milliseconds (-1 = infinite). 




        

<hr>



### function dp\_req\_create 

_Create a Requester and connect to_ `endpoint` _._
```
dp_req_t * dp_req_create (
    const char * endpoint
) 
```





**Parameters:**


* `endpoint` NATS endpoint, e.g. `"nats://127.0.0.1:4222/ctrl"`. 



**Returns:**

Non-NULL context on success, NULL on failure. 





        

<hr>



### function dp\_req\_destroy 

_Destroy a Requester context and release all resources._ 
```
int dp_req_destroy (
    dp_req_t * ctx
) 
```



Does not wait for a send or receive in progress on another thread: see [**dp\_ctx\_retain()**](group__utils.md#function-dp_ctx_retain) for what happens to it.




**Parameters:**


* `ctx` Requester context (may be NULL). 



**Returns:**

What [**dp\_ctx\_release()**](group__utils.md#function-dp_ctx_release) returns: DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the server has not confirmed everything that was sent. 





        

<hr>



### function dp\_req\_recv 

_Receive the reply to a previously sent request (zero-copy)._ 
```
int dp_req_recv (
    dp_req_t * ctx,
    dp_msg_t ** msg,
    size_t * size
) 
```



Either side may start first. While the server says that nobody replies on the subject, this sends the request again every 100 ms, so a Replier that starts has it at once. It never arrives twice: a Replier that took the request and is silent is waited for and not asked again, for it may have carried the request out.


[**dp\_stream\_interrupt()**](group__interrupt.md#function-dp_stream_interrupt), Ctrl+C and a destroy on another thread end the wait as they end every other, also while the server hangs or is gone. A server that is gone or does not answer is waited for too: for 10 s, or until the time limit, if that is shorter. If it comes back in time, the wait goes on. But if the connection broke just while the request was under way, nobody knows whether it arrived, and it is not sent again. A receive without a limit can then wait forever. A time limit is the cure: send again after it.


After a receive that waited and got no answer, a new send throws away the answers to everything sent before it. So it does after a send that failed once its request was out. Without that, each answer is handed out in the order of the requests, also when several were sent ahead. A program that sends at a steady pace polls with a limit of 0, which gives nothing up, or takes a limit longer than an answer takes: a short one loses the answers that are still under way.




**Parameters:**


* `ctx` Requester context. 
* `msg` Set to a zero-copy message handle. 
* `size` Set to the reply byte count. 



**Returns:**

DP\_OK on success, DP\_ERR\_TIMEOUT on timeout, negative on error. After a timeout [**dp\_ctx\_last\_error()**](group__utils.md#function-dp_ctx_last_error) says so if nobody replies. The request is kept then, and the next receive goes on with it. 





        

<hr>



### function dp\_req\_recv\_signal 

_Receive a signal frame reply (zero-copy)._ 
```
int dp_req_recv_signal (
    dp_req_t * ctx,
    dp_msg_t ** msg,
    dp_header_t * header
) 
```



Waits for a Replier to start, and throws late answers away, as [**dp\_req\_recv()**](group__reqrep.md#function-dp_req_recv) does.




**Parameters:**


* `ctx` Requester context. 
* `msg` Set to a zero-copy message handle. 
* `header` Set to the frame metadata. 



**Returns:**

DP\_OK on success, DP\_ERR\_TIMEOUT on timeout, negative on error. 





        

<hr>



### function dp\_req\_send 

_Send raw bytes as a request._ 
```
DP_NODISCARD int dp_req_send (
    dp_req_t * ctx,
    const void * data,
    size_t size
) 
```



The Requester keeps a copy until the reply is there or the next send replaces it: see [**dp\_req\_recv()**](group__reqrep.md#function-dp_req_recv). Requests may be sent ahead once a Replier runs. While nobody replies, only one can wait: the next send sends nothing and returns DP\_ERR\_NO\_REPLIER, until the first one's answer is there or a receive gave it up.




**Parameters:**


* `ctx` Requester context. 
* `data` Pointer to payload bytes. 
* `size` Byte count. 



**Returns:**

DP\_OK on success, negative error code on failure; DP\_ERR\_NO\_REPLIER, with nothing sent, as above; DP\_ERR\_TOO\_LARGE, with nothing sent, when `size` is above INT\_MAX, the most one NATS message can carry. It is refused before narrowing to nats.c's int length, which sent a truncated or empty message with DP\_OK. 





        

<hr>



### function dp\_req\_send\_cf32 

_Send CF32 signal frame as a request._ 
```
DP_NODISCARD int dp_req_send_cf32 (
    dp_req_t * ctx,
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



### function dp\_req\_send\_cf64 

_Send CF64 signal frame as a request._ 
```
DP_NODISCARD int dp_req_send_cf64 (
    dp_req_t * ctx,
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



### function dp\_req\_send\_ci16 

_Send CI16 signal frame as a request._ 
```
DP_NODISCARD int dp_req_send_ci16 (
    dp_req_t * ctx,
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



### function dp\_req\_send\_ci32 

_Send CI32 signal frame as a request._ 
```
DP_NODISCARD int dp_req_send_ci32 (
    dp_req_t * ctx,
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



### function dp\_req\_send\_ci8 

_Send CI8 signal frame as a request._ 
```
DP_NODISCARD int dp_req_send_ci8 (
    dp_req_t * ctx,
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



### function dp\_req\_set\_timeout 

_Set receive timeout for a Requester socket._ 
```
void dp_req_set_timeout (
    dp_req_t * ctx,
    int timeout_ms
) 
```





**Parameters:**


* `ctx` Requester context. 
* `timeout_ms` Timeout in milliseconds (-1 = infinite, 0 = a look, which waits for nothing). 




        

<hr>

------------------------------


