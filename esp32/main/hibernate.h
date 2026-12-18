#pragma once

// Puts the board into its lowest-power state until the next daily wake time
// (PhotoPainter schedule in menuconfig). Waking restarts the firmware from
// app_main. Never returns.
//
// While asleep the USB port disappears; to flash, hold BOOT and press reset.
void hibernate_until_next_wake(void) __attribute__((noreturn));
