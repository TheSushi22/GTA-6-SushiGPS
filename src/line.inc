// The other look of the route on the road: one solid line. Not a header: arrows.inc includes this.
//
// From GPS-Tools by Broekmans (MIT, see vendor/gps-tools), where it was worked out: the game's own marker
// arrow, laid on its side and stretched, is a strip with straight ends and a small bend in its middle, so
// strips of any length join into a line and the bend goes with the curve. The game forgets
// its markers after each frame, so the strips are asked for in every one, where it closes its list of them.
// (That place, and the list's room for 128, were read in the title's code and measured in the running game.)

constexpr std::uint32_t kShowMarkerRva = 0x39FF910; // void (const RoadMarker*)
constexpr std::uint8_t kShowMarkerCode[28] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0xE8, 0xF2, 0x14, 0x82, 0x01,
                                              0x84, 0xC0, 0x0F, 0x84, 0x85, 1,    0,    0,    0xE8, 0xA5, 0x69, 0x58, 0x01, 0x84};
struct alignas(16) RoadMarker {
    float at[4], facing[4], turn[4], size[4], none[4]; // turn: about x, y and z in radians, done y first, then x, then z
    std::uint32_t kind, colour;                        // 0xAABBGGRR
    std::uint64_t zero, no_picture;
    std::uint32_t flags, zero2;
};
static_assert(sizeof(RoadMarker) == 0x70 && offsetof(RoadMarker, kind) == 0x50 && offsetof(RoadMarker, no_picture) == 0x60);
constexpr std::uint32_t kCloseMarkersRva = 0xB16980, // void (): once a frame, before the markers are placed and drawn
                        kShownMarkersRva = 0x9162C10; // u16: how many the last frame had
constexpr std::size_t kCloseMarkersStolen = 5; // push r14; push rsi; push rdi; push rbx
constexpr std::uint8_t kCloseMarkersCode[kCloseMarkersStolen] = {0x41, 0x56, 0x56, 0x57, 0x53};
constexpr std::uint32_t kMarkerArrow = 0x0C5B4035; // joaat("MARKERTYPE_ARROW")
constexpr std::uint64_t kNoPicture = 0xFFFFFFFF003FFFFFULL;

constexpr float kStep = 3.0f;        // metres between the line's points
constexpr float kLineReach = 125.0f, kLineReachMost = 160.0f; // at a standstill, and at most: further with speed
constexpr float kLineBehind = 27.0f; // it goes on this far behind the car, so it does not begin in view
constexpr float kLineRound = 6.0f;   // corners are rounded over this much of the route either way
constexpr float kLineThick = 0.05f, kStripWide = 0.3f, kStripScale = kStripWide / 0.39f, kStripBend = 0.271f * kStripScale,
                kStripEnds = 0.1305f * kStripScale, kStripLong = 0.997f; // the marker arrow's outline
constexpr int kStripMost = 24, kStripMission = 12; // at one time; fewer on a mission's route, which has markers of its own
constexpr int kStripSteps = 8;                   // points a strip covers at most

struct RoadPoint {
    float x, y, z, road;     // road: the route's own height, z the ground's once it is known
    float line[2], up[3];    // the way it runs, and the road's normal
    float from;              // metres from here to the end of the route
    int k;                   // which step of the route, counted from its end: it lies still while the game drops what is passed
    bool ground;
    std::uint64_t asked;     // when the ground was last asked for
    float limit;             // the racing look: the fastest to be here and still make every bend from here on, in m/s
};
struct {
    std::vector<RoadPoint> list; // furthest along the route first
    float left = 0.0f, speed = 0.0f, pace = 0.0f; // metres to go at the last look, and the speed then; pace: without its jumps
    std::uint64_t at = 0;
    bool race = false;                                // the racing look: the four below are its own
    float wanted = 200.0f, grip = 8.0f, brake = 5.5f; // how far ahead it is asked to reach; m/s2 in a bend, and braking for it
    float going = 0.0f;                               // the speed, looked at more often than the places are
} g_road;
bool g_line_works = false;                           // the marker's code is as expected
std::atomic<bool> g_line_live{false};                // there is a line to draw

float line_reach(float pace) { return (std::min)(kLineReachMost, kLineReach + 2.0f * pace); }

