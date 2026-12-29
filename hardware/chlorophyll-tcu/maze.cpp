// Small maze router for route_board.py: 2 signal layers (0 = front, 1 = back), 0.1 mm grid, rip-up and retry.
// stdin, in units of 0.1 mm:  W H clearance viaRadius
//   R x1 y1 x2 y2 layerMask net   pad (net -1: obstacle)        K x y r          no copper within r of a point
//   S x1 y1 x2 y2 layerMask       slow area (power pour)        P net x1 y1 x2 y2   plane rectangle, X = hole in it
//   G net net                      pair: keep the two lines side by side
//   C net width nPads (x1 y1 x2 y2 mask)*       connect the pads       V net width x1 y1 x2 y2 mask   pad to plane, by a via
// stdout: T conn layer x1 y1 x2 y2 | O conn x y | F conn (failed)
#include <bits/stdc++.h>
using namespace std;
struct Rc { double a, b, c, d; int m, net; };
struct Conn { int net; double w; vector<Rc> pads; bool plane; };
struct Seg { int l, x1, y1, x2, y2; };
struct Route { vector<Seg> s; vector<pair<int,int>> v; bool ok = false; };
int W, H; double CL, VR;
vector<Rc> pads, slow, planes, holes; vector<array<double,3>> keep; vector<Conn> cs; vector<Route> rt;
inline int id(int l, int x, int y) { return (l * H + y) * W + x; }
template<class F> void nearRect(double a, double b, double c, double d, double r, F f) {
    for (int y = max(0., ceil(b - r)); y <= min(H - 1., floor(d + r)); y++) for (int x = max(0., ceil(a - r)); x <= min(W - 1., floor(c + r)); x++) {
        double dx = max({a - x, 0., x - c}), dy = max({b - y, 0., y - d}); if (dx * dx + dy * dy < r * r - 1e-6) f(x, y); } }
template<class F> void nearSeg(const Seg& s, double r, F f) {
    for (int y = max(0., ceil(min(s.y1, s.y2) - r)); y <= min(H - 1., floor(max(s.y1, s.y2) + r)); y++) for (int x = max(0., ceil(min(s.x1, s.x2) - r)); x <= min(W - 1., floor(max(s.x1, s.x2) + r)); x++) {
        double vx = s.x2 - s.x1, vy = s.y2 - s.y1, n = vx * vx + vy * vy, t = n ? clamp(((x - s.x1) * vx + (y - s.y1) * vy) / n, 0., 1.) : 0, dx = x - s.x1 - t * vx, dy = y - s.y1 - t * vy;
        if (dx * dx + dy * dy < r * r - 1e-6) f(x, y); } }
