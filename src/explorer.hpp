#pragma once
#include "flight.hpp"
#include "map_labels.hpp"
#include "ephemeris.hpp"

#include <array>
#include <optional>
#include <vector>

namespace frog {
// Logical pixels, shared by input and the HUD even when the drawable has a different scale.
struct Rect {
    float x{}, y{}, w{}, h{};
    float cx() const { return x + w * .5f; }
    float cy() const { return y + h * .5f; }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float u, float v) const { return u >= x && v >= y && u < right() && v < bottom(); }
    bool overlaps(Rect b) const { return x < b.right() && b.x < right() && y < b.bottom() && b.y < bottom(); }
    Rect inset(float i) const { return {x + i, y + i, w - 2 * i, h - 2 * i}; }
};

enum class Panel { None, Search, Environment, Tours, Help, Point };
enum class Action {
    None,
    PanelBody,
    Close,
    Search,
    ClearSearch,
    Result,
    Label,
    Labels,
    Tours,
    Preset,
    Back,
    Chapter,
    Pause,
    Stop,
    Help,
    Diagnostics,
    Compass,
    Tilt,
    Home,
    Zoom,
    Environment,
    EnvTab,
    Clock,
    Daylight,
    TimeStep,
    Cycle,
    Date,
    Weather,
    Clouds,
    Speed,
    Direction,
    WindAuto,
    Waves,
    Lightning,
    Cover,
    Fog,
    AtmosphereAuto,
    CopyPoint,
    FlyHere,
    GroundHere,
    ResetDate
};

struct Control {
    Action action{};
    Rect bounds{};
    int index{};
    std::string_view tip{};
    const Place* place{};
    bool matches(const Control& rhs) const {
        return action == rhs.action && index == rhs.index && place == rhs.place;
    }
    bool slider() const;
    float fraction(float x) const;
};

struct Environment {
    bool waves{true}, lightning{true}, changedTime{};
    std::optional<SolarTrack> date;
    std::optional<double> cover, fog;
    bool customWind{};
    double speed{}, direction{};
    // Actual rendered weather for the controls, including transitions and METAR.
    double cloudFraction{}, mist{};
    void setWind(Wind);
    void apply(Frame&);
    void setTime(Flight&, double localHour);
    void play(Flight&);
    void selectWeather(Flight&, int index);
    void scrub(Flight&, const Control&, float x);
    void setDate(double fraction);
    std::string dateName() const;
    double dateFraction() const;
    double sunrise(double latitude) const;
    static double speedFraction(double speed);

  private:
    // Keep the cloud pattern in place when a user edits the wind mid-flight.
    bool overriding{}, initialized{};
    double offsetX{}, offsetY{}, lastSeconds{};
    Wind previous{};
    void readWind(Wind);
};

// The renderer registers hits while drawing, so layout and input can never
// disagree about the size of text, visibility of panels or display density.
struct Explorer {
    explicit Explorer(const std::filesystem::path& data) : places(data) {}
    Places places;
    MapLabels names;
    std::optional<Place> destination;
    Environment env;
    Panel panel{};
    int envTab{};
    bool labels{true}, stats{}, hint{true};
    Geo point{};
    float pointX{}, pointY{};
    std::array<float, 65> cursorX{};
    int textPosition(float x) const;
    double copied{};
    float width{}, height{}, mouseX{-1}, mouseY{-1}, density{1};
    double hoverTime{};
    Control pressed{}, hover{};
    std::vector<Control> controls;
    bool searching() const { return panel == Panel::Search; }
    bool over(const Control& control) const { return control.matches(hover); }
    bool add(Control);
    Control hit(float x, float y) const;
    void begin(float logicalWidth, float logicalHeight);
    void go(Flight&, const Place&, bool keepSun);
    void preset(Flight&, int view);
};
} // namespace frog