// --- the racing look: chevrons that turn yellow, then red, where the car is too fast for the bend ahead ---
//
// The same marker as the line's, but with its tip along the road and not stretched: a chevron. Unlike the game's
// race icons, which share one colour, every marker has its own.

constexpr float kRaceBend = 25.0f;     // a bend's radius is measured over this much of the route either way
constexpr float kRaceFastest = 100.0f; // m/s: no limit
constexpr float kRaceEase = 1.08f, kRaceBrake = 1.25f; // this many times the limit is all yellow, and all red
constexpr std::uint32_t kRaceYellow = 0x00C8FF, kRaceRed = 0x1E1EFF; // 0xBBGGRR
constexpr float kRaceWide = 1.9f, kRaceDeep = 1.8f, kRaceLift = 0.07f; // the chevron at 100%: metres across, the marker's scale along the road, metres above it
constexpr int kRaceMost = 40, kRaceMission = 20; // at one time; fewer on a mission's route, which has markers of its own
constexpr int kMarkerRoom = 128, kMarkerSpare = 24; // the game's list of markers, and what is always left free in it
constexpr int kRaceLookOn = 40;        // steps past the furthest chevron in which a bend still counts
constexpr float kRaceGrip[] = {6.0f, 8.0f, 11.0f}, kRaceBraking[] = {4.5f, 5.5f, 7.0f}; // Careful, Normal, Fast

// The fastest through a bend that turns by the angle between (ix, iy) and (ox, oy), the way over the kRaceBend metres
// before a place and after it. On an arc that angle is kRaceBend / radius; and speed^2 = grip * radius.
float bend_speed(float ix, float iy, float ox, float oy, float grip)
{
    if (std::hypot(ix, iy) < 3.0f || std::hypot(ox, oy) < 3.0f)
        return kRaceFastest;
    const float angle = std::fabs(std::atan2(ix * oy - iy * ox, ix * ox + iy * oy));
    return angle < 0.001f ? kRaceFastest : (std::min)(kRaceFastest, std::sqrt(grip * kRaceBend / angle));
}

// How far the racing look reaches: as asked, or further when it takes that to show where to brake.
float race_reach(float wanted, float pace, float brake)
{
    return (std::max)((std::min)(wanted, 400.0f), (std::min)(300.0f, pace * pace / (2.0f * brake) + 40.0f));
}
float road_reach() { return g_road.race ? race_reach(g_road.wanted, g_road.pace, g_road.brake) : line_reach(g_road.pace); }

std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    std::uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const float from = static_cast<float>(a >> shift & 0xFF), to = static_cast<float>(b >> shift & 0xFF);
        out |= static_cast<std::uint32_t>(std::lround(from + (to - from) * t)) << shift;
    }
    return out;
}

// The colour of a chevron where `limit` is the most, for a car at `speed`; `good` while it is slow enough.
std::uint32_t race_colour(float speed, float limit, std::uint32_t good)
{
    const float times = speed / (std::max)(limit, 1.0f);
    return times <= kRaceEase ? mix(good, kRaceYellow, (times - 1.0f) / (kRaceEase - 1.0f))
                              : mix(kRaceYellow, kRaceRed, (times - kRaceEase) / (kRaceBrake - kRaceEase));
}

// The turn that lays the marker flat on ground with the normal `up`, its tip along `line`.
void lay_flat(const float line[3], const float up[3], float turn[3])
{
    const double l = std::hypot(up[0], up[1], up[2]), n[3] = {up[0] / l, up[1] / l, up[2] / l};
    const double along = line[0] * n[0] + line[1] * n[1] + line[2] * n[2];
    double f[3] = {line[0] - along * n[0], line[1] - along * n[1], line[2] - along * n[2]};
    const double fl = std::hypot(f[0], f[1], f[2]);
    for (double& v : f)
        v /= fl;
    const double right[3] = {f[1] * n[2] - f[2] * n[1], f[2] * n[0] - f[0] * n[2], f[0] * n[1] - f[1] * n[0]};
    const double x = std::asin(std::clamp(-n[2], -1.0, 1.0)); // the arrow's back is its y axis, which points down
    const double z = std::hypot(n[0], n[1]) > 1e-4 ? std::atan2(n[0], -n[1]) : std::atan2(right[1], right[0]);
    const double a = std::cos(z) * right[0] + std::sin(z) * right[1], b = -std::sin(z) * right[0] + std::cos(z) * right[1];
    turn[0] = static_cast<float>(x);
    turn[1] = static_cast<float>(std::atan2(std::sin(x) * b - std::cos(x) * right[2], a));
    turn[2] = static_cast<float>(z);
}

