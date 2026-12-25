

# File wfm\_path.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_path.h**](wfm__path_8h.md)

[Go to the source code of this file](wfm__path_8h_source.md)

_Splitting a path, and the sibling names built from one._ [More...](#detailed-description)

* `#include <stdio.h>`
* `#include <string.h>`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_wfm\_dir\_len**](#function-dp_wfm_dir_len) (const char \* path, int windows) <br>_Length of the directory part of_ `path` _, by one platform's rule._ |
|  void | [**dp\_wfm\_meta\_path**](#function-dp_wfm_meta_path) (const char \* path, char \* out, size\_t cap) <br>_Name the_ `.sigmf-meta` _sidecar belonging to the capture at_`path` _._ |
|  int | [**dp\_wfm\_path\_is\_rooted**](#function-dp_wfm_path_is_rooted) (const char \* path, int windows) <br>_Whether_ `path` _is never resolved against another directory, by one platform's rule._ |
|  void | [**dp\_wfm\_swap\_ext**](#function-dp_wfm_swap_ext) (const char \* path, const char \* ext, char \* out, size\_t cap) <br>_Swap_ `path's` _final extension for_`ext` _._ |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WFM\_PATH\_WINDOWS**](wfm__path_8h.md#define-dp_wfm_path_windows)  `0`<br>_1 when built for Windows, else 0: the rule this platform's paths follow, passed as the_ `windows` _argument of dp\_wfm\_dir\_len() and dp\_wfm\_path\_is\_rooted()._ |

## Detailed Description


Several file types come in pairs — a BLUE detached capture is `<base>.hdr` + `<base>.det`, a SigMF one is `<base>.sigmf-data` + `<base>.sigmf-meta` — so both halves of the library have to derive one member's name from the other's. Reader and writer MUST agree on that derivation, or the writer emits a sidecar at a name the reader will not look for; one definition here is what makes that impossible.


What separates a directory from a name differs by platform, so that rule is here once too: Windows takes `\\` as well as `/`, and has drives. 


    
## Public Static Functions Documentation




### function dp\_wfm\_dir\_len 

_Length of the directory part of_ `path` _, by one platform's rule._
```C++
static inline size_t dp_wfm_dir_len (
    const char * path,
    int windows
) 
```



The separator after it is not counted, except where it is the root itself: `"a/b"` is 1, `"/b"` is 1, `"b"` is 0 (no directory was named). By the Windows rule `"C:\\a\\b"` is 4 and `"C:\\b"` is 3, since `"C:"` alone names the drive's current directory and not its root.




**Parameters:**


* `path` the path. 
* `windows` nonzero for the Windows rule. An argument, so that every platform's tests hold both; callers pass DP\_WFM\_PATH\_WINDOWS. 



**Returns:**

bytes of `path` that name its directory, 0 when none does. 





        

<hr>



### function dp\_wfm\_meta\_path 

_Name the_ `.sigmf-meta` _sidecar belonging to the capture at_`path` _._
```C++
static inline void dp_wfm_meta_path (
    const char * path,
    char * out,
    size_t cap
) 
```



Two derivations, because two different things are being named:



* `"cap.sigmf-data"` → `"cap.sigmf-meta"` (SWAP). Not a choice: SigMF defines a capture as the `<base>.sigmf-data` + `<base>.sigmf-meta` pair, and conformant tools find the second half by exactly that name.
* `"cap.raw"` → `"cap.raw.sigmf-meta"` (APPEND). Anything else is not a SigMF capture, so no external tool looks for its metadata under any name, which leaves the derivation free — and a free choice should be the one that cannot collide. Swapping would give `cap.raw` and a genuine `cap.sigmf-data` in one directory the SAME sidecar name, so writing one capture would silently overwrite the other's metadata. Appending keeps the sidecar 1:1 with the file it describes, which is also what makes it safe to read back by exact name: dp\_wfm\_reader\_create deliberately does NOT sniff for `<base>.sigmf-meta` beside an arbitrary file, because a shared base name hijacked two unrelated files the first time that was tried.






**Parameters:**


* `path` capture (data) path. 
* `out` destination buffer; always NUL-terminated, truncated if `cap` is too small. 
* `cap` bytes available at `out`. 




        

<hr>



### function dp\_wfm\_path\_is\_rooted 

_Whether_ `path` _is never resolved against another directory, by one platform's rule._
```C++
static inline int dp_wfm_path_is_rooted (
    const char * path,
    int windows
) 
```



POSIX: it starts with `/`. Windows: it starts with either slash, or its second character is `:`. That is what is decided, and on Windows it is wider than "names its own starting point": `\x` is the CURRENT drive's root, and `C:x` (drive-relative) is resolved against drive C's current directory, not against a record's directory. Neither is joined to one; a `C:x` that then names the wrong file is refused by the data's hash check (#3823). A UNC path (`\\srv\share\x`) starts with a slash, so it is rooted too.




**Parameters:**


* `path` the path. 
* `windows` nonzero for the Windows rule; callers pass DP\_WFM\_PATH\_WINDOWS. 



**Returns:**

1 when it does, 0 when it is relative. 





        

<hr>



### function dp\_wfm\_swap\_ext 

_Swap_ `path's` _final extension for_`ext` _._
```C++
static inline void dp_wfm_swap_ext (
    const char * path,
    const char * ext,
    char * out,
    size_t cap
) 
```



`"foo/cap.prm"` + `".det"` → `"foo/cap.det"`. A path whose basename carries no dot simply gains the extension, so `"cap"` → `"cap.det"`.


The dot must be in the BASENAME: a dotted directory (`"../cap"`, `"v1.2/cap"`) is not an extension, and treating it as one would write the sibling into the wrong place entirely.




**Parameters:**


* `path` source path. 
* `ext` replacement extension, leading dot included. 
* `out` destination buffer; always NUL-terminated, truncated if `cap` is too small. 
* `cap` bytes available at `out`. 




        

<hr>
## Macro Definition Documentation





### define DP\_WFM\_PATH\_WINDOWS 

_1 when built for Windows, else 0: the rule this platform's paths follow, passed as the_ `windows` _argument of dp\_wfm\_dir\_len() and dp\_wfm\_path\_is\_rooted()._
```C++
#define DP_WFM_PATH_WINDOWS `0`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_path.h`

