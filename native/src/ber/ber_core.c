/*
 * ber_core.c — the ber module's own core.
 *
 * Holds nothing: each module function lives in its own translation unit
 * beside this one (the doppler convention), and the error-rate accumulator is
 * the separate ber_meter component.
 */
#include "doppler/ber/ber_core.h"
