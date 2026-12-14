#pragma once
#include "airside.hpp"
#include <algorithm>

namespace frog::airside {
using namespace architecture;

inline constexpr Vec3 east{1, 0, 0}, south{0, 0, 1}, north{0, 0, -1}, west{-1, 0, 0};
inline constexpr Paint aluminum{0xb4b6b3, steel}, marine{0x304b59, glass}, tinted{0x253b43, terminalGlass},
    silver{0xc8c9c4, terminalRoof}, tar{0x888982, terminalRoof}, ivory{0xd9d9d1, steel}, ink{0x212528},
    rail{0x495059, steel}, cast{0xa99f91}, flood{0xffefd6, lamp}, stripe{0xe2be54},
    cladding{0x01c5c6c0u, serviceWall}, canvas{0x02aaaba7u, serviceWall}, shaft{0x03b1b3aeu, serviceWall},
    siding{0x04acb4b7u, serviceWall}, garageOpen{0x07202527u, serviceWall};

// The airport's +Z axis follows a runway. Only the completed mesh
// is turned into the tangent chart used by the landmark pipeline.
struct Basis {
    Vec3 origin, x, z;
    explicit Basis(Builder& b) : origin(b.origin), x(b.xAxis), z(b.zAxis) {}
    void at(Builder& b, Vec3 p, Vec3 direction = south) const {
        b.orient(origin + x * p.x + z * p.z + up * p.y, x * direction.x + z * direction.z);
    }
    void restore(Builder& b) const { b.orient(origin, z); }
};

inline void chartOrigin(Builder& b, Vec3 pin) {
    Basis(b).at(b, {-pin.x, 0, -pin.z});
}

struct Group {
    Vec3 pin;
    double dx, dz;
    void (*build)(Builder&);
    std::string_view name;
};

std::span<const Group> sanFrancisco();
std::span<const Group> tokyo();

// Local Y is metres above the apron. Each stand starts at the terminal
// face, behind the nose. Positive Z points out across the hardstand.
enum Jet { vacant, regional, narrow, longBody, wide };
struct Gate {
    double x, z;
    Vec3 out;
    unsigned number;
    Jet occupant;
    double span; // available ramp width, including marked clearance
    double nose{18.};
};
void stands(Builder&, std::span<const Gate>, unsigned district);
void terminal(Builder&, Vec3 center, double width, double depth, double h, unsigned design);
void walkway(Builder&, Vec3 a, Vec3 b, double width);
void garage(Builder&, Vec3 center, double width, double depth, int floors);
void halo(Builder&, Vec3 center, double lowRadius, double highRadius, double height, int sides, Paint paint);
} // namespace frog::airside
