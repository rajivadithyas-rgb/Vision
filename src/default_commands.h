#pragma once
#include "command_router.h"

// Registers the starter command set (volume, media, scroll, tabs, apps, screenshot, lock).
void registerDefaultCommands(CommandRouter& router);
