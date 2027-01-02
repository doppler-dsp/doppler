

# File wfm\_fd\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_fd\_private.h**](wfm__fd__private_8h.md)

[Go to the source code of this file](wfm__fd__private_8h_source.md)

_Reading a file descriptor that may be a pipe, once per platform._ [More...](#detailed-description)

* `#include "doppler/dp_interrupt.h"`
* `#include <errno.h>`
* `#include <fcntl.h>`
* `#include <stdint.h>`
* `#include <stdio.h>`
* `#include <sys/stat.h>`
* `#include <poll.h>`
* `#include <unistd.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_\_fd\_in\_t**](structdp____fd__in__t.md) <br> |
























## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_\_fd\_ask\_end**](#function-dp__fd_ask_end) (int fd, void \* b, size\_t n, long long \* got) <br> |
|  void | [**dp\_\_fd\_close**](#function-dp__fd_close) (int fd) <br> |
|  int | [**dp\_\_fd\_cut**](#function-dp__fd_cut) (int fd, long long bytes) <br> |
|  void | [**dp\_\_fd\_forget**](#function-dp__fd_forget) (FILE \* fp) <br> |
|  int | [**dp\_\_fd\_has\_rest**](#function-dp__fd_has_rest) (int fd, uint8\_t last) <br> |
|  int | [**dp\_\_fd\_in\_read**](#function-dp__fd_in_read) ([**dp\_\_fd\_in\_t**](structdp____fd__in__t.md) \* s, void \* b, size\_t n, int timeout\_ms, size\_t \* got) <br> |
|  int | [**dp\_\_fd\_open**](#function-dp__fd_open) (const char \* path) <br> |
|  long long | [**dp\_\_fd\_read**](#function-dp__fd_read) (int fd, void \* b, size\_t n) <br> |
|  int | [**dp\_\_fd\_seek**](#function-dp__fd_seek) (int fd, long long off) <br> |
|  int | [**dp\_\_fd\_stat**](#function-dp__fd_stat) (int fd, int \* regular, unsigned long long \* bytes) <br> |
|  int | [**dp\_\_fd\_stopped**](#function-dp__fd_stopped) (int fd, long long got, int(\*)(void) stop) <br> |
|  long long | [**dp\_\_fd\_tell**](#function-dp__fd_tell) (int fd) <br> |
|  int | [**dp\_\_fd\_wait**](#function-dp__fd_wait) (int fd, int timeout\_ms) <br> |
|  int | [**dp\_\_fd\_wait\_read**](#function-dp__fd_wait_read) ([**dp\_\_fd\_in\_t**](structdp____fd__in__t.md) \* s, void \* b, size\_t n, int timeout\_ms, long long \* got) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_\_STDIN\_FD**](wfm__fd__private_8h.md#define-dp__stdin_fd)  `STDIN\_FILENO`<br> |

## Detailed Description


What a frame's data source (wfm\_data.c) needs of its input: open it, learn whether it is a file, wait for something to read, read it, and tell the end from "nothing yet" and from a stop. The functions are defined here so that another reader of a pipe uses the same ones. Not installed: an internal of the library. 


    
## Public Static Functions Documentation




### function dp\_\_fd\_ask\_end 

```C++
static inline int dp__fd_ask_end (
    int fd,
    void * b,
    size_t n,
    long long * got
) 
```




<hr>



### function dp\_\_fd\_close 

```C++
static inline void dp__fd_close (
    int fd
) 
```




<hr>



### function dp\_\_fd\_cut 

```C++
static inline int dp__fd_cut (
    int fd,
    long long bytes
) 
```




<hr>



### function dp\_\_fd\_forget 

```C++
static inline void dp__fd_forget (
    FILE * fp
) 
```




<hr>



### function dp\_\_fd\_has\_rest 

```C++
static inline int dp__fd_has_rest (
    int fd,
    uint8_t last
) 
```




<hr>



### function dp\_\_fd\_in\_read 

```C++
static inline int dp__fd_in_read (
    dp__fd_in_t * s,
    void * b,
    size_t n,
    int timeout_ms,
    size_t * got
) 
```




<hr>



### function dp\_\_fd\_open 

```C++
static inline int dp__fd_open (
    const char * path
) 
```




<hr>



### function dp\_\_fd\_read 

```C++
static inline long long dp__fd_read (
    int fd,
    void * b,
    size_t n
) 
```




<hr>



### function dp\_\_fd\_seek 

```C++
static inline int dp__fd_seek (
    int fd,
    long long off
) 
```




<hr>



### function dp\_\_fd\_stat 

```C++
static inline int dp__fd_stat (
    int fd,
    int * regular,
    unsigned long long * bytes
) 
```




<hr>



### function dp\_\_fd\_stopped 

```C++
static inline int dp__fd_stopped (
    int fd,
    long long got,
    int(*)(void) stop
) 
```




<hr>



### function dp\_\_fd\_tell 

```C++
static inline long long dp__fd_tell (
    int fd
) 
```




<hr>



### function dp\_\_fd\_wait 

```C++
static inline int dp__fd_wait (
    int fd,
    int timeout_ms
) 
```




<hr>



### function dp\_\_fd\_wait\_read 

```C++
static inline int dp__fd_wait_read (
    dp__fd_in_t * s,
    void * b,
    size_t n,
    int timeout_ms,
    long long * got
) 
```




<hr>
## Macro Definition Documentation





### define DP\_\_STDIN\_FD 

```C++
#define DP__STDIN_FD `STDIN_FILENO`
```



The descriptor of standard input. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_fd_private.h`

