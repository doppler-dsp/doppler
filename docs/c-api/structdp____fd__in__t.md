

# Struct dp\_\_fd\_in\_t



[**ClassList**](annotated.md) **>** [**dp\_\_fd\_in\_t**](structdp____fd__in__t.md)



[More...](#detailed-description)

* `#include <wfm_fd_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**came**](#variable-came)  <br> |
|  int | [**eof**](#variable-eof)  <br> |
|  int | [**fd**](#variable-fd)  <br> |
|  int | [**rest**](#variable-rest)  <br> |
|  int(\* | [**stop**](#variable-stop)  <br> |
|  int | [**stopped**](#variable-stopped)  <br> |
|  int | [**stream**](#variable-stream)  <br> |












































## Detailed Description


An input being read, file or pipe. All zero but for `fd` and `stream`. 


    
## Public Attributes Documentation




### variable came 

```C++
int dp__fd_in_t::came;
```



a read has brought data 


        

<hr>



### variable eof 

```C++
int dp__fd_in_t::eof;
```



the end has been read 


        

<hr>



### variable fd 

```C++
int dp__fd_in_t::fd;
```



its descriptor 


        

<hr>



### variable rest 

```C++
int dp__fd_in_t::rest;
```



dp\_\_fd\_has\_rest() of the last read 


        

<hr>



### variable stop 

```C++
int(* dp__fd_in_t::stop) (void);
```



asked before every read of a stream and between two slices of a wait; may be NULL 


        

<hr>



### variable stopped 

```C++
int dp__fd_in_t::stopped;
```



a stop is why the last read has no answer 


        

<hr>



### variable stream 

```C++
int dp__fd_in_t::stream;
```



not a regular file: it may have nothing yet 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_fd_private.h`