// The points of the line on the whole of a route, `p` its places, the car being at `car`. False when the
// car is not on it. The points that lie already keep the ground found under them.
bool place_road(const std::vector<Point>& p, Point car, float speed, std::uint64_t now)
{
    const std::size_t n = p.size();
    if (n < 2)
        return false;
    std::vector<float> left(n); // metres from each place to the end
    for (std::size_t i = n - 1; i-- > 0;) {
        const float d = flat(p[i], p[i + 1]);
        if (!(d < 5000.0f))
            return false;
        left[i] = left[i + 1] + d;
    }
    float best = 30.0f, here = -1.0f;
    for (std::size_t i = 0; i + 1 < n && left[0] - left[i] < 400.0f; ++i) {
        const float dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y, l = dx * dx + dy * dy;
        const float t = l > 0.0f ? std::clamp(((car.x - p[i].x) * dx + (car.y - p[i].y) * dy) / l, 0.0f, 1.0f) : 0.0f;
        const float d = std::hypot(p[i].x + t * dx - car.x, p[i].y + t * dy - car.y) + (left[0] - left[i]) * 0.02f;
        if (d < best) {
            best = d;
            here = left[i] - t * (left[i] - left[i + 1]);
        }
    }
    if (here < 0.0f)
        return false;
    g_road.left = here;
    g_road.at = now;
    g_road.speed = speed > 0.0f && speed < 100.0f ? speed : 0.0f;
    g_road.pace += (g_road.speed - g_road.pace) * 0.3f;

    auto spot = [&](float from) { // the place so many metres before the end
        auto i = static_cast<std::size_t>(std::lower_bound(left.begin(), left.end(), from, std::greater<float>()) - left.begin());
        i = std::clamp<std::size_t>(i, 1, n - 1);
        const float l = left[i - 1] - left[i], t = l > 0.0f ? std::clamp((left[i - 1] - from) / l, 0.0f, 1.0f) : 1.0f;
        const Point a = p[i - 1], b = p[i];
        return Point{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.z + t * (b.z - a.z)};
    };
    std::vector<RoadPoint> list;
    const std::vector<RoadPoint>& old = g_road.list;
    const float reach = road_reach() + 25.0f, back = (std::min)(left[0], here + kLineBehind);
    const int furthest = static_cast<int>(std::ceil((here - reach) / kStep));
    float limit = kRaceFastest; // worked back from the far end: what a bend allows, more the further before it
    for (int k = furthest - (g_road.race ? kRaceLookOn : 0); static_cast<float>(k) * kStep < back; ++k) {
        const float from = static_cast<float>(k) * kStep;
        if (g_road.race && from > 0.0f) {
            const Point a = spot(from + kRaceBend), b = spot(from), c = spot(from - kRaceBend);
            limit = (std::min)(std::sqrt(limit * limit + 2.0f * g_road.brake * kStep), bend_speed(b.x - a.x, b.y - a.y, c.x - b.x, c.y - b.y, g_road.grip));
        }
        if (from < 5.0f || k < furthest)
            continue;
        const Point on = spot(from), before = spot(from + kStep), after = spot(from - kStep);
        RoadPoint a{};
        a.from = from, a.k = k, a.limit = limit;
        const float wide = std::clamp((std::min)(from, left[0] - from), 0.0f, kLineRound);
        for (int s = -4; s <= 4; ++s) {
            const Point q = spot(from + wide * static_cast<float>(s) / 4.0f);
            a.x += q.x / 9.0f, a.y += q.y / 9.0f;
        }
        a.z = a.road = (before.z + 2.0f * on.z + after.z) / 4.0f;
        const auto was = std::find_if(old.begin(), old.end(), [&](const RoadPoint& o) { return o.k == k && std::hypot(o.x - a.x, o.y - a.y) < 2.6f; });
        if (left[0] - from < kLineRound && was != old.end())
            a.x = was->x, a.y = was->y; // the game took the route before it away: it stays where it was
        const float dx = after.x - before.x, dy = after.y - before.y, length = std::hypot(dx, dy);
        if (!(length > 1.0f))
            continue; // it turns back here
        const float rise = (after.z - before.z) / length;
        a.line[0] = dx / length, a.line[1] = dy / length;
        a.up[0] = -a.line[0] * rise, a.up[1] = -a.line[1] * rise, a.up[2] = 1.0f; // the route's slope, until the road is known
        const auto same = std::find_if(old.begin(), old.end(), [&](const RoadPoint& o) { return std::hypot(o.x - a.x, o.y - a.y) < 0.3f && std::fabs(o.road - a.road) < 3.0f; });
        if (same != old.end()) {
            a.asked = same->asked;
            if (same->ground) {
                a.ground = true;
                a.z = same->z;
                std::memcpy(a.up, same->up, sizeof a.up);
            }
        } else if (std::any_of(old.begin(), old.end(), [&](const RoadPoint& o) { return o.asked && std::hypot(o.x - a.x, o.y - a.y) < kStep && std::fabs(o.road - a.road) < 3.0f; })) {
            a.asked = 1; // the route was planned anew and its points shifted: shown at once, without a gap
        }
        list.push_back(a);
    }
    if (!list.empty())
        for (const RoadPoint& o : old) // what the game has taken off its route behind the car
            if (const RoadPoint& l = list.back(); o.k == l.k + 1 && o.from < here + kLineBehind && std::hypot(o.x - l.x, o.y - l.y) < 4.5f)
                list.push_back(RoadPoint(o));
    g_road.list = std::move(list);
    return true;
}