vector<float> hist, histV; map<int,int> mate;
bool route(int ci, double pres) {
    Conn& c = cs[ci]; int N = 2 * W * H; double hw = c.w / 2, e = 0.12;
    vector<uint8_t> hard(N), hv(W * H), slo(N); vector<float> occ(N), ov(W * H);
    auto edge = [&](double r) { return r + 3.2; };
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        double q = min({x, y, W - 1 - x, H - 1 - y});
        if (q < edge(hw)) hard[id(0, x, y)] = hard[id(1, x, y)] = 1; if (q < edge(VR)) hv[y * W + x] = 1; }
    for (auto& k : keep) { nearRect(k[0], k[1], k[0], k[1], k[2] + hw, [&](int x, int y) { hard[id(0, x, y)] = hard[id(1, x, y)] = 1; }); nearRect(k[0], k[1], k[0], k[1], k[2] + VR, [&](int x, int y) { hv[y * W + x] = 1; }); }
    for (auto& p : pads) {
        if (p.net != c.net) for (int l = 0; l < 2; l++) if (p.m >> l & 1) nearRect(p.a, p.b, p.c, p.d, hw + CL + e, [&](int x, int y) { hard[id(l, x, y)] = 1; });
        nearRect(p.a, p.b, p.c, p.d, VR + (p.net == c.net ? 0.6 : CL + e), [&](int x, int y) { hv[y * W + x] = 1; }); }
    for (auto& s : slow) for (int l = 0; l < 2; l++) if (s.m >> l & 1) nearRect(s.a, s.b, s.c, s.d, 0.5, [&](int x, int y) { slo[id(l, x, y)] = 1; });
    for (size_t o = 0; o < cs.size(); o++) if ((int)o != ci) {
        bool same = cs[o].net == c.net;
        for (auto& v : rt[o].v) {
            nearRect(v.first, v.second, v.first, v.second, same ? 6.5 : 2 * VR + CL, [&](int x, int y) { if (same) hv[y * W + x] = 1; else ov[y * W + x] += 1; });
            if (!same) nearRect(v.first, v.second, v.first, v.second, VR + hw + CL + e, [&](int x, int y) { occ[id(0, x, y)] += 1; occ[id(1, x, y)] += 1; }); }
        if (!same) for (auto& s : rt[o].s) {
            nearSeg(s, cs[o].w / 2 + hw + CL + e, [&](int x, int y) { occ[id(s.l, x, y)] = 1; });
            nearSeg(s, cs[o].w / 2 + VR + CL + e, [&](int x, int y) { ov[y * W + x] = max(ov[y * W + x], 1.f); }); } }
    vector<uint8_t> goalV, by(N);                          // a pair: cheaper next to the other line
    if (mate.count(c.net)) for (size_t o = 0; o < cs.size(); o++) if (cs[o].net == mate[c.net]) for (auto& s : rt[o].s) nearSeg(s, 5.5, [&](int x, int y) { by[id(s.l, x, y)] = 1; });
    if (c.plane) { goalV.assign(W * H, 0);
        for (auto& p : planes) if (p.net == c.net) for (int y = max(0., p.b); y <= min(H - 1., p.d); y++) for (int x = max(0., p.a); x <= min(W - 1., p.c); x++) goalV[y * W + x] = 1;
        for (auto& p : holes) if (p.net == c.net) for (int y = max(0., p.b); y <= min(H - 1., p.d); y++) for (int x = max(0., p.a); x <= min(W - 1., p.c); x++) goalV[y * W + x] = 0; }
    Route r; vector<int> tree; vector<uint8_t> done(c.pads.size());
    auto cells = [&](Rc p, vector<int>& out) { if (p.m == 3) { double k = (p.c - p.a) / 4, n = (p.d - p.b) / 4; p.a += k; p.c -= k; p.b += n; p.d -= n; }     // through-hole pads are round
        for (int l = 0; l < 2; l++) if (p.m >> l & 1) for (int y = ceil(p.b + min(hw, (p.d - p.b) / 2 - .6)); y <= floor(p.d - min(hw, (p.d - p.b) / 2 - .6)); y++) for (int x = ceil(p.a + min(hw, (p.c - p.a) / 2 - .6)); x <= floor(p.c - min(hw, (p.c - p.a) / 2 - .6)); x++) if (x >= 0 && y >= 0 && x < W && y < H && !hard[id(l, x, y)]) out.push_back(id(l, x, y)); };
    cells(c.pads[0], tree); done[0] = 1; size_t left = c.plane ? 1 : c.pads.size() - 1;
    vector<int> dist(N), prev(N), tgt(N, -1);
    for (size_t i = 1; i < c.pads.size(); i++) { vector<int> t; cells(c.pads[i], t); for (int q : t) tgt[q] = i; }
    while (left--) {
        fill(dist.begin(), dist.end(), INT_MAX); using Q = pair<int,int>; priority_queue<Q, vector<Q>, greater<Q>> q; int hit = -1; bool vhit = false;
        for (int t : tree) { dist[t] = 0; prev[t] = -1; q.push({0, t}); }
        while (!q.empty()) {
            auto [d, u] = q.top(); q.pop(); if (u >= N) { hit = u - N; vhit = true; break; } if (d != dist[u]) continue;
            if (tgt[u] >= 0 && !done[tgt[u]]) { hit = u; break; }
            int l = u / (W * H), y = u / W % H, x = u % W;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) {
                int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; int v = id(l, X, Y); if (hard[v]) continue;
                double k = (dx && dy ? 14.2 : 10) * (slo[v] ? 4 : 1) * (by[v] ? 0.4 : 1); if (occ[v] > 0) k += 10 * pres * (1 + hist[v]); int nd = d + (int)k; if (nd < dist[v]) { dist[v] = nd; prev[v] = u; q.push({nd, v}); } }
            int g = y * W + x;
            if (!hv[g]) { double k = 120; if (ov[g] > 0) k += 60 * pres * (1 + histV[g]);
                bool near = false; for (int s = 0, t = u; s < 8 && prev[t] >= 0; s++, t = prev[t]) near |= t / (W * H) != prev[t] / (W * H);      // two vias too close
                if (near) continue;
                if (c.plane && goalV[g]) q.push({d + (int)k, u + N});
                int v = id(1 - l, x, y); if (!hard[v] && d + (int)k < dist[v]) { dist[v] = d + (int)k; prev[v] = u; q.push({dist[v], v}); } } }
        if (hit < 0) { rt[ci] = Route(); return false; }
        if (vhit) r.v.push_back({hit % W, hit / W % H});
        if (tgt[hit] >= 0) { done[tgt[hit]] = 1; cells(c.pads[tgt[hit]], tree); }
        vector<int> p; for (int u = hit; u >= 0; u = prev[u]) p.push_back(u);
        tree.insert(tree.end(), p.begin(), p.end());
        for (size_t i = 0; i + 1 < p.size();) { int l = p[i] / (W * H), x = p[i] % W, y = p[i] / W % H;
            if (p[i + 1] / (W * H) != l) { r.v.push_back({x, y}); i++; continue; }
            int dx = p[i + 1] % W - x, dy = p[i + 1] / W % H - y; size_t j = i + 1; while (j + 1 < p.size() && p[j + 1] / (W * H) == l && p[j + 1] % W - p[j] % W == dx && p[j + 1] / W % H - p[j] / W % H == dy) j++;
            r.s.push_back({l, x, y, p[j] % W, p[j] / W % H}); i = j; } }
    r.ok = true; rt[ci] = r; return true;
}
double segd(const Seg& a, const Seg& b) { double m = 1e9; int n = max(abs(a.x2 - a.x1), abs(a.y2 - a.y1)); for (int i = 0; i <= n; i++) { double x = a.x1 + (n ? (a.x2 - a.x1) * (double)i / n : 0), y = a.y1 + (n ? (a.y2 - a.y1) * (double)i / n : 0);
    double vx = b.x2 - b.x1, vy = b.y2 - b.y1, k = vx * vx + vy * vy, t = k ? clamp(((x - b.x1) * vx + (y - b.y1) * vy) / k, 0., 1.) : 0; m = min(m, hypot(x - b.x1 - t * vx, y - b.y1 - t * vy)); } return m; }
