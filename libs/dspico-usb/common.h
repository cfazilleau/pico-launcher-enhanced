// Not from the DSpico USB examples: what their files take from the common.h of a program.
#pragma once
#include <nds/ndstypes.h>
#include <string.h>
#include <libtwl/rtos/rtosMutex.h>

/// @brief Held during everything that is sent to the DSpico. USB and the SD card share it.
extern rtos_mutex_t gCardMutex;
