

# File dp\_live\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_live**](dir_a97bb27cfdedd14a0f8ccc2ee38f68fd.md) **>** [**dp\_live\_core.h**](dp__live__core_8h.md)

[Go to the source code of this file](dp__live__core_8h_source.md)

_Live values: a program publishes named values, and a screen in the same program or in another one shows them._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct dp\_live | [**dp\_live\_t**](#typedef-dp_live_t)  <br>_A live view: a program's values, or those of one item in it (_ [_**dp\_live\_item()**_](dp__live__core_8h.md#function-dp_live_item) _). Opaque._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_live\_behind**](#function-dp_live_behind) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live, double seconds) <br>_Report how far the program is behind its input:_ `input.behind` _._ |
|  [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* | [**dp\_live\_create**](#function-dp_live_create) (const char \* where) <br>_Start publishing at_ `where` _._ |
|  void | [**dp\_live\_destroy**](#function-dp_live_destroy) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live) <br>_Send the values as they are now, and free everything._  |
|  [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* | [**dp\_live\_item**](#function-dp_live_item) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live, const char \* prefix, size\_t i) <br>_The place for the values of one item: a receiver of several._  |
|  int | [**dp\_live\_lost**](#function-dp_live_lost) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live, uint64\_t n) <br>_Report that samples of the input never reached the receiver._  |
|  void | [**dp\_live\_make\_due**](#function-dp_live_make_due) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live) <br>_Make the next message due now, whatever the time._  |
|  [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* | [**dp\_live\_open**](#function-dp_live_open) (const char \* where, const char \*\* why) <br>_Read what another program publishes at_ `where` _._ |
|  const char \* | [**dp\_live\_path**](#function-dp_live_path) (const [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live) <br>_The file's path._  |
|  const char \* | [**dp\_live\_problem**](#function-dp_live_problem) (const [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live) <br>_What is wrong, as a sentence, or NULL when nothing is._  |
|  size\_t | [**dp\_live\_read**](#function-dp_live_read) (const [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live, void \* out, size\_t max\_out) <br>_The latest message: a_ [_**dp\_header\_t**_](structdp__header__t.md) _and one JSON object._ |
|  size\_t | [**dp\_live\_read\_json**](#function-dp_live_read_json) (const [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live, char \* out, size\_t max\_out) <br>_The latest message's JSON object as a C string._  |
|  int | [**dp\_live\_send**](#function-dp_live_send) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live) <br>_Send the values, if it is time to._  |
|  int | [**dp\_live\_set**](#function-dp_live_set) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* at, const char \* name, double value) <br>_Set a value._  |
|  int | [**dp\_live\_set\_speed**](#function-dp_live_set_speed) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* at, double ns, double fs) <br>_Set_ `speed` _and_`sample_rate` _, both in MSa/s._ |
|  int | [**dp\_live\_set\_text**](#function-dp_live_set_text) ([**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* at, const char \* name, const char \* text) <br>_Set a value that is a text._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_LIVE\_FORM**](dp__live__core_8h.md#define-dp_live_form)  `1`<br>_The form of a message, its_ `form` _. It changes when a message is built differently, and not for a new value._ |
| define  | [**DP\_LIVE\_MAX\_BYTES**](dp__live__core_8h.md#define-dp_live_max_bytes)  `((1u &lt;&lt; 20) - 64u)`<br>_The largest message, its header included: 1 MiB less the 64 bytes at the start of the file._  |
| define  | [**DP\_LIVE\_PERIOD\_S**](dp__live__core_8h.md#define-dp_live_period_s)  `0.2`<br>_Seconds between two messages._  |

## Detailed Description


A program sets its values after each push and calls [**dp\_live\_send()**](dp__live__core_8h.md#function-dp_live_send). Five times a second that makes one message of all of them, and puts it where a viewer reads it: a small file, by default, that holds the latest message only. Publishing never waits for a viewer and doesn't know of any.



```C++
#include "doppler/dp_live/dp_live_core.h"
#include <stdio.h>
#include <string.h>

int
main (void)
{
  static char text[DP_LIVE_MAX_BYTES];
  dp_live_t  *live = dp_live_create ("header-example");
  if (!live)
    return 1; // it has said why

  dp_live_set (live, "elapsed", 12.5);          // after each push
  dp_live_set_text (live, "lock", "yes");
  dp_live_send (live);

  dp_live_read_json (live, text, sizeof text); // what a viewer gets
  printf ("%s\n", text);
  int ok = strstr (text, "\"elapsed\":12.5,\"lock\":\"yes\"") != NULL;
  dp_live_destroy (live);                      // the last values go out
  return !ok;
}
```



A receiver of this library sets its own values: see [**dp\_live/dp\_live\_async\_dsss.h**](dp__live__async__dsss_8h.md). Why it is built this way: docs/design/live-view.md.


**Threads.** One thread sets and sends. [**dp\_live\_read()**](dp__live__core_8h.md#function-dp_live_read) may be called from any thread at any time, and never holds the sender up. 


    
## Public Types Documentation




### typedef dp\_live\_t 

_A live view: a program's values, or those of one item in it (_ [_**dp\_live\_item()**_](dp__live__core_8h.md#function-dp_live_item) _). Opaque._
```C++
typedef struct dp_live dp_live_t;
```




<hr>
## Public Functions Documentation




### function dp\_live\_behind 

_Report how far the program is behind its input:_ `input.behind` _._
```C++
int dp_live_behind (
    dp_live_t * live,
    double seconds
) 
```





**Parameters:**


* `live` Must be non-NULL. An item's is the program's. 
* `seconds` Seconds of input that wait. 



**Returns:**

As [**dp\_live\_set()**](dp__live__core_8h.md#function-dp_live_set). 





        

<hr>



### function dp\_live\_create 

_Start publishing at_ `where` _._
```C++
dp_live_t * dp_live_create (
    const char * where
) 
```



A file is made if there is none, for this user only. It is `<name>.live` in `$XDG_RUNTIME_DIR/doppler` on Linux, or in `/tmp/doppler-<user id>` without that; in `$TMPDIR/doppler` on macOS; in `LOCALAPPDATA%\Temp\doppler` on Windows.


**It starts even where no file can be had**: another program writes to it, the place can't be written to or has no room for it, or the file there is something else, which is left as it is. The values are then only in this program's memory, where [**dp\_live\_read()**](dp__live__core_8h.md#function-dp_live_read) finds them. The file takes 1 MiB, and has all of it before the first message, so a disk that fills up later takes nothing from the program.


What is wrong is printed on stderr: that there is no file and why, why this returns NULL, and later a message that is too large, once until one is sent again.




**Parameters:**


* `where` NULL or "" for the file `default`; a name of letters, digits, `.`, `-` and `_`; or a path, which has a slash in it. 



**Returns:**

The live view, or NULL: `where` is no such name, or is a `nats://` address, which this version can't publish to. 





        

<hr>



### function dp\_live\_destroy 

_Send the values as they are now, and free everything._ 
```C++
void dp_live_destroy (
    dp_live_t * live
) 
```



That last message has `"ended":true`, which no other has, so a viewer can tell an end from a crash. The file stays, with it inside. A view from [**dp\_live\_open()**](dp__live__core_8h.md#function-dp_live_open) sends nothing. An item's pointers end here too.




**Parameters:**


* `live` May be NULL. Never an item. 




        

<hr>



### function dp\_live\_item 

_The place for the values of one item: a receiver of several._ 
```C++
dp_live_t * dp_live_item (
    dp_live_t * live,
    const char * prefix,
    size_t i
) 
```



Every call that sets a value takes it in place of the live view. The item is made at the first call and stays: its name in the message is `<prefix>.<i>`.




**Parameters:**


* `live` Must be non-NULL. 
* `prefix` What the items are, such as "rx". 
* `i` Its number, from 0. 



**Returns:**

The place, owned by `live`; NULL for a view from [**dp\_live\_open()**](dp__live__core_8h.md#function-dp_live_open), or an empty or NULL prefix. 





        

<hr>



### function dp\_live\_lost 

_Report that samples of the input never reached the receiver._ 
```C++
int dp_live_lost (
    dp_live_t * live,
    uint64_t n
) 
```



It adds them up: `input.lost` is their number so far, and `input.lost_ago` the seconds since the last of them, `null` while there are none. Call it with 0 to say that none are known to be lost. A program that can't know never calls it, and then neither is sent.




**Parameters:**


* `live` Must be non-NULL. An item's are the program's. 
* `n` Samples lost since the last call. 



**Returns:**

As [**dp\_live\_set()**](dp__live__core_8h.md#function-dp_live_set). 





        

<hr>



### function dp\_live\_make\_due 

_Make the next message due now, whatever the time._ 
```C++
void dp_live_make_due (
    dp_live_t * live
) 
```



For the end of the input, before the values are set for the last time. A receiver's states, its `lock` and its Doppler for example, are set when a message is due, so without this they are up to [**DP\_LIVE\_PERIOD\_S**](dp__live__core_8h.md#define-dp_live_period_s) old in the message that [**dp\_live\_destroy()**](dp__live__core_8h.md#function-dp_live_destroy) sends. Its frame counts and its last frame are right there without it, and so is every value a program sets itself.




**Parameters:**


* `live` The live view, or an item. Must be non-NULL. 




        

<hr>



### function dp\_live\_open 

_Read what another program publishes at_ `where` _._
```C++
dp_live_t * dp_live_open (
    const char * where,
    const char ** why
) 
```



Either side can be first: a file is made if there is none, and [**dp\_live\_read()**](dp__live__core_8h.md#function-dp_live_read) gives 0 until something is in it. The setters and [**dp\_live\_send()**](dp__live__core_8h.md#function-dp_live_send) refuse a view opened this way.




**Parameters:**


* `where` As [**dp\_live\_create()**](dp__live__core_8h.md#function-dp_live_create) takes it. 
* `why` On NULL, receives a static sentence; may be NULL. 



**Returns:**

The view, or NULL: the name is none, the file can't be opened, or it is not a live view's or one of another release, and is left as it is. 





        

<hr>



### function dp\_live\_path 

_The file's path._ 
```C++
const char * dp_live_path (
    const dp_live_t * live
) 
```





**Parameters:**


* `live` Must be non-NULL. 



**Returns:**

The path, or NULL when the values are in memory only. 





        

<hr>



### function dp\_live\_problem 

_What is wrong, as a sentence, or NULL when nothing is._ 
```C++
const char * dp_live_problem (
    const dp_live_t * live
) 
```



Why there is no file, from the start, or why the last message was not sent.




**Parameters:**


* `live` Must be non-NULL. 



**Returns:**

A sentence, good until the next [**dp\_live\_send()**](dp__live__core_8h.md#function-dp_live_send) or [**dp\_live\_destroy()**](dp__live__core_8h.md#function-dp_live_destroy). 





        

<hr>



### function dp\_live\_read 

_The latest message: a_ [_**dp\_header\_t**_](structdp__header__t.md) _and one JSON object._
```C++
size_t dp_live_read (
    const dp_live_t * live,
    void * out,
    size_t max_out
) 
```



The header's `kind` is DP\_KIND\_VALUES, its `timestamp_ns` says when the message was made, and its `sequence` counts them from 0. The JSON object begins with `form` ([**DP\_LIVE\_FORM**](dp__live__core_8h.md#define-dp_live_form)) and `version`, the release of doppler that wrote it.




**Parameters:**


* `live` The sender's own view or one from [**dp\_live\_open()**](dp__live__core_8h.md#function-dp_live_open). Must be non-NULL. From any thread. 
* `out` Receives the message. 
* `max_out` Capacity of `out`, bytes; [**DP\_LIVE\_MAX\_BYTES**](dp__live__core_8h.md#define-dp_live_max_bytes) holds any. 



**Returns:**

Bytes written. 0 when there is no message yet, when one was being written just then (keep what you have and come back), or when `out` is too small. 





        

<hr>



### function dp\_live\_read\_json 

_The latest message's JSON object as a C string._ 
```C++
size_t dp_live_read_json (
    const dp_live_t * live,
    char * out,
    size_t max_out
) 
```





**Parameters:**


* `live` As for [**dp\_live\_read()**](dp__live__core_8h.md#function-dp_live_read). 
* `out` Receives the text and its closing NUL. 
* `max_out` Capacity of `out`; [**DP\_LIVE\_MAX\_BYTES**](dp__live__core_8h.md#define-dp_live_max_bytes) holds any. 



**Returns:**

Its length, or 0 as [**dp\_live\_read()**](dp__live__core_8h.md#function-dp_live_read) has it; `out` is then "" if it has room for that. 





        

<hr>



### function dp\_live\_send 

_Send the values, if it is time to._ 
```C++
int dp_live_send (
    dp_live_t * live
) 
```



The first call sends, and then one call in each [**DP\_LIVE\_PERIOD\_S**](dp__live__core_8h.md#define-dp_live_period_s). Between those it reads the clock at most. Call it after every push, outside the time you measure.




**Parameters:**


* `live` Must be non-NULL. Never an item. 



**Returns:**

DP\_OK, also when it is not time yet; DP\_ERR\_TOO\_LARGE for a message over [**DP\_LIVE\_MAX\_BYTES**](dp__live__core_8h.md#define-dp_live_max_bytes), which is not sent and not cut: the one before stays; DP\_ERR\_INVALID for a view from [**dp\_live\_open()**](dp__live__core_8h.md#function-dp_live_open); DP\_ERR\_MEMORY. 





        

<hr>



### function dp\_live\_set 

_Set a value._ 
```C++
int dp_live_set (
    dp_live_t * at,
    const char * name,
    double value
) 
```



It is sent in every message from now on, until it is set again. A name with a dot is a value in a group: `input.lost` is `lost` in `input`.


A call takes about 10 ns when the values are set in the same order each time, and some ten times that in another order, because each is then looked for. So it can be called for every value after every push of a usual size: ten of them take about 0.1 % of a receiver's push of 65,536 samples. Pushes of one code period are 16 times more often, and there it can come to a few percent. Call it every few pushes then, and once at the end.




**Parameters:**


* `at` The live view, or an item. Must be non-NULL. 
* `name` Its name. `form`, `version`, `items`, `name` and `ended` belong to the message. 
* `value` The value. One that is not finite is sent as `null`, which a screen shows as "–". 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for one of those five names, an empty name or part of one, the name of a group, a name in something that is a value, or a view from [**dp\_live\_open()**](dp__live__core_8h.md#function-dp_live_open); DP\_ERR\_MEMORY. 





        

<hr>



### function dp\_live\_set\_speed 

_Set_ `speed` _and_`sample_rate` _, both in MSa/s._
```C++
int dp_live_set_speed (
    dp_live_t * at,
    double ns,
    double fs
) 
```





**Parameters:**


* `at` The live view, or an item. Must be non-NULL. 
* `ns` The time taken for one sample, ns; 0 or less is not known. 
* `fs` The rate the samples come at, Hz. 



**Returns:**

As [**dp\_live\_set()**](dp__live__core_8h.md#function-dp_live_set). 





        

<hr>



### function dp\_live\_set\_text 

_Set a value that is a text._ 
```C++
int dp_live_set_text (
    dp_live_t * at,
    const char * name,
    const char * text
) 
```





**Parameters:**


* `at` The live view, or an item. Must be non-NULL. 
* `name` Its name, as for [**dp\_live\_set()**](dp__live__core_8h.md#function-dp_live_set). 
* `text` The text in UTF-8, copied; NULL is sent as `null`. 



**Returns:**

As [**dp\_live\_set()**](dp__live__core_8h.md#function-dp_live_set). 





        

<hr>
## Macro Definition Documentation





### define DP\_LIVE\_FORM 

_The form of a message, its_ `form` _. It changes when a message is built differently, and not for a new value._
```C++
#define DP_LIVE_FORM `1`
```




<hr>



### define DP\_LIVE\_MAX\_BYTES 

_The largest message, its header included: 1 MiB less the 64 bytes at the start of the file._ 
```C++
#define DP_LIVE_MAX_BYTES `((1u << 20) - 64u)`
```




<hr>



### define DP\_LIVE\_PERIOD\_S 

_Seconds between two messages._ 
```C++
#define DP_LIVE_PERIOD_S `0.2`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_live/dp_live_core.h`

