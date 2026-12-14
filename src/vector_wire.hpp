#pragma once
#include "vector_internal.hpp"
#include <bit>
#include <charconv>
#include <cstring>

namespace frog::vector_tile::wire {
using Bytes = std::span<const uint8_t>;
[[noreturn]] inline void invalid() {
    throw std::runtime_error("Malformed vector tile");
}

struct Field {
    uint32_t id, wire;
    uint64_t number;
    Bytes bytes;
    std::string_view text() const {
        if (wire != 2)
            invalid();
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
    Bytes data() const {
        if (wire != 2)
            invalid();
        return bytes;
    }
    uint32_t integer() const {
        if (wire || number > UINT32_MAX)
            invalid();
        return uint32_t(number);
    }
};
struct Reader {
    Bytes input;
    uint64_t varint() {
        uint64_t result = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (input.empty())
                invalid();
            uint8_t value = input.front();
            input = input.subspan(1);
            if (shift == 63 && value > 1)
                invalid();
            result |= uint64_t(value & 127) << shift;
            if (value < 128)
                return result;
        }
        invalid();
    }
    Bytes take(uint64_t length) {
        if (length > input.size())
            invalid();
        auto value = input.first(size_t(length));
        input = input.subspan(size_t(length));
        return value;
    }
    bool next(Field& field) {
        if (input.empty())
            return false;
        auto key = varint();
        if (key < 8 || key > UINT32_MAX)
            invalid();
        field = {uint32_t(key >> 3), uint32_t(key & 7), 0, {}};
        switch (field.wire) {
        case 0:
            field.number = varint();
            break;
        case 2:
            field.bytes = take(varint());
            break;
        case 1:
        case 5: {
            static_assert(std::endian::native == std::endian::little);
            const auto bytes = take(field.wire == 1 ? 8 : 4);
            std::memcpy(&field.number, bytes.data(), bytes.size());
            break;
        }
        default:
            invalid();
        }
        return true;
    }
    uint32_t command() {
        auto value = varint();
        if (value > UINT32_MAX)
            invalid();
        return uint32_t(value);
    }
    int64_t delta() {
        uint32_t value = command();
        return int64_t(value >> 1) ^ -int64_t(value & 1);
    }
};
struct Value {
    std::string_view text;
    double number{};
};
inline Value valueOf(Bytes data) {
    Reader reader{data};
    Field f;
    Value result;
    bool found = false;
    while (reader.next(f)) {
        if (f.id > 7)
            continue;
        if (found)
            invalid();
        found = true;
        if (f.id == 1) {
            result.text = f.text();
            int n = 0;
            if (!result.text.empty() && result.text.size() < 12 &&
                std::from_chars(result.text.data(), result.text.data() + result.text.size(), n).ec ==
                    std::errc{})
                result.number = n;
        } else if (f.id == 2 && f.wire == 5)
            result.number = std::bit_cast<float>(uint32_t(f.number));
        else if (f.id == 3 && f.wire == 1)
            result.number = std::bit_cast<double>(f.number);
        else if (f.id == 4 && f.wire == 0)
            result.number = double(int64_t(f.number));
        else if (f.id == 6 && f.wire == 0)
            result.number = double(int64_t(f.number >> 1) ^ -int64_t(f.number & 1));
        else if ((f.id == 5 || f.id == 7) && f.wire == 0)
            result.number = double(f.number);
        else
            invalid();
    }
    if (!found || !std::isfinite(result.number))
        invalid();
    return result;
}
inline void property(Attributes& attrs, std::string_view key, const Value& value) {
    if (key == "class")
        attrs.kind = value.text;
    else if (key == "subclass")
        attrs.detail = value.text;
    else if (key == "render_height" && value.number > 0 && value.number <= 1200.)
        attrs.height = float(value.number);
    else if (key == "render_min_height" && value.number > 0 && value.number < 1200.)
        attrs.minimum = float(value.number);
    else if (key == "colour")
        attrs.color = value.text;
    else if (key == "brunnel") {
        attrs.skip |= value.text == "tunnel";
        attrs.bridge = value.text == "bridge";
    } else if (key == "layer") {
        attrs.skip |= value.number < 0;
        attrs.layerIndex = int(std::clamp(value.number, 0., 6.));
    } else if (key == "oneway")
        attrs.oneWay = value.number != 0 || value.text == "yes";
    else if (key == "surface") {
        // Most OpenMapTiles pages only distinguish paved and unpaved.
        // Keep the stronger material signal if a provider retains it.
        auto s = value.text;
        if (s == "unpaved" || s == "gravel" || s == "fine_gravel" || s == "dirt" || s == "ground" ||
            s == "earth" || s == "compacted")
            attrs.paving = Paving::loose;
        else if (s == "cobblestone" || s == "sett" || s == "unhewn_cobblestone")
            attrs.paving = Paving::stone;
        else if (s == "asphalt" || s == "concrete")
            attrs.paving = Paving::asphalt;
    } else if (key == "hide_3d" || key == "indoor")
        attrs.skip |= value.number != 0 || value.text == "true" || value.text == "yes";
}

struct LayerData {
    std::vector<std::string_view> keys;
    std::vector<Value> values;
    std::vector<Bytes> features;
    uint32_t extent = 4096;
    Ring path;
    Polygon poly;
    void geometry(auto& builder, Attributes attrs, Bytes data, bool closed) {
        Reader reader{data};
        int64_t x = 0, y = 0;
        double scale = double(side) / extent;
        auto vertex = [&] {
            x += reader.delta();
            y += reader.delta();
            if (std::max(std::abs(x), std::abs(y)) > 4 * extent)
                invalid();
            Vertex v{x * scale, y * scale};
            if (path.empty() || path.back() != v)
                path.push_back(v);
        };
        auto flush = [&] {
            if (!poly.ends.empty()) {
                builder.polygon(attrs, poly);
                poly.vertices.clear();
                poly.ends.clear();
            }
        };
        while (!reader.input.empty()) {
            // A polygon ring and a linestring each have one MoveTo command
            // followed by one LineTo run. Cursor deltas carry across rings.
            if (reader.command() != 9)
                invalid();
            path.clear();
            vertex();
            uint32_t op = reader.command(), count = op >> 3;
            builder.verticesLeft -= count + 1;
            if ((op & 7) != 2 || count < (closed ? 2u : 1u) || builder.verticesLeft < 0 || count > 65535)
                invalid();
            for (uint32_t i = 0; i < count; i++)
                vertex();
            if (!closed) {
                if (path.size() >= 2)
                    builder.line(attrs, path);
                continue;
            }
            if (reader.command() != 15)
                invalid();
            if (!path.empty() && path.back() == path.front())
                path.pop_back();
            double signedArea = area(path);
            if (signedArea > 0) {
                // Five metres is also OpenMapTiles' missing-height default.
                // Infer only the uncoloured, unraised groups of footprints
                // with that signature. Preserve single five-metre features.
                if (!poly.ends.empty() && attrs.height == 5 && !attrs.minimum && attrs.color.empty())
                    attrs.estimate = true;
                flush();
            }
            if (!signedArea || (signedArea < 0 && poly.ends.empty()))
                continue;
            if (poly.vertices.size() + path.size() > 131072)
                invalid();
            poly.vertices.insert(poly.vertices.end(), path.begin(), path.end());
            poly.ends.push_back(poly.vertices.size());
        }
        flush();
    }
    void feature(auto& builder, Layer layer, Bytes pbf) {
        Reader reader{pbf};
        Field f;
        uint32_t type = 0;
        Bytes geo;
        Attributes attrs{};
        attrs.layer = layer;
        while (reader.next(f)) {
            if (f.id == 1) {
                if (f.wire != 0)
                    invalid();
                attrs.id = f.number;
            } else if (f.id == 2) {
                Reader tags{f.data()};
                while (!tags.input.empty()) {
                    auto k = tags.varint(), v = tags.varint();
                    if (k >= keys.size() || v >= values.size())
                        invalid();
                    property(attrs, keys[k], values[v]);
                }
            } else if (f.id == 3)
                type = f.integer();
            else if (f.id == 4)
                geo = f.data();
        }
        if (geo.empty() || type < 1 || type > 3)
            invalid();
        if (attrs.skip || type == 1)
            return;
        attrs.estimate = !attrs.height;
        geometry(builder, attrs, geo, type == 3);
    }
    void decode(auto& builder, Bytes pbf, std::vector<std::pair<Bytes, uint32_t>>& buildings) {
        Reader reader{pbf};
        Field f;
        std::string_view name;
        uint32_t version = 1;
        while (reader.next(f)) {
            if (f.id == 1)
                name = f.text();
            else if (f.id == 5)
                extent = f.integer();
            else if (f.id == 15)
                version = f.integer();
        }
        Layer layer;
        if (name == "building")
            layer = Layer::buildings;
        else if (name == "transportation")
            layer = Layer::transportation;
        else if (name == "water")
            layer = Layer::water;
        else if (name == "waterway")
            layer = Layer::waterway;
        else if (name == "landcover")
            layer = Layer::cover;
        else if (name == "landuse")
            layer = Layer::landuse;
        else if (name == "aeroway")
            layer = Layer::aeroway;
        else if (!name.empty())
            return;
        else
            invalid();
        if (extent < 16 || extent > 65536 || version < 1 || version > 2)
            invalid();
        if (layer == Layer::buildings)
            buildings.emplace_back(pbf, extent);
        else
            readFeatures(builder, pbf, layer);
    }
    void readFeatures(auto& builder, Bytes pbf, Layer layer) {
        Reader reader{pbf};
        Field f;
        while (reader.next(f)) {
            if (f.id == 2)
                features.push_back(f.data());
            else if (f.id == 3)
                keys.push_back(f.text());
            else if (f.id == 4)
                values.push_back(valueOf(f.data()));
            if (features.size() > 131072 || values.size() > 131072 || keys.size() > 8192)
                invalid();
        }
        for (auto featureBytes : features)
            feature(builder, layer, featureBytes);
    }
};

// Both zooms share wire, attribute and geometry checks. Each builder owns its
// remaining vertex budget and interprets the decoded lines and polygons.
void decode(auto& builder, Bytes pbf) {
    if (pbf.size() > (8u << 20))
        invalid();
    Reader reader{pbf};
    Field field;
    unsigned layers = 0;
    // Resolve water and ground masks before buildings in any PBF layer order.
    std::vector<std::pair<Bytes, uint32_t>> buildings;
    while (reader.next(field)) {
        if (field.id == 3) {
            if (++layers > 128)
                invalid();
            LayerData{}.decode(builder, field.data(), buildings);
        }
    }
    if (!layers && !pbf.empty())
        invalid();
    for (auto [bytes, extent] : buildings) {
        LayerData layer;
        layer.extent = extent;
        layer.readFeatures(builder, bytes, Layer::buildings);
    }
}
} // namespace frog::vector_tile::wire
