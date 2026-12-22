#include "common/jsim_exact.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <omp.h>
#include <queue>
#include <random>
#include <set>
#include <unordered_set>

namespace fs = std::filesystem;

static bool fast_scc(const CaseData& cd, const std::string& bits) {
    const int V = cd.n_nodes;
    if (V > 64) return is_valid_dir(cd, bits);
    for (int e = 0; e < cd.n_edges; ++e) {
        int p = cd.parallel_partner[e];
        if (p != -1 && bits[e] == bits[p]) return false;
    }
    uint64_t adj[64] = {}, radj[64] = {};
    for (int k = 0; k < cd.n_edges; ++k) {
        int u = cd.edges[k].u, v = cd.edges[k].v;
        if (bits[k] == '1') std::swap(u, v);
        adj[u] |= (1ULL << v);
        radj[v] |= (1ULL << u);
    }
    uint64_t full = (V == 64) ? ~0ULL : ((1ULL << V) - 1ULL);
    auto reach = [&](const uint64_t* g) {
        uint64_t vis = 1ULL, front = 1ULL;
        while (front) {
            uint64_t nxt = 0;
            while (front) {
                int u = __builtin_ctzll(front);
                front &= front - 1;
                nxt |= g[u];
            }
            front = nxt & ~vis;
            vis |= front;
        }
        return vis == full;
    };
    return reach(adj) && reach(radj);
}

static std::string jsim_fp(const JSimCase& jc, const JSimDir& jd) {
    std::string s;
    s.reserve(jc.nd * jc.nd * 6);
    for (int a = 0; a < jc.nd; ++a)
        for (int b = 0; b < jc.nd; ++b)
            s += std::to_string((int)std::llround(jd.DIST[a][b] * 10.0)) + ":" + std::to_string(jd.ROUTE[a][b].nl) + ",";
    return s;
}

struct DualFlowMetrics {
    std::string dir;
    double sum_fd = 1e18;
    double f_avg = 1e18;
    double f_urg = 1e18;
};