struct Strip {
    const RoadPoint *far_end, *near_end;
    float ends[2][3], up[3], side, lift; // side: 1 the bend goes to the left of who drives along
};
struct StripMaker {
    const std::vector<RoadPoint>& list;
    float left, offset; // offset: of the ground from the route's own height, where the ground is not known
    int most;
    Strip out[kStripMost];
    int n = 0;
    const RoadPoint* point(int k) const
    {
        const int i = k - list.front().k;
        return i >= 0 && i < static_cast<int>(list.size()) && list[static_cast<std::size_t>(i)].k == k ? &list[static_cast<std::size_t>(i)] : nullptr;
    }
    float height(const RoadPoint& a) const { return a.ground ? a.z : a.road + offset; }
    // A strip from the near end over so many steps; in halves when one does not fit the road.
    void add(int from, int steps)
    {
        if (n >= most)
            return;
        const RoadPoint *a = point(from), *b = point(from - steps);
        if ((b && b->from > left) || ((!a || !b) && steps == 1)) // behind the car
            return;
        bool all = a && b;
        float side = 0.0f, off = 0.0f, sharp = 0.0f, high = 0.0f, low = 0.0f;
        if (all) {
            const float to[3] = {b->x - a->x, b->y - a->y, height(*b) - height(*a)}, l = std::hypot(to[0], to[1]);
            all = l > 0.5f * (steps > 1 ? kStep * static_cast<float>(steps) : 1.0f);
            float across[kStripSteps] = {};
            for (int i = 1; all && i < steps; ++i) {
                const RoadPoint* q = point(from - i);
                if (!q) {
                    all = false;
                    break;
                }
                const float dx = q->x - a->x, dy = q->y - a->y, u = (dx * to[0] + dy * to[1]) / l / l;
                across[i] = (dy * to[0] - dx * to[1]) / l;
                side += across[i];
                const float dz = height(*q) - height(*a) - u * to[2];
                high = (std::max)(high, dz), low = (std::min)(low, dz);
            }
            side = side >= 0.0f ? 1.0f : -1.0f;
            if (steps == 1) {
                const RoadPoint *c = point(from + 1), *d = point(from - 2);
                if (c && d)
                    side = (d->x - c->x) * (a->y - c->y) - (d->y - c->y) * (a->x - c->x) < 0.0f ? -1.0f : 1.0f;
            }
            for (int i = 1; i < steps; ++i) {
                const float more = across[i] * side - kStripBend * (1.0f - std::fabs(2.0f * static_cast<float>(i) / static_cast<float>(steps) - 1.0f));
                off = (std::max)(off, std::fabs(more)), sharp = (std::max)(sharp, more);
            }
        }
        if (steps > 1 && (!all || off > 0.25f || (steps <= 2 && sharp > 0.1f) || high > 0.08f || low < -0.15f)) {
            add(from, steps / 2);
            add(from - steps / 2, steps - steps / 2);
            return;
        }
        if (!all)
            return;
        for (int i = 0; i <= steps; ++i)
            if (const RoadPoint* q = point(from - i); q && !q->asked)
                return; // its ground is asked for in a frame or two: better late than at a wrong height
        Strip t{b, a, {{a->x, a->y, height(*a)}, {b->x, b->y, height(*b)}}, {}, side, high};
        if (a->from > left) { // it begins under the car
            if (left - b->from < 0.7f)
                return;
            int k = from;
            while (k - 1 > from - steps && point(k - 1)->from > left)
                --k;
            const RoadPoint *p = point(k), *q = point(k - 1);
            const float u = (p->from - left) / (p->from - q->from);
            t.ends[0][0] = p->x + u * (q->x - p->x);
            t.ends[0][1] = p->y + u * (q->y - p->y);
            t.ends[0][2] = height(*p) + u * (height(*q) - height(*p));
        }
        for (int i = 0; i < 3; ++i)
            t.up[i] = a->up[i] + b->up[i];
        out[n++] = t;
    }
    // All of them, nearest first, always cut at the same places of the route so that nothing moves.
    void run()
    {
        const int top = list.back().k, low = list.front().k;
        for (int c = (top - 1) / kStripSteps; c >= 0 && (c + 1) * kStripSteps > low && n < most; --c) {
            const int from = (std::min)(top, (c + 1) * kStripSteps), to = (std::max)(low, c * kStripSteps);
            if (from > to)
                add(from, from - to);
        }
    }
};

