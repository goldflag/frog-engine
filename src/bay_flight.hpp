#pragma once
#include "world.hpp"

namespace frog {
// From the Pacific to downtown, through the Golden Gate and back. The camera
// enters a continuous orbit at bayFlightSeconds and can be scrubbed freely.
inline constexpr double bayFlightSeconds = 246.;
struct Chapter {
    double second;
    const char* name;
};
inline constexpr Chapter bayChapters[]{{0, "Pacific descent"},       {20, "South of Market"},
                                       {29, "Fremont Street"},       {37, "Salesforce Tower"},
                                       {47, "Transamerica Pyramid"}, {55, "Telegraph Hill"},
                                       {68, "Fisherman's Wharf"},    {88, "Presidio"},
                                       {105, "Golden Gate Bridge"},  {119, "Main span"},
                                       {135, "Marin Headlands"},     {159, "Golden Gate from the west"},
                                       {185, "San Francisco Bay"},   {197, "Alcatraz"},
                                       {222, "Embarcadero"},         {bayFlightSeconds, "Downtown orbit"}};
Camera bayFlight(double seconds);
} // namespace frog
