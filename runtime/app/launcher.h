#ifndef LF2_LAUNCHER_H
#define LF2_LAUNCHER_H

/* The contract of a launcher that installed the port and starts it (RecompLauncher). It owns updates
 * and gives the port one folder to write in. */
int launcher_active(void);
/* The launcher's controller view started the game, so the game starts full screen. */
int launcher_big_picture(void);
/* The one folder the port may write in, or NULL when no launcher named one. */
const char *launcher_data_directory(void);

#endif