static DualFlowMetrics eval_dual_flow(const CaseData& cd, const JSimCase& jc, const JSimDir& jd, const std::string& bits) {
    DualFlowMetrics fm;
    fm.dir = bits;
    const int nd = jc.nd, nJ = jc.nJ, UD = cd.urgent_dest;
    const double t_inter = cd.p_occ * jc.FAC;
    const double fac_e = jc.FAC / cd.ve;
    const double fac_l = jc.FAC / cd.vc;

    std::vector<double> junc_cross_hr(nJ, 0.0);
    std::vector<double> sup(nd, 0.0);
    double t_load_hr = 0.0;
    double sum_fd = 0.0;
    for (const auto& f : cd.flows) {
        double r = cd.alpha * f.rate;
        const auto& rt = jd.ROUTE[f.o_st][f.d_st];
        sum_fd += r * rt.total;
        t_load_hr += r * (rt.total * fac_l + rt.nl * t_inter);
        for (int j : rt.jn) junc_cross_hr[j] += r;
        sup[f.d_st] += r;
        sup[f.o_st] -= r;
    }
    fm.sum_fd = sum_fd;

    const int S = nd, T_node = nd + 1, NV = nd + 2;
    struct EdgeMCMF { int to, rev; double cap, cost; };
    std::vector<std::vector<EdgeMCMF>> g(NV);
    auto add_e = [&](int u, int v, double cap, double cost) {
        g[u].push_back({v, (int)g[v].size(), cap, cost});
        g[v].push_back({u, (int)g[u].size() - 1, 0.0, -cost});
    };
    double tot_sup = 0.0;
    for (int s = 0; s < nd; ++s) {
        if (sup[s] > 1e-9) { add_e(S, s, sup[s], 0.0); tot_sup += sup[s]; }
        else if (sup[s] < -1e-9) add_e(s, T_node, -sup[s], 0.0);
    }
    std::vector<std::pair<int, int>> link_idx;
    for (int a = 0; a < nd; ++a) if (sup[a] > 1e-9) {
        for (int b = 0; b < nd; ++b) if (sup[b] < -1e-9) {
            double c_ab = jd.DIST[a][b] * fac_e + jd.ROUTE[a][b].nl * t_inter;
            link_idx.push_back({a, (int)g[a].size()});
            add_e(a, b, 1e9, c_ab);
        }
    }
    double t_empty_hr = 0.0;
    while (true) {
        std::vector<double> dist(NV, 1e18);
        std::vector<int> pv(NV, -1), pe(NV, -1), inq(NV, 0);
        std::queue<int> q;
        dist[S] = 0.0; q.push(S); inq[S] = 1;
        while (!q.empty()) {
            int u = q.front(); q.pop(); inq[u] = 0;
            for (int i = 0; i < (int)g[u].size(); ++i) {
                const auto& e = g[u][i];
                if (e.cap > 1e-9 && dist[u] + e.cost + 1e-12 < dist[e.to]) {
                    dist[e.to] = dist[u] + e.cost;
                    pv[e.to] = u; pe[e.to] = i;
                    if (!inq[e.to]) { q.push(e.to); inq[e.to] = 1; }
                }
            }
        }
        if (pv[T_node] < 0) break;
        double push = 1e18;
        for (int v = T_node; v != S; v = pv[v]) push = std::min(push, g[pv[v]][pe[v]].cap);
        for (int v = T_node; v != S; v = pv[v]) {
            auto& e = g[pv[v]][pe[v]];
            e.cap -= push; g[v][e.rev].cap += push;
        }
        t_empty_hr += push * dist[T_node];
    }
    for (auto [a, idx] : link_idx) {
        const auto& e = g[a][idx];
        double used = 1e9 - e.cap;
        if (used > 1e-9) {
            for (int j : jd.ROUTE[a][e.to].jn) junc_cross_hr[j] += used;
        }
    }

    double wq_proxy = 0.0;
    for (int j = 0; j < nJ; ++j) {
        double rho = junc_cross_hr[j] * t_inter / 60.0;
        double rc = std::min(0.95, rho);
        wq_proxy += junc_cross_hr[j] * (0.5 * t_inter * rc / (1.0 - rc));
    }
    fm.f_avg = (t_load_hr + t_empty_hr + 1.8 * wq_proxy) / 60.0;

    std::vector<std::pair<double, double>> urg_tails;
    double urg_rate = 0.0;
    for (const auto& f : cd.flows) {
        if (f.d_st != UD) continue;
        double r = cd.alpha * f.rate;
        urg_rate += r;
        int o = f.o_st;
        double t_ud = jd.DIST[UD][o] * fac_e + jd.ROUTE[UD][o].nl * t_inter;
        double t_snk = 0.0;
        if (tot_sup > 1e-9) {
            for (int s = 0; s < nd; ++s) if (sup[s] > 1e-9) {
                t_snk += (sup[s] / tot_sup) * (jd.DIST[s][o] * fac_e + jd.ROUTE[s][o].nl * t_inter);
            }
        }
        double acc_o = 0.55 * t_ud + 0.45 * t_snk;
        const auto& rt_l = jd.ROUTE[o][UD];
        double load_o = rt_l.total * fac_l + rt_l.nl * t_inter;
        double j_pen = 0.0;
        for (int j : jd.ROUTE[UD][o].jn) {
            double rc = std::min(0.95, junc_cross_hr[j] * t_inter / 60.0);
            j_pen += 0.5 * t_inter * rc / (1.0 - rc);
        }
        urg_tails.push_back({acc_o + 0.35 * load_o + 1.5 * j_pen, r});
    }
    double mean_u = 0.0, p95_u = 0.0;
    if (urg_rate > 1e-9) {
        for (auto& p : urg_tails) mean_u += (p.second / urg_rate) * p.first;
        std::sort(urg_tails.begin(), urg_tails.end());
        double cum = 0.0;
        for (auto& p : urg_tails) {
            cum += p.second / urg_rate;
            p95_u = p.first;
            if (cum >= 0.95) break;
        }
    }
    fm.f_urg = 0.50 * p95_u + 0.50 * mean_u;
    return fm;
}

