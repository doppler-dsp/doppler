

# File console\_core.h



[**FileList**](files.md) **>** [**console**](dir_dc604832490d5e3e2ba516695480fc51.md) **>** [**console\_core.h**](console__core_8h.md)

[Go to the source code of this file](console__core_8h_source.md)

_A screen in the terminal for a program's live values._ [More...](#detailed-description)

* `#include "doppler/dp_live/dp_live_core.h"`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct dp\_console | [**dp\_console\_t**](#typedef-dp_console_t)  <br>_A screen that is being shown. Opaque._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_console\_t**](console__core_8h.md#typedef-dp_console_t) \* | [**dp\_console\_start**](#function-dp_console_start) (const [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live, const char \* screen, const char \*\* why) <br>_Show a live view's values in this program's terminal._  |
|  int | [**dp\_console\_stop**](#function-dp_console_stop) ([**dp\_console\_t**](console__core_8h.md#typedef-dp_console_t) \* con) <br>_Give the terminal back, and print what was kept._  |
|  void | [**dp\_console\_wait**](#function-dp_console_wait) (const [**dp\_console\_t**](console__core_8h.md#typedef-dp_console_t) \* con) <br>_Wait until the user has pressed_ `q` _or Ctrl+C._ |




























## Detailed Description


The program publishes its values with a dp\_live\_t ([**doppler/dp\_live/dp\_live\_core.h**](dp__live__core_8h.md)), and this shows them from inside the same program: a list when there are several receivers, panels for one, the last frame and its data. It is in a library of its own, `doppler::console`.



```C++
#include "doppler/console/console_core.h"
#include "doppler/dp_interrupt.h"
#include <stdio.h>

int
main (void)
{
  const char   *why  = "";
  dp_live_t    *live = dp_live_create ("console-example");
  dp_console_t *con  = dp_console_start (live, "preset:ccsds415", &why);
  if (!con)
    printf ("no screen: %s\n", why);      // it runs on without one
  for (int k = 0; k < 10 && !dp_interrupted (); k++) // q, Ctrl+C: stop
    {
      // push samples to a receiver and set its values here
      dp_live_set (live, "elapsed", k);
      dp_live_send (live);
    }
  // dp_console_wait (con) here keeps the last values until q
  dp_console_stop (con);                  // the terminal is as it was
  dp_live_destroy (live);
  return 0;
}
```



The screen is drawn in a thread of its own, five times a second. It reads the values as any viewer does, so the program never waits for it. 


    
## Public Types Documentation




### typedef dp\_console\_t 

_A screen that is being shown. Opaque._ 
```C++
typedef struct dp_console dp_console_t;
```




<hr>
## Public Functions Documentation




### function dp\_console\_start 

_Show a live view's values in this program's terminal._ 
```C++
dp_console_t * dp_console_start (
    const dp_live_t * live,
    const char * screen,
    const char ** why
) 
```



\*\*`q` and one Ctrl+C ask the program to stop\*\*: both set the library's stop flag, so its loop has to look at [**dp\_interrupted()**](dp__interrupt_8h.md#function-dp_interrupted) and end by itself. For that this calls [**dp\_interrupt\_on\_signal()**](dp__interrupt_8h.md#function-dp_interrupt_on_signal) for `SIGINT` and `SIGTERM`, and for `SIGHUP`, or `SIGBREAK` on Windows, and leaves them so at the end. A program that doesn't look at the flag ends on the second `SIGTERM`, as it would have without a screen on the first; the terminal is given back before. A closed terminal is one request, however often its `SIGHUP` comes, and ends nothing by itself. With several receivers the arrow keys choose one, and Enter shows it alone. Ctrl+Z does nothing meanwhile.


**What the program prints is kept** until [**dp\_console\_stop()**](console__core_8h.md#function-dp_console_stop), which prints it: stdout and stderr, each only if it goes to the terminal. It is in a file meanwhile, in the folder the program runs in, named after the screen and the process, such as `ccsds415-4711.log`, or a temporary one when none can be made there. The last line of the screen names it once something has come. After a crash it is still there.




**Parameters:**


* `live` The program's view from [**dp\_live\_create()**](dp__live__core_8h.md#function-dp_live_create), or one from [**dp\_live\_open()**](dp__live__core_8h.md#function-dp_live_open). Never an item. It must live until [**dp\_console\_stop()**](console__core_8h.md#function-dp_console_stop). 
* `screen` `preset:<name>`, such as `preset:ccsds415` or `preset:async`; the path of a screen file; or NULL to show every value by its name. 
* `why` On NULL, receives a sentence that is good until the next call, and is left alone otherwise; may be NULL. 



**Returns:**

The screen, or NULL: `screen` can't be read, this is not a terminal, or a screen is already shown in this program. Nothing is printed or changed then. 





        

<hr>



### function dp\_console\_stop 

_Give the terminal back, and print what was kept._ 
```C++
int dp_console_stop (
    dp_console_t * con
) 
```



**It takes about 1 s at most, even when the terminal takes no output**: a connection that is frozen, or text that is selected in a Windows console. A program that calls exit() without this has it called for it.




**Parameters:**


* `con` May be NULL. Freed. 



**Returns:**

DP\_OK, or [**DP\_ERR\_TIMEOUT**](clib__common_8h.md#define-dp_err_timeout) when the terminal took nothing for that second. Then it may still show the screen, and what was kept is not printed but stays in its file, if that has a name. 





        

<hr>



### function dp\_console\_wait 

_Wait until the user has pressed_ `q` _or Ctrl+C._
```C++
void dp_console_wait (
    const dp_console_t * con
) 
```



For a program that has come to its end by itself, so that its last values stay. Returns at once when a stop has been asked for already.




**Parameters:**


* `con` May be NULL: then it returns at once. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/console/console_core.h`

