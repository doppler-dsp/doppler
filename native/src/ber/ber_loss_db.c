/*
 * ber_loss_db.c — ber module-level function. What it measures, and why a
 * rate of zero has no loss, are on the declaration in ber/ber_core.h.
 */
#include "doppler/ber/ber_core.h"

double
dp_ber_loss_db (int m, double esn0_db, double ser)
{
  return esn0_db - dp_ber_esn0_db_for_ser (m, ser);
}