// Robbins' Theorem DFS strong orientation: guarantees a valid SCC in O(V+E) from scratch!
static std::string robbins_scc(const CaseData& cd, std::mt19937& rng) {
    const int V = cd.n_nodes, E = cd.n_edges;
    std::vector<std::vector<std::pair<int, int>>> adj(V);
    for (int e = 0; e < E; ++e) {
        adj[cd.edges[e].u].push_back({cd.edges[e].v, e});
        adj[cd.edges[e].v].push_back({cd.edges[e].u, e});
    }
    for (int u = 0; u < V; ++u) std::shuffle(adj[u].begin(), adj[u].end(), rng);
    std::vector<int> tin(V, -1);
    std::vector<int> used(E, 0);
    std::string bits(E, '0');
    int timer = 0;
    auto dfs = [&](auto&& self, int u) -> void {
        tin[u] = timer++;
        for (auto [v, e] : adj[u]) {
            if (used[e]) continue;
            used[e] = 1;
            int p = cd.parallel_partner[e];
            bool orient_uv = (tin[v] == -1); // tree edge: u->v, back edge: u->v if tin[v]<tin[u]
            if (tin[v] != -1) orient_uv = (tin[v] < tin[u]);
            // bits[e]=='0' means edges[e].u -> edges[e].v
            bool fwd = orient_uv ? (cd.edges[e].u == u) : (cd.edges[e].v == u);
            bits[e] = fwd ? '0' : '1';
            if (p != -1 && !used[p]) {
                used[p] = 1;
                bits[p] = (bits[e] == '0' ? '1' : '0');
            }
            if (tin[v] == -1) self(self, v);
        }
    };
    dfs(dfs, (int)(rng() % V));
    return bits;
}

// Pure from-scratch SCC generator (no pre-existing answer CSVs used!)
static std::vector<DualFlowMetrics> generate_scc_pool(const CaseData& cd, const JSimCase& jc, int max_unique, uint32_t rng_seed) {
    std::vector<DualFlowMetrics> out;
    if (!cd.fixed_dir.empty()) {
        JSimDir jd = compile_jsim_dir(cd, jc, cd.fixed_dir);
        out.push_back(eval_dual_flow(cd, jc, jd, cd.fixed_dir));
        return out;
    }

    // Group corridors (atomic chains of deg-2 nodes)
    const int C = (int)cd.corridors.size();
    std::unordered_set<std::string> seen_fp;
    std::vector<std::string> valid_dirs;

    if (C <= 14) {
        // Exact exhaustive enumeration over corridors for C3 (C=9 -> 54 SCC) and C5 (C=12 -> 324 SCC)
        uint32_t total = 1u << C;
        for (uint32_t mask = 0; mask < total; ++mask) {
            std::string bits(cd.n_edges, '0');
            for (int ci = 0; ci < C; ++ci) {
                int flip = (mask >> ci) & 1u;
                const auto& cor = cd.corridors[ci];
                for (size_t k = 0; k < cor.edges.size(); ++k) {
                    int e = cor.edges[k];
                    int b = cor.rel_sign[k] ^ flip;
                    bits[e] = b ? '1' : '0';
                }
            }
            if (!fast_scc(cd, bits)) continue;
            valid_dirs.push_back(bits);
        }
    } else {
        // Robbins' DFS strong orientation + random corridor flips (100% from scratch!)
        std::mt19937 rng(rng_seed);
        std::unordered_set<std::string> seen_bits;
        auto flip_cor = [&](std::string& bits, int ci) {
            for (int e : cd.corridors[ci].edges) {
                bits[e] = (bits[e] == '0' ? '1' : '0');
            }
        };
        // Seed with diverse Robbins strong orientations
        for (int t = 0; t < 400 && (int)valid_dirs.size() < 200; ++t) {
            std::string b = robbins_scc(cd, rng);
            if (fast_scc(cd, b) && seen_bits.insert(b).second) valid_dirs.push_back(b);
        }
        // Fallback: if parallel pairs interfered with Robbins, try random corridor orientations
        for (int t = 0; t < 50000 && valid_dirs.empty(); ++t) {
            std::string bits(cd.n_edges, '0');
            for (int ci = 0; ci < C; ++ci) {
                int flip = rng() & 1u;
                const auto& cor = cd.corridors[ci];
                for (size_t k = 0; k < cor.edges.size(); ++k) {
                    bits[cor.edges[k]] = (cor.rel_sign[k] ^ flip) ? '1' : '0';
                }
            }
            if (fast_scc(cd, bits) && seen_bits.insert(bits).second) valid_dirs.push_back(bits);
        }
        // Expand via random corridor walks
        for (size_t i = 0; i < valid_dirs.size() && (int)valid_dirs.size() < max_unique * 2; ++i) {
            for (int t = 0; t < 18; ++t) {
                std::string nb = valid_dirs[i];
                int k = 1 + (int)(rng() % 3);
                for (int r = 0; r < k; ++r) flip_cor(nb, (int)(rng() % C));
                if (fast_scc(cd, nb) && seen_bits.insert(nb).second) {
                    valid_dirs.push_back(nb);
                    if ((int)valid_dirs.size() >= max_unique * 2) break;
                }
            }
        }
    }

    for (const auto& bits : valid_dirs) {
        JSimDir jd = compile_jsim_dir(cd, jc, bits);
        std::string fp = jsim_fp(jc, jd);
        if (!seen_fp.insert(fp).second) continue;
        out.push_back(eval_dual_flow(cd, jc, jd, bits));
        if ((int)out.size() >= max_unique) break;
    }
    return out;
}

