

# File dp\_interrupt\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_interrupt\_private.h**](dp__interrupt__private_8h.md)

[Go to the documentation of this file](dp__interrupt__private_8h.md)


```C++

#ifndef DP_INTERRUPT_PRIVATE_H
#define DP_INTERRUPT_PRIVATE_H

#ifdef __cplusplus
extern "C"
{
#endif

  typedef enum
  {
    DP_INTERRUPT_WAITING,  
    DP_INTERRUPT_SPINNING, 
    DP_INTERRUPT_SIGNALLED, 
    DP_INTERRUPT_RAISED    
  } dp_interrupt_ask_t;

  typedef int (*dp_interrupt_host_fn) (dp_interrupt_ask_t ask);

  void dp_interrupt_set_host (dp_interrupt_host_fn fn);

  int dp_interrupt_raised (void);

#ifndef _WIN32
  void dp_interrupt_ends_calls (void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* DP_INTERRUPT_PRIVATE_H */
```


