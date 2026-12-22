/*
 * This file is part of pocketfft.
 * Licensed under a 3-clause BSD style license - see LICENSE.md
 */

/*! \file pocketfft.h
 *  Public interface of the pocketfft library
 *
 *  Copyright (C) 2008-2018 Max-Planck-Society
 *  \author Martin Reinecke
 */

#ifndef POCKETFFT_H
#define POCKETFFT_H

#include <stdlib.h>

struct cfft_plan_i;
typedef struct cfft_plan_i * cfft_plan;
cfft_plan make_cfft_plan (size_t length);
void destroy_cfft_plan (cfft_plan plan);
int cfft_backward(cfft_plan plan, double c[], double fct);
int cfft_forward(cfft_plan plan, double c[], double fct);
size_t cfft_length(cfft_plan plan);

struct rfft_plan_i;
typedef struct rfft_plan_i * rfft_plan;
rfft_plan make_rfft_plan (size_t length);
void destroy_rfft_plan (rfft_plan plan);
int rfft_backward(rfft_plan plan, double c[], double fct);
int rfft_forward(rfft_plan plan, double c[], double fct);
size_t rfft_length(rfft_plan plan);

/* doppler: four transforms of one length at once (#3746 item 8).  c holds
   n groups of 8 floats: group j is sample j of transforms 0..3, the four
   real parts then the four imaginary parts.  make_cfft4_plan returns NULL
   for a Bluestein plan, a compiler without the vector extension, or a
   refused allocation; the caller then transforms one at a time.  The
   transforms are unscaled, like cfft_forward/cfft_backward with fct 1;
   each returns 0, or -1 if its scratch was refused (c is then unchanged,
   or, from the stubs, there is no lane build). */
struct cfft4_plan_i;
typedef struct cfft4_plan_i * cfft4_plan;
cfft4_plan make_cfft4_plan (cfft_plan plan);
void destroy_cfft4_plan (cfft4_plan plan);
int cfft4_forward (cfft4_plan plan, float c[]);
int cfft4_backward (cfft4_plan plan, float c[]);

/* doppler: two transforms of one length at once, in double (#3768).  c
   holds n groups of 4 doubles: group j is sample j of transforms 0 and 1,
   the two real parts then the two imaginary parts.  As above otherwise,
   except that the plan reads the double plan's twiddles where they lie:
   destroy it before that plan. */
struct cfft2d_plan_i;
typedef struct cfft2d_plan_i * cfft2d_plan;
cfft2d_plan make_cfft2d_plan (cfft_plan plan);
void destroy_cfft2d_plan (cfft2d_plan plan);
int cfft2d_forward (cfft2d_plan plan, double c[]);
int cfft2d_backward (cfft2d_plan plan, double c[]);

#endif