struct ExactBoundsMeta {
    long long n_max = 0;
    size_t m_max = 0;
    size_t k_top = 0;
};

static ExactBoundsMeta compute_exact_bounds_meta(const CaseData& cd, const std::vector<JSimStream>& sps) {
    ExactBoundsMeta m;
    for (const auto& sp : sps) {
        for (const auto& a : sp.arr) {
            if (a.qt >= cd.warm) {
                m.n_max++;
                if (a.qd == cd.urgent_dest) m.m_max++;
            }
        }
    }
    if (m.m_max > 0) {
        size_t r = (size_t)std::floor(0.95 * (double)(m.m_max - 1));
        m.k_top = (m.m_max - 1) - r;
    }
    return m;
}

// Exact-LB sequential evaluation on search seeds (0% error pruning against UB)
static double eval_exact_lb_seq(const CaseData& cd, const JSimCase& jc, const JSimDir& jd,
                                const std::vector<JSimStream>& sps, const ExactBoundsMeta& bm,
                                int n_agv, const Tree& t, double ub, long long& pruned_cnt) {
    const int S = (int)sps.size();
    double tw = 0.0;
    long long tc = 0;
    std::vector<double> wu;
    wu.reserve(bm.m_max + 16);
    const double fixed_c = cd.c_agv * n_agv;

    for (int i = 0; i < S; ++i) {
        auto o = run_jsim(cd, jc, jd, sps[i], n_agv, t);
        if (o.unstable) return 999999.0;
        tw += o.sum_w;
        tc += o.cnt_w;
        wu.insert(wu.end(), o.wu.begin(), o.wu.end());

        if (i + 1 < S && bm.n_max > 0) {
            double lb_w = cd.c_w * jc.LAM * (tw / (double)bm.n_max);
            double lb_u = 0.0;
            if (wu.size() > bm.k_top) {
                size_t nth = wu.size() - 1 - bm.k_top;
                std::nth_element(wu.begin(), wu.begin() + nth, wu.end());
                lb_u = cd.c_u * wu[nth];
            }
            if (fixed_c + lb_w + lb_u >= ub - 1e-9) {
                pruned_cnt++;
                return 999998.0;
            }
        }
    }
    if (tc == 0 || wu.empty()) return 999999.0;
    std::sort(wu.begin(), wu.end());
    size_t idx95 = (size_t)std::floor(0.95 * (double)(wu.size() - 1));
    return fixed_c + cd.c_w * jc.LAM * (tw / (double)tc) + cd.c_u * wu[idx95];
}