float road_offset()
{
    float sum = 0.0f;
    int known = 0;
    for (const RoadPoint& a : g_road.list)
        if (a.ground)
            sum += a.z - a.road, ++known;
    return known ? sum / static_cast<float>(known) : 0.0f;
}

// The marker for a strip. False when it is too short or too far to see.
bool pose_strip(const Strip& t, float left, float reach, std::uint32_t rgb, float strength, RoadMarker& m)
{
    const float d[3] = {t.ends[1][0] - t.ends[0][0], t.ends[1][1] - t.ends[0][1], t.ends[1][2] - t.ends[0][2]};
    const float ahead = left - (t.far_end->from + (std::min)(t.near_end->from, left)) / 2.0f;
    const float seen = (std::min)(1.0f, (reach - ahead) / 25.0f) * strength, l = std::hypot(d[0], d[1], d[2]);
    if (!(std::hypot(d[0], d[1]) > 0.3f) || !(seen > 0.02f))
        return false;
    const float f[3] = {d[0] / l, d[1] / l, d[2] / l};
    float up[3] = {t.up[0], t.up[1], t.up[2]}; // the road's normal, made square to the strip
    const float along = up[0] * f[0] + up[1] * f[1] + up[2] * f[2];
    for (int i = 0; i < 3; ++i)
        up[i] -= along * f[i];
    const float ul = std::hypot(up[0], up[1], up[2]);
    for (float& v : up)
        v /= ul;
    const float tip[3] = {(up[1] * f[2] - up[2] * f[1]) * t.side, (up[2] * f[0] - up[0] * f[2]) * t.side, (up[0] * f[1] - up[1] * f[0]) * t.side};
    m = {};
    lay_flat(tip, up, m.turn);
    for (int i = 0; i < 3; ++i)
        m.at[i] = (t.ends[0][i] + t.ends[1][i]) / 2.0f + tip[i] * kStripEnds + up[i] * (0.05f + t.lift);
    m.size[0] = m.size[3] = l / kStripLong;
    m.size[1] = kLineThick;
    m.size[2] = kStripScale;
    m.kind = kMarkerArrow;
    m.colour = (rgb & 0xFFFFFF) | static_cast<std::uint32_t>(seen * 255.0f) << 24;
    m.no_picture = kNoPicture;
    return true;
}

// --- the racing look's chevrons, each frame ---

struct Race {
    float left, reach, speed, spacing, size, offset, strength; // size: 1 is 100%; offset: as a StripMaker's
    std::uint32_t good;  // the colour while the speed is right
    int most;
    bool pulse, far_fade;
    std::uint64_t now;
};