bool clash(int a, int b) {
    if (cs[a].net == cs[b].net) return false; bool bad = false; double wa = cs[a].w / 2, wb = cs[b].w / 2;
    auto mark = [&](const Seg& s, bool via) { nearSeg(s, 1.5, [&](int x, int y) { if (via) histV[y * W + x] += 1; else hist[id(s.l, x, y)] += 1; }); bad = true; };
    for (auto& s : rt[a].s) { for (auto& t : rt[b].s) if (s.l == t.l && max(min(s.x1, s.x2), min(t.x1, t.x2)) - min(max(s.x1, s.x2), max(t.x1, t.x2)) < 20 && max(min(s.y1, s.y2), min(t.y1, t.y2)) - min(max(s.y1, s.y2), max(t.y1, t.y2)) < 20 && segd(s, t) < wa + wb + CL - 1e-3) { mark(s, 0); mark(t, 0); }
        for (auto& v : rt[b].v) { Seg t{s.l, v.first, v.second, v.first, v.second}; if (segd(t, s) < wa + VR + CL - 1e-3) { mark(t, 1); mark(t, 0); } } }
    for (auto& v : rt[a].v) { Seg s{0, v.first, v.second, v.first, v.second};
        for (auto& t : rt[b].s) if (segd(s, t) < wb + VR + CL - 1e-3) { Seg q = s; q.l = t.l; mark(q, 1); mark(q, 0); }
        for (auto& u : rt[b].v) if (hypot(u.first - v.first, u.second - v.second) < 2 * VR + CL - 1e-3) mark(s, 1); }
    return bad; }