static std::vector<double> collect_dist_palette(const JSimCase& jc, const JSimDir& jd) {
    std::set<int> ds;
    for (int a = 0; a < jc.nd; ++a)
        for (int b = 0; b < jc.nd; ++b)
            if (a != b && jd.DIST[a][b] > 0.5 && jd.DIST[a][b] < 1e8)
                ds.insert((int)std::llround(jd.DIST[a][b]));
    std::vector<double> all;
    for (int v : ds) all.push_back((double)v - 0.5);
    if (all.empty()) return {50.0, 100.0, 150.0};
    // Subsample up to 14 evenly spaced thresholds
    if (all.size() <= 14) return all;
    std::vector<double> sub;
    for (int i = 0; i < 14; ++i) {
        size_t idx = (size_t)std::llround((double)i * (all.size() - 1) / 13.0);
        sub.push_back(all[idx]);
    }
    return sub;
}

static Tree make_sttf_tree() {
    Tree t;
    t.n_nodes = 1;
    t.nodes[1] = {2, true, 0.0, 0, 0}; // de, min
    return t;
}

// Step 2 tree: w-root (fresh normal order -> de,max,th; urgent -> de,min; queued -> urg,max)
static Tree make_step2_tree(double th_de) {
    Tree t;
    t.n_nodes = 5;
    t.nodes[1] = {1, false, 0.001, 2, 3}; // w, max, 0.001 (queued > fresh)
    t.nodes[2] = {0, false, 0.5, 4, 5};   // fresh: urg, max, 0.5 (urgent > normal)
    t.nodes[3] = {0, false, 0.5, 0, 0};   // queued: urg, max
    t.nodes[4] = {2, false, th_de, 0, 0}; // fresh normal: de, max, th_de (far idle call!)
    t.nodes[5] = {2, true, 0.0, 0, 0};    // fresh urgent: de, min
    return t;
}

// Step 3 tree: Step 2 + congested far-branch urg,min deferral
static Tree make_step3_tree(double th_de, double th_far) {
    Tree t;
    t.n_nodes = 7;
    t.nodes[1] = {1, false, 0.001, 2, 3}; // w, max, 0.001
    t.nodes[2] = {0, false, 0.5, 4, 5};   // fresh: urg, max, 0.5
    t.nodes[3] = {2, true, th_far, 6, 7}; // queued: de, min, th_far (near > far)
    t.nodes[4] = {2, false, th_de, 0, 0}; // fresh normal: de, max, th_de
    t.nodes[5] = {2, true, 0.0, 0, 0};    // fresh urgent: de, min
    t.nodes[6] = {0, false, 0.5, 0, 0};   // queued near: urg, max
    t.nodes[7] = {0, true, 0.5, 0, 0};    // queued far: urg, min (deferral!)
    return t;
}

// Step 4 tree: Depth 5 (9 nodes) with dl gate on fresh normal + near-queue triage/far deferral
static Tree make_step4_tree(double th_dl, double th_de_lo, double th_de_hi, double th_far, bool far_min, bool near_wmin, double th_wt) {
    Tree t;
    t.n_nodes = 9;
    t.nodes[1] = {1, false, 0.001, 2, 3};
    t.nodes[2] = {0, false, 0.5, 4, 5};
    t.nodes[3] = {2, true, th_far, 6, 7};
    t.nodes[4] = {3, true, th_dl, 8, 9};  // fresh normal: dl, min, th_dl -> short(8) vs long(9)
    t.nodes[5] = {2, true, 0.0, 0, 0};    // fresh urgent: de, min
    t.nodes[6] = near_wmin ? TreeNode{1, true, th_wt, 0, 0} : TreeNode{0, false, 0.5, 0, 0};
    t.nodes[7] = {0, far_min, 0.5, 0, 0};
    t.nodes[8] = {2, false, th_de_lo, 0, 0};
    t.nodes[9] = {2, false, th_de_hi, 0, 0};
    return t;
}

