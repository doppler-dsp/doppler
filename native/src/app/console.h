/**
 * @file console.h
 * @brief The program doppler-console, as a function its tests can call.
 */
#ifndef CONSOLE_H
#define CONSOLE_H

/**
 * Run doppler-console.
 *
 * @param argc  As main() has it.
 * @param argv  As main() has it.
 * @return Its exit status: 0; 1 when it couldn't start, or a program that it
 *         started failed or was ended hard; 2 for a wrong command line.
 */
int dp__console_main (int argc, char *const *argv);

#endif /* CONSOLE_H */
