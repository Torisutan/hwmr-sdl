#include "port.h"

extern "C" void SystemError(char module, int number);

/* Stop the game. The original wrote to address 0 to end the program; the message was only for the debugger. */
// FUNCTION: HOTWHEELS 0x00427c30
void SystemError(char module, int number)
{
    char message[63];

    snprintf(message, sizeof(message), "SystemError | %c |%d", module, number);
    portFatal("Hot Wheels Micro Racers", message);
}
