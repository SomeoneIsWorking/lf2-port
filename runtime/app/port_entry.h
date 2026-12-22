/* Native process entry for the port. The PE CRT and LF2's WinMain are deliberately not
 * entered: this module owns construction, synchronous data loading, first presentation,
 * music handoff, and the frame loop in that order. */
#ifndef LF2_PORT_ENTRY_H
#define LF2_PORT_ENTRY_H

#ifdef __cplusplus
extern "C" {
#endif

int port_entry_run(void);
/* The build and update dates the game prints, from the guest's calendar as it stands. */
void port_entry_write_dates(void);

#ifdef __cplusplus
}
#endif

#endif
