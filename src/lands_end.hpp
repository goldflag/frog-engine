#pragma once

namespace frog::architecture {
struct Builder;
}

namespace frog::landsEnd {
void cliffHouse(architecture::Builder&);
void cameraObscura(architecture::Builder&);
void sutroBaths(architecture::Builder&);
void dutchWindmill(architecture::Builder&);
void murphyWindmill(architecture::Builder&);
double surface(double east, double south, double terrain);
bool replaces(float east, float south, float height);
} // namespace frog::landsEnd