// The place `from` metres before the end of the route, between two of the line's points. False where it has none, or
// where the ground has not been asked for yet.
bool race_point(const std::vector<RoadPoint>& list, float from, float offset, RoadPoint& out)
{
    const int k = static_cast<int>(std::floor(from / kStep));
    const auto far_one = std::lower_bound(list.begin(), list.end(), k, [](const RoadPoint& a, int b) { return a.k < b; });
    if (far_one == list.end() || far_one + 1 == list.end() || far_one->k != k || (far_one + 1)->k != k + 1)
        return false;
    const RoadPoint &a = *far_one, &b = *(far_one + 1);
    if (!a.asked || !b.asked)
        return false;
    const float t = from / kStep - static_cast<float>(k);
    auto between = [t](float p, float q) { return p + (q - p) * t; };
    out = a;
    out.from = from;
    out.x = between(a.x, b.x), out.y = between(a.y, b.y);
    out.z = between(a.ground ? a.z : a.road + offset, b.ground ? b.z : b.road + offset);
    out.limit = between(a.limit, b.limit);
    for (int i = 0; i < 2; ++i)
        out.line[i] = between(a.line[i], b.line[i]);
    for (int i = 0; i < 3; ++i)
        out.up[i] = between(a.up[i], b.up[i]);
    return std::hypot(out.line[0], out.line[1]) > 0.1f; // else it turns back here
}

// The chevrons as markers, nearest first; `out` has room for r.most. They lie at whole spacings from the route's
// end, so they stay where they are as the car drives. Far off, every other one is left out: they look closer together
// there, and the game's list of markers is short.
int race_markers(const std::vector<RoadPoint>& list, const Race& r, RoadMarker* out)
{
    if (list.size() < 2 || r.most < 3 || r.spacing < 1.0f)
        return 0;
    const float room = static_cast<float>(r.most - 2) * r.spacing;     // how far they go with none left out
    const float reach = (std::min)(r.reach, 2.0f * room), thin = 2.0f * room - reach; // every other one from `thin` on
    int n = 0;
    for (int m = static_cast<int>(std::floor((r.left - kGone) / r.spacing)); m > 0 && n < r.most; --m) {
        const float from = static_cast<float>(m) * r.spacing, ahead = r.left - from;
        if (ahead > reach)
            break;
        float seen = r.strength * (std::min)({1.0f, (ahead - kGone) / 5.0f, (reach - ahead) / 25.0f});
        if (m % 2)
            seen *= std::clamp((thin - ahead) / 15.0f, 0.0f, 1.0f);
        if (r.far_fade)
            seen *= 1.0f - (1.0f - kFarLeast) * std::clamp((ahead / reach - kFarFrom) / (1.0f - kFarFrom), 0.0f, 1.0f);
        RoadPoint a;
        if (!(seen > 0.02f) || !race_point(list, from, r.offset, a))
            continue;
        std::uint32_t rgb = race_colour(r.speed, a.limit, r.good);
        if (r.pulse) { // a light that runs away from the car, 30 m from one to the next, 30 m a second
            const float wave = (std::max)(0.0f, std::cos(6.2831853f * (from / 30.0f + static_cast<float>(r.now % 1000) / 1000.0f)));
            rgb = mix(rgb, 0xFFFFFF, 0.45f * wave * wave * wave * wave);
        }
        const float ul = std::hypot(a.up[0], a.up[1], a.up[2]), up[3] = {a.up[0] / ul, a.up[1] / ul, a.up[2] / ul};
        const float tip[3] = {a.line[0], a.line[1], 0.0f};
        RoadMarker& marker = out[n++];
        marker = {};
        lay_flat(tip, up, marker.turn);
        marker.at[0] = a.x + up[0] * kRaceLift, marker.at[1] = a.y + up[1] * kRaceLift, marker.at[2] = a.z + up[2] * kRaceLift;
        marker.size[0] = marker.size[3] = kRaceWide * r.size;
        marker.size[1] = kLineThick;
        marker.size[2] = kRaceDeep * r.size;
        marker.kind = kMarkerArrow;
        marker.colour = rgb | static_cast<std::uint32_t>(seen * 255.0f) << 24;
        marker.no_picture = kNoPicture;
    }
    return n;
}
