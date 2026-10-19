#ifndef KNIGHT_UCI_H
#define KNIGHT_UCI_H

#define ENGINE_NAME "Knight"
#define ENGINE_VERSION "0.1.0"
#define ENGINE_AUTHOR "Mohamed Zeyadne"

/* Reads UCI commands from stdin until "quit" or end of input. */
void uci_loop(void);

#endif
