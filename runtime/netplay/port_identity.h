#ifndef LF2_NETPLAY_PORT_IDENTITY_H
#define LF2_NETPLAY_PORT_IDENTITY_H

#ifdef __cplusplus
extern "C" {
#endif

/* The same in every build of the same sources for the same kind of processor; see
 * tools/build/port_identity.py. */
extern const unsigned char lf2_port_identity[32];

#ifdef __cplusplus
}
#endif

#endif
