

# Struct dp\_dft\_axis\_t



[**ClassList**](annotated.md) **>** [**dp\_dft\_axis\_t**](structdp__dft__axis__t.md)



_One axis of the section: its centre, spacing and bin count._ [More...](#detailed-description)

* `#include <dft_matrix_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**count**](#variable-count)  <br> |
|  double | [**df**](#variable-df)  <br> |
|  double | [**fc**](#variable-fc)  <br> |












































## Detailed Description


Bin `m` (0 to `count - 1`) sits at `fc + (m - (count - 1) / 2.0) * df`. The division is real. An odd `count` puts a bin at `fc`; an even `count` puts none there, and its bins sit at half-odd offsets from `fc` (count 2: `fc - df/2` and `fc + df/2`). `count` is `R` for the rows and `C` for the columns. 


    
## Public Attributes Documentation




### variable count 

```C++
size_t dp_dft_axis_t::count;
```



Number of bins on the axis. Must be non-zero. 


        

<hr>



### variable df 

```C++
double dp_dft_axis_t::df;
```



Spacing, in cycles per sample. Must be finite. 


        

<hr>



### variable fc 

```C++
double dp_dft_axis_t::fc;
```



Centre, in cycles per sample. Must be finite. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dft_matrix/dft_matrix_core.h`

