#pragma once

#include <WebServer.h>

#include "thermostat.h"

void registerApiRoutes(WebServer& server, Thermostat& thermostat);