int main() {
    cin >> W >> H >> CL >> VR; string k;
    while (cin >> k) { Rc r{}; 
        if (k == "R") { cin >> r.a >> r.b >> r.c >> r.d >> r.m >> r.net; pads.push_back(r); }
        else if (k == "K") { array<double,3> a; cin >> a[0] >> a[1] >> a[2]; keep.push_back(a); }
        else if (k == "G") { int a, b; cin >> a >> b; mate[a] = b; mate[b] = a; }
        else if (k == "S") { cin >> r.a >> r.b >> r.c >> r.d >> r.m; slow.push_back(r); }
        else if (k == "P" || k == "X") { cin >> r.net >> r.a >> r.b >> r.c >> r.d; (k == "P" ? planes : holes).push_back(r); }
        else { Conn c; c.plane = k == "V"; int n = 1; cin >> c.net >> c.w; if (!c.plane) cin >> n; while (n--) { cin >> r.a >> r.b >> r.c >> r.d >> r.m; c.pads.push_back(r); } cs.push_back(c); } }
    rt.resize(cs.size()); hist.assign(2 * W * H, 0); histV.assign(W * H, 0); vector<int> todo(cs.size()); iota(todo.begin(), todo.end(), 0); set<int> failed;
    vector<Route> best; size_t bestn = 1e9; auto t0 = chrono::steady_clock::now();
    for (int it = 0; it < 60 && !todo.empty(); it++) {
        for (int c : todo) if (!route(c, it ? 1.5 * pow(1.3, min(it, 12)) : 0.6)) failed.insert(c); else failed.erase(c);
        set<int> bad; for (size_t a = 0; a < cs.size(); a++) for (size_t b = a + 1; b < cs.size(); b++) if (clash(a, b)) { bad.insert(a); bad.insert(b); }
        cerr << "pass " << it << ": " << bad.size() << " in conflict, " << failed.size() << " without a path\n";
        if (bad.size() + failed.size() < bestn) { bestn = bad.size() + failed.size(); best = rt; }
        todo.assign(bad.begin(), bad.end()); if (it % 2) reverse(todo.begin(), todo.end());
        if (chrono::duration<double>(chrono::steady_clock::now() - t0).count() > 240) break; }
    rt = best;                      // drop what still conflicts, so that the file never holds a short circuit
    for (size_t a = 0; a < cs.size(); a++) for (size_t b = a + 1; b < cs.size(); b++) if (clash(a, b)) rt[cs[a].plane ? b : a] = Route();
    for (size_t i = 0; i < cs.size(); i++) { if (!rt[i].ok) cout << "F " << i << "\n"; for (auto& s : rt[i].s) cout << "T " << i << " " << s.l << " " << s.x1 << " " << s.y1 << " " << s.x2 << " " << s.y2 << "\n"; for (auto& v : rt[i].v) cout << "O " << i << " " << v.first << " " << v.second << "\n"; }
}
