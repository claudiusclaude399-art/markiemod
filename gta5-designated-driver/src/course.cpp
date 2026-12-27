// The road ahead as a line we can measure against: "40 m further on, 3 m to the left". Everything about who is in our
// way is judged along this line, not along wherever the bonnet happens to point.
#include "app.h"

namespace course {
namespace {
constexpr float kStep = 8;
std::vector<Vec3> line, trail; bool sure = false; float openFor = 0, moved = 0; int slot = -1, walkedAt = 0;

bool sample(int s, std::vector<Vec3>& p) {
    p.clear();
    for (int i = 0; i < 24; ++i) {
        NVec3 v{};
        if (!N::GET_POS_ALONG_GPS_TYPE_ROUTE(&v, true, kStep * float(i), s)) break;
        Vec3 q = toVec(v);
        if (i == 0 ? (q - F.pos).flat().len() > 45 : (q - p.back()).flat().len() > kStep * 1.6f) break;   // not a route starting at us: ignore it
        p.push_back(q);
    }
    return p.size() >= 4 && (p.front() - p.back()).flat().len() > kStep;
}
float bend(const std::vector<Vec3>& p, size_t i) { return wrapDeg(dirHeading(p[i + 1] - p[i]) - dirHeading(p[i] - p[i - 1])); }

// The route may start with a hop from our lane to the middle of the road. That is not a bend, so leave it out.
size_t skipHop(const std::vector<Vec3>& p) {
    if ((p[0] - F.pos).flat().len() > 1.2f) return 0;
    for (size_t j = 1; j <= 4 && j + 2 < p.size(); ++j)
        if (std::fabs(bend(p, j)) > 1) return std::fabs(wrapDeg(dirHeading(p[j + 2] - p[j + 1]) - F.heading)) < 40 ? j + 1 : 1;
    return 1;
}

bool walkNodes(std::vector<Vec3>& p) {   // no route: feel our way along the road nodes up to the next junction
    Vec3 q = F.pos, dir = headingDir(F.heading);
    p.clear();
    for (int i = 0; i < 12; ++i) {
        NVec3 at{}; float h = 0, lim;
        if (!N::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(q.x, q.y, q.z, &at, &h, 1, 3.f, 0.f)) break;
        Vec3 n = toVec(at), u = headingDir(h);
        if (u.dot(dir) < 0) u = u * -1;
        if (u.dot(dir) < 0.75f || (n - q).flat().len() > 40) break;
        Vec3 on = n + u * (q - n).flat().dot(u);
        if (!p.empty() && (on - p.back()).flat().len() < 2) break;
        p.push_back(on);
        if (i && (driver::limitAt(on, &lim) & Road::Junction)) break;
        q = on + u * 12; dir = u;
    }
    return p.size() >= 3;
}
}  // namespace

On locate(Vec3 p) {
    On best; float bd = 1e9f, run = 0;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        Vec3 a = (line[i + 1] - line[i]).flat(); float len = std::fmax(a.len(), 0.01f); Vec3 u = a * (1 / len), q = (p - line[i]).flat();
        float t = q.dot(u), c = clampv(t, i ? 0.f : -1e4f, i + 2 == line.size() ? 1e4f : len), off = (q - u * c).len();
        if (off < bd) { bd = off; best.s = run + c; best.d = q.dot(leftOf(u)); best.h = dirHeading(u); best.curve = i + 2 < line.size() ? wrapDeg(dirHeading(line[i + 2] - line[i + 1]) - best.h) / kDeg / len : 0; }
        run += len;
    }
    if (std::fabs(best.curve) > 0.06f) best.curve = 0;
    return best;
}
Vec3 at(float s, float d) {
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        Vec3 a = line[i + 1] - line[i]; float len = std::fmax(a.flat().len(), 0.01f);
        if (s <= len || i + 2 == line.size()) return line[i] + a * (s / len) + leftOf(a.flat().norm()) * d;
        s -= len;
    }
    return F.pos;
}
const std::vector<Vec3>& points() { return line; }
bool firm() { return sure; }
float open() { return openFor; }
float shifted() { float m = moved; moved = 0; return m; }
void reset() { line.clear(); trail.clear(); sure = false; slot = -1; walkedAt = 0; moved = 0; openFor = 0; }

bool update(int want, bool routed) {   // true when there is a GPS route to follow
    static std::vector<Vec3> p; bool found = false;
    if (routed) {
        if (slot >= 0) found = sample(slot, p);
        for (int i = 0; !found && i < 3; ++i) if (sample((want + i) % 3, p)) { slot = (want + i) % 3; found = true; }
        if (!found) slot = -1;
    }
    float before = line.size() > 1 ? locate(F.pos).d : 0; bool had = line.size() > 1;
    if (found) {
        size_t j = skipHop(p);
        if (p.size() - j >= 3) p.erase(p.begin(), p.begin() + long(j));
        // What was ahead a moment ago is beside us now. Remember it, or the stretch we are on would be guesswork in a bend.
        Vec3 u = (p[1] - p[0]).flat().norm();
        while (!trail.empty() && (trail.back() - p[0]).flat().dot(u) > -1) trail.pop_back();
        if (!trail.empty() && line.size() > 1) {
            On was = locate(trail.back()), next = locate(p[0]);
            if (std::fabs(next.d) > 3 || next.s - was.s > 70) trail.clear();   // the route has changed
            else for (float q = was.s + 4; q < next.s - 1; q += 4) trail.push_back(at(q, 0));
        }
        while (trail.size() > 2 && (trail[1] - F.pos).flat().len() > 45) trail.erase(trail.begin());
        std::vector<Vec3> full = trail;
        if (trail.empty()) trail.push_back(p[0]);
        full.insert(full.end(), p.begin(), p.end());
        p = full;
        sure = true;
    } else {
        if (sure || line.empty() || F.now - walkedAt > 300) { walkedAt = F.now; sure = walkNodes(p); if (!sure) p = {F.pos, F.pos + headingDir(F.heading) * 15, F.pos + headingDir(F.heading) * 30}; }
        else return false;
        trail.clear();
    }
    line = p;
    Vec3 u = (line[1] - line[0]).flat().norm(); float along = (F.pos - line[0]).flat().dot(u);
    line.insert(line.begin(), line[0] + u * (std::fmin(along, 0.f) - 30));   // carry it back past us, for whoever is alongside
    openFor = 0;   // how far it runs without a real turn
    float from = locate(F.pos).s, run = 0;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        run += (line[i + 1] - line[i]).flat().len(); openFor = run - from;
        if (i + 2 < line.size() && (std::fabs(bend(line, i + 1)) > 28 || (i + 3 < line.size() && std::fabs(wrapDeg(dirHeading(line[i + 3] - line[i + 2]) - dirHeading(line[i + 1] - line[i]))) > 34)) && run > from - 4) break;
    }
    if (had) moved += locate(F.pos).d - before;
    return found;
}
}  // namespace course