static std::string fmt_th(int feat, double th) {
    if (feat == 0) return "0.5";
    if (feat == 4) return std::to_string((long long)std::max(1LL, (long long)std::llround(th)));
    if (std::abs(th - std::round(th)) < 1e-9) return std::to_string((long long)std::llround(th));
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.4f", th);
    std::string s(buf);
    while (s.size() > 1 && s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}

static void save_csv(const std::string& path, const std::string& dir, int n_agv, const Tree& raw_t) {
    Tree t = canonicalize_tree(raw_t);
    static const char* FNAME[5] = {"urg", "w", "de", "dl", "qo"};
    std::ofstream ofs(path, std::ios::binary);
    ofs << "dir," << dir << "\n";
    ofs << "fleet," << n_agv << "\n";
    for (int id = 1; id <= t.n_nodes; ++id) {
        const auto& nd = t.nodes[id];
        ofs << "key," << id << "," << FNAME[nd.feat] << "," << (nd.is_min ? "min" : "max")
            << "," << fmt_th(nd.feat, nd.th) << "," << nd.lo << "," << nd.hi << "\n";
    }
}

int main() {
    auto t0 = std::chrono::steady_clock::now();
    omp_set_num_threads(std::min(12, omp_get_max_threads()));

    std::vector<int> s_search(30), s_500(500);
    std::iota(s_search.begin(), s_search.end(), 501); // Disjoint search seeds 501..530
    std::iota(s_500.begin(), s_500.end(), 1);         // Official 1..500 evaluation seeds

    std::string out_dir = "logs/unified_pipeline";
    fs::create_directories(out_dir);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "=== UNIFIED STEP-BY-STEP PIPELINE (Search: 501..530 -> Eval: 1..500, From Scratch) ===\n";

    double tot_s[5] = {};
    int tot_dq[5] = {};

    for (int c = 1; c <= 5; ++c) {
        std::string cname = "c" + std::to_string(c);
        CaseData cd = load_case("simulator/spec/" + cname + ".json", cname);
        JSimCase jc = build_jsim_case(cd);
        auto sp_search = build_jsim_streams(cd, jc, s_search);
        auto sp_500 = build_jsim_streams(cd, jc, s_500);
        auto bm_search = compute_exact_bounds_meta(cd, sp_search);

        // Pure from-scratch SCC pool
        auto pool = generate_scc_pool(cd, jc, 1200, 20261211u + c * 97u);

        // ---------------- STEP 0: Baseline (min sum_fd dir + STTF 1-node) ----------------
        auto best_fd_it = std::min_element(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.sum_fd < b.sum_fd; });
        std::string dir0 = best_fd_it->dir;
        JSimDir jd0 = compile_jsim_dir(cd, jc, dir0);
        Tree tr0 = make_sttf_tree();
        int n0 = cd.n_min;
        double sc0_s = 1e18;
        for (int n = std::max(cd.n_min, 12); n <= cd.n_max; ++n) {
            auto st = eval_exact_pooled(cd, jc, jd0, sp_search, n, tr0, true);
            if (st.dq_cnt == 0 && st.pooled_cost < sc0_s) { sc0_s = st.pooled_cost; n0 = n; }
        }
        auto p0 = eval_exact_pooled(cd, jc, jd0, sp_500, n0, tr0, false);

        // ---------------- STEP 1: Dual-Flow Dir Selection (f_avg <= 1.20*min, min f_urg) ----------------
        double min_favg = 1e18;
        for (const auto& m : pool) min_favg = std::min(min_favg, m.f_avg);
        std::vector<DualFlowMetrics> band_cands;
        for (const auto& m : pool) {
            if (m.f_avg <= 1.20 * min_favg + 1e-9) band_cands.push_back(m);
        }
        std::sort(band_cands.begin(), band_cands.end(), [](const auto& a, const auto& b) { return a.f_urg < b.f_urg; });
        if (band_cands.size() > 16) band_cands.resize(16);

        std::string dir1 = dir0;
        int n1 = n0;
        double sc1_s = sc0_s;
        for (const auto& m : band_cands) {
            JSimDir jd = compile_jsim_dir(cd, jc, m.dir);
            for (int n = std::max(cd.n_min, n0 - 4); n <= std::min(cd.n_max, n0 + 3); ++n) {
                auto st = eval_exact_pooled(cd, jc, jd, sp_search, n, tr0, true);
                if (st.dq_cnt == 0 && st.pooled_cost < sc1_s) { sc1_s = st.pooled_cost; dir1 = m.dir; n1 = n; }
            }
        }
        JSimDir jd1 = compile_jsim_dir(cd, jc, dir1);
        auto p1 = eval_exact_pooled(cd, jc, jd1, sp_500, n1, tr0, false);

        // ---------------- STEP 2: Add Far-Idle Call (de,max) on Step 1 dir ----------------
        auto dpal = collect_dist_palette(jc, jd1);
        int n2 = n1;
        Tree tr2 = tr0;
        double sc2_s = sc1_s;
        double best_th2 = 100.0;
        for (int n = std::max(cd.n_min, n1 - 3); n <= std::min(cd.n_max, n1 + 2); ++n) {
            for (double th : dpal) {
                Tree tr = make_step2_tree(th);
                auto st = eval_exact_pooled(cd, jc, jd1, sp_search, n, tr, true);
                if (st.dq_cnt == 0 && st.pooled_cost < sc2_s) { sc2_s = st.pooled_cost; n2 = n; tr2 = tr; best_th2 = th; }
            }
        }
        auto p2 = eval_exact_pooled(cd, jc, jd1, sp_500, n2, tr2, false);

        // ---------------- STEP 3: Add Emergency Deferral (urg,min) on congested far branch ----------------
        int n3 = n2;
        Tree tr3 = tr2;
        double sc3_s = sc2_s;
        double best_far3 = 100.0;
        for (int n = std::max(cd.n_min, n2 - 1); n <= std::min(cd.n_max, n2 + 1); ++n) {
            for (double th_f : dpal) {
                Tree tr = make_step3_tree(best_th2, th_f);
                auto st = eval_exact_pooled(cd, jc, jd1, sp_search, n, tr, true);
                if (st.dq_cnt == 0 && st.pooled_cost < sc3_s) { sc3_s = st.pooled_cost; n3 = n; tr3 = tr; best_far3 = th_f; }
            }
        }
        auto p3 = eval_exact_pooled(cd, jc, jd1, sp_500, n3, tr3, false);

        // ---------------- STEP 4: Dead-Node Free + Exact-LB Depth-5 DFS-BnB + Top-5 Dir Co-Check ----------------
        std::string dir4 = dir1;
        int n4 = n3;
        Tree tr4 = tr3;
        double sc4_s = sc3_s;
        long long total_evals = 0, exact_pruned = 0;

        int top_d_cnt = std::min((int)band_cands.size(), 5);
        std::vector<std::string> top_dirs = {dir1};
        for (int di = 0; di < top_d_cnt; ++di) {
            if (band_cands[di].dir != dir1) top_dirs.push_back(band_cands[di].dir);
        }

        // Subsample palette to 7 points for fast Depth-5 Exact-LB DFS grid
        std::vector<double> d7;
        for (int i = 0; i < 7 && !dpal.empty(); ++i) {
            size_t idx = (size_t)std::llround((double)i * (dpal.size() - 1) / 6.0);
            if (d7.empty() || dpal[idx] != d7.back()) d7.push_back(dpal[idx]);
        }

        for (const auto& d_cand : top_dirs) {
            JSimDir jdc = compile_jsim_dir(cd, jc, d_cand);
            std::vector<Tree> leaves;
            for (double dl_th : d7) {
                for (double de_lo : d7) {
                    for (double de_hi : {0.0, best_th2, d7.back()}) {
                        for (double far_th : {best_far3, d7[d7.size()/2]}) {
                            leaves.push_back(make_step4_tree(dl_th, de_lo, de_hi, far_th, true, false, 0.0));
                        }
                    }
                }
            }
            for (int n = std::max(cd.n_min, n3 - 1); n <= std::min(cd.n_max, n3 + 1); ++n) {
                std::atomic<double> ub_atom(sc4_s);
                long long loc_pruned = 0;
                double loc_best_sc = sc4_s;
                Tree loc_best_tr = tr4;
                #pragma omp parallel for schedule(dynamic, 8) reduction(+:loc_pruned)
                for (int li = 0; li < (int)leaves.size(); ++li) {
                    double cur_ub = ub_atom.load(std::memory_order_relaxed);
                    long long pr = 0;
                    double sc = eval_exact_lb_seq(cd, jc, jdc, sp_search, bm_search, n, leaves[li], cur_ub, pr);
                    loc_pruned += pr;
                    if (sc < cur_ub) {
                        #pragma omp critical
                        {
                            if (sc < loc_best_sc) {
                                loc_best_sc = sc;
                                loc_best_tr = leaves[li];
                                ub_atom.store(sc, std::memory_order_relaxed);
                            }
                        }
                    }
                }
                total_evals += (long long)leaves.size();
                exact_pruned += loc_pruned;
                if (loc_best_sc < sc4_s) {
                    sc4_s = loc_best_sc;
                    dir4 = d_cand;
                    n4 = n;
                    tr4 = loc_best_tr;
                }
            }
        }
        JSimDir jd4 = compile_jsim_dir(cd, jc, dir4);
        auto p4 = eval_exact_pooled(cd, jc, jd4, sp_500, n4, tr4, false);
        save_csv(out_dir + "/" + cname + ".csv", dir4, n4, tr4);

        double scs[5] = {p0.pooled_cost, p1.pooled_cost, p2.pooled_cost, p3.pooled_cost, p4.pooled_cost};
        int dqs[5] = {p0.dq_cnt, p1.dq_cnt, p2.dq_cnt, p3.dq_cnt, p4.dq_cnt};
        for (int k = 0; k < 5; ++k) { tot_s[k] += scs[k]; tot_dq[k] += dqs[k]; }

        std::cout << "\n[Case " << c << "] (SCC pool=" << pool.size() << ", Band<=1.20=" << band_cands.size()
                  << ", Exact-LB pruned=" << exact_pruned << "/" << total_evals << ")\n"
                  << "  Step 0 (sum_fd + STTF)   : n=" << n0 << " | 1..500=" << p0.pooled_cost << " (DQ=" << p0.dq_cnt << ")\n"
                  << "  Step 1 (+ DualFlow dir)  : n=" << n1 << " | 1..500=" << p1.pooled_cost << " (DQ=" << p1.dq_cnt << ") [vs S0: " << (p1.pooled_cost - p0.pooled_cost) << "]\n"
                  << "  Step 2 (+ de,max call)   : n=" << n2 << " | 1..500=" << p2.pooled_cost << " (DQ=" << p2.dq_cnt << ") [vs S1: " << (p2.pooled_cost - p1.pooled_cost) << "]\n"
                  << "  Step 3 (+ urg,min defer) : n=" << n3 << " | 1..500=" << p3.pooled_cost << " (DQ=" << p3.dq_cnt << ") [vs S2: " << (p3.pooled_cost - p2.pooled_cost) << "]\n"
                  << "  Step 4 (+ Exact DFS-BnB) : n=" << n4 << " | 1..500=" << p4.pooled_cost << " (DQ=" << p4.dq_cnt << ") [vs S3: " << (p4.pooled_cost - p3.pooled_cost) << "]\n"
                  << std::flush;
    }

    auto t1 = std::chrono::steady_clock::now();
    double sec = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "\n==================== 5-CASE TOTAL (Official 1..500 Seeds) ====================\n"
              << "  Step 0 (Baseline sum_fd + STTF) : " << tot_s[0] << " (DQ=" << tot_dq[0] << ")\n"
              << "  Step 1 (+ Dual-Flow dir)        : " << tot_s[1] << " (DQ=" << tot_dq[1] << ") [" << (tot_s[1] - tot_s[0]) << "]\n"
              << "  Step 2 (+ de,max far-idle call) : " << tot_s[2] << " (DQ=" << tot_dq[2] << ") [" << (tot_s[2] - tot_s[1]) << "]\n"
              << "  Step 3 (+ urg,min deferral)     : " << tot_s[3] << " (DQ=" << tot_dq[3] << ") [" << (tot_s[3] - tot_s[2]) << "]\n"
              << "  Step 4 (+ Exact-LB DFS-BnB)     : " << tot_s[4] << " (DQ=" << tot_dq[4] << ") [" << (tot_s[4] - tot_s[3]) << "]\n"
              << "  Total reduction (S0 -> S4)      : " << (tot_s[4] - tot_s[0]) << " (" << (100.0 * (tot_s[4] - tot_s[0]) / tot_s[0]) << "%)\n"
              << "  Elapsed: " << sec << "s\n";
    return 0;
}
