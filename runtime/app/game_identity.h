#ifndef LF2_APP_GAME_IDENTITY_H
#define LF2_APP_GAME_IDENTITY_H

/* The game files the port accepts. The check of lf2.exe and the setup screen's list are made from
 * these lines; README.md and recomplauncher.json repeat them, and tests/test_game_identity.py refuses a
 * difference. The installer is judged by the lf2.exe inside it, so its CRC32 only helps the player. */

#define LF2_INSTALLER_NAME "LF2_v2.0a.exe"
#define LF2_INSTALLER_SIZE 29586263u
#define LF2_INSTALLER_CRC32 0x49034b12u

/* A test gives a fixture's identity instead. */
#ifndef LF2_EXPECTED_EXE_SIZE
#define LF2_EXPECTED_EXE_SIZE 3424256u
#define LF2_EXPECTED_EXE_CRC32 0x937da83cu
#endif

#endif
