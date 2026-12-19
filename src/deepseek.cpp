   #include <bits/stdc++.h>
   using namespace std;

   constexpr int    T_SLOT  = 144;      // 72h を 30 分スロット に離散化
   constexpr int    B_UNIT  = 30;       // 3000 円を 100 円単位 に離散化
   constexpr int    MAX_X   = 12;       // 1 人あたり交流回数の 上限
   constexpr double NEG_INF = -1e18;
   constexpr double EPS     = 1e-9;
   constexpr double HAZARD  = 0.08;     // 1 回の交流で相手を失 う確率
   constexpr double GROWTH  = 0.07;     // 1 回の交流で縮まる「 未達ギャップ」の割合

   enum Status { OK = 0, HAS_PARTNER, REFUSED, NO_SIGNAL };

   struct Person {
       string name;
       int    w;      // 時間コスト [スロット]
       int    c;      // 金額コスト [100 円]
       int    m;      // 相互性ゲート
       int    cm;     // コミュニティ ID
       double pmax;   // 承諾確率の上限
       double lambda; // 関係構築の速度
       Status st;
   };

   double consentProb(const Person& p, int x) {
       if (p.st != OK || p.pmax <= 0.0) return 0.0;
       if (x < p.m)                     return 0.0;
       double v = p.pmax * (1.0 - exp(-p.lambda * double(x - p.m + 1)));
       return clamp(v, 0.0, 1.0 - EPS);
   }

   inline double askThresholdClosed(double h, double g, double pmax) {
       const double den = 1.0 - (1.0 - h) * (1.0 - g);
       return min(1.0, (1.0 - h) * g * pmax / den);
   }

   inline double consentProbEff(const Person& p, int x) {
       const double f = consentProb(p, x);
       return (f >= askThresholdClosed(HAZARD, GROWTH, p.pmax)) ? f : 0.0;
   }

   inline int maxRounds(const Person& p, int t, int b) {
       if (p.w <= 0) return 0;
       int x = min(MAX_X, t / p.w);
       if (p.c > 0) x = min(x, b / p.c);
       return max(x, 0);
   }

   struct Plan {
       double success = 0.0;
       vector<int> order, x;
       int usedT = 0, usedB = 0;
       bool feasible = false;
   };

   /* ---- 逐次・部分集合 DP ---- */
   Plan solveExact(const vector<Person>& P) {
       const int n = (int)P.size();
       if (n == 0) return Plan{};
       const int M = 1 << n, T = T_SLOT, B = B_UNIT;

       auto id = [&](int mask, int t, int b) -> size_t {
           return ((size_t)mask * (T + 1) + t) * (B + 1) + b;
       };
       const size_t SZ = (size_t)M * (T + 1) * (B + 1);
       vector<double> dp(SZ, NEG_INF);
       vector<signed char> chI(SZ, -1), chX(SZ, 0);
       dp[id(0, 0, 0)] = 0.0;

       for (int mask = 0; mask < M; ++mask)
           for (int t = 0; t <= T; ++t)
               for (int b = 0; b <= B; ++b) {
                   const size_t cur = id(mask, t, b);
                   if (dp[cur] <= NEG_INF / 2) continue;
                   for (int i = 0; i < n; ++i) {
                       if (mask >> i & 1) continue;
                       const int xmax = maxRounds(P[i], T - t, B - b);
                       for (int x = 1; x <= xmax; ++x) {
                           const double f = consentProbEff(P[i], x);
                           if (f <= 0.0) continue;
                           const double nv = dp[cur] - log1p(-f);   // 積 -> 和
                           const int nm = mask | (1 << i);
                           const int nt = t + P[i].w * x, nb = b + P[i].c * x;
                           const size_t to = id(nm, nt, nb);
                           if (nv > dp[to] + 1e-15) {
                               dp[to] = nv;
                               chI[to] = (signed char)i;
                               chX[to] = (signed char)x;
                           }
                       }
                   }
               }

       double best = NEG_INF; int bm = -1, bt = 0, bb = 0;
       for (int mask = 1; mask < M; ++mask)   // mask = 0 は「 誰にも告らない」= 空計画
           for (int t = 0; t <= T; ++t)
               for (int b = 0; b <= B; ++b) {
                   const size_t s = id(mask, t, b);
                   if (dp[s] > best) { best = dp[s]; bm = mask; bt = t; bb = b; }
               }

       Plan R;
       if (bm <= 0) return R;
       R.feasible = true;
       R.success  = 1.0 - exp(-best);
       R.usedT = bt; R.usedB = bb;
       R.x.assign(n, 0);

       int mask = bm, t = bt, b = bb;
       vector<pair<int,int>> rev;
       while (mask != 0) {
           const size_t s = id(mask, t, b);
           const int i = chI[s], x = chX[s];
           if (i < 0) break;
           rev.push_back({i, x});
           mask ^= (1 << i);
           t -= P[i].w * x;
           b -= P[i].c * x;
       }
       reverse(rev.begin(), rev.end());
       for (auto [i, x] : rev) { R.order.push_back(i); R.x[i] = x; }
       return R;
   }

   /* ---- 貪欲法（比較用） ---- */
   Plan solveGreedy(const vector<Person>& P) {
       const int n = (int)P.size();
       Plan r; r.x.assign(n, 0);
       if (n == 0) return r;
       int t = T_SLOT, b = B_UNIT;
       for (int i = 0; i < n; ++i)                 // 非凹部分 （ゲート）を先に処理
           while (r.x[i] < P[i].m && t >= P[i].w && b >= P[i].c) {
               ++r.x[i]; t -= P[i].w; b -= P[i].c;
           }
       while (true) {                              // 増分効率 の最大を貪欲に
           int bi = -1; double bv = 0.0;
           for (int i = 0; i < n; ++i) {
               if (r.x[i] >= MAX_X || t < P[i].w || b < P[i].c) continue;
               const double gain = consentProbEff(P[i], r.x[i] + 1) - consentProbEff(P[i], r.x[i]);
               const double cost = double(P[i].w) / T_SLOT + double(P[i].c) / B_UNIT;
               const double v = gain / max(cost, 1e-9);
               if (v > bv) { bv = v; bi = i; }
           }
           if (bi < 0) break;
           ++r.x[bi]; t -= P[bi].w; b -= P[bi].c;
       }
       double fail = 1.0;
       for (int i = 0; i < n; ++i) { double f = consentProbEff(P[i], r.x[i]); if (f > 0) fail *= (1 - f); }
       r.success = 1.0 - fail;
       r.feasible = r.success > 0.0;
       for (int i = 0; i < n; ++i) if (r.x[i] > 0) r.order.push_back(i);
       r.usedT = T_SLOT - t; r.usedB = B_UNIT - b;
       return r;
   }

   /* ---- 最適停止（後退帰納による検証） ---- */
   vector<double> askThresholdDP(double h, double g, double pmax, int K, int PG = 2001) {
       vector<double> cur(PG), nxt(PG), thr(K + 1, 0.0);
       for (int i = 0; i < PG; ++i) cur[i] = double(i) / (PG - 1);
       auto idx = [&](double p) { return (int)llround(clamp(p, 0.0, 1.0) * (PG - 1)); };
       for (int k = 1; k <= K; ++k) {
           nxt = cur; double first = -1.0;
           for (int i = 0; i < PG; ++i) {
               const double p  = double(i) / (PG - 1);
               const double pn = min(pmax, p + g * (pmax - p));
               const double wait = (1.0 - h) * cur[idx(pn)];
               nxt[i] = max(p, wait);
               if (first < 0.0 && p >= wait) first = p;
           }
           cur = nxt;
           thr[k] = (first < 0.0) ? 1.0 : first;
       }
       return thr;
   }

   /* ---- モンテカルロ ---- */
   struct MC { double plan = 0, gateNow = 0, allIn = 0; };

   MC simulate(const vector<Person>& P, const Plan& plan, int R = 200000) {
       MC mc;
       const int n = (int)P.size();
       mt19937_64 rng(20251222);
       uniform_real_distribution<double> U(0.0, 1.0);

       vector<int> gateNowX(n, 0), allInX(n, 0);
       for (int i = 0; i < n; ++i) gateNowX[i] = P[i].m;
       int bi = -1; double bv = -1.0;
       for (int i = 0; i < n; ++i) {
           const double f = consentProb(P[i], maxRounds(P[i], T_SLOT, B_UNIT));
           if (f > bv) { bv = f; bi = i; }
       }
       if (bi >= 0) allInX[bi] = maxRounds(P[bi], T_SLOT, B_UNIT);

       auto run = [&](const vector<int>& x) {
           for (int i : plan.order) if (U(rng) < consentProb(P[i], x[i])) return true;
           return false;
       };
       for (int r = 0; r < R; ++r) {
           mc.plan    += run(plan.x);
           mc.gateNow += run(gateNowX);
           mc.allIn   += run(allInX);
       }
       mc.plan /= R; mc.gateNow /= R; mc.allIn /= R;
       return mc;
   }

   /* ---- 解の存在判定 ---- */
   struct Diagnosis { bool exists = false; vector<string> reasons; double upperBound = 0.0; };

   Diagnosis diagnose(const vector<Person>& all) {
       Diagnosis d;
       for (const auto& p : all) {
           if (p.st == HAS_PARTNER) d.reasons.push_back(p.name + " : 既に交際相手がいる (尊重制約により除外)");
           else if (p.st == REFUSED) d.reasons.push_back(p.name + " : 拒否の意思表示済み (吸収状態・再告白禁止)");
           else if (p.st == NO_SIGNAL) d.reasons.push_back(p.name + " : 相互性シグナルなし (曖昧さは No)");
           else if (p.pmax <= 0.0) d.reasons.push_back(p.name + " : 恋愛感情の証拠なし (pmax = 0)");
           else {
               const int xcap = maxRounds(p, T_SLOT, B_UNIT);
               const bool reach = [&] {
                   for (int x = p.m; x <= xcap; ++x) if (consentProbEff(p, x) > 0.0) return true;
                   return false;
               }();
               if (!reach) d.reasons.push_back(p.name + " : 72h / 3000 円では閾値 p* に到達不能 (上限 " +
 to_string(xcap) + " 回)");
               else        d.exists = true;
           }
       }
       double fail = 1.0;
       for (const auto& p : all)
           if (p.st == OK) fail *= (1.0 - consentProbEff(p, maxRounds(p, T_SLOT, B_UNIT)));
       d.upperBound = 1.0 - fail;      // 資源競合を無視した上 界
       return d;
   }

   /* ---- 表示ユーティリティ ---- */
   static int dispWidth(const string& s) {
       int w = 0;
       for (unsigned char ch : s) {
           if ((ch & 0xC0) == 0x80) continue;
           w += (ch & 0xE0) == 0xC0 ? 2 : (ch & 0xF0) == 0xE0 ? 2 : 1;
       }
       return w;
   }
   static string padTo(const string& s, int W) { return s + string(max(0, W - dispWidth(s)), ' '); }
   static string clockStr(int slot) {
       const int totalMin = slot * 30;
       const int day = 22 + totalMin / (24 * 60);
       const int mm  = totalMin % (24 * 60);
       char buf[32];
       snprintf(buf, sizeof buf, "12/%02d %02d:%02d", day, mm / 60, mm % 60);
       return buf;
   }

   int main() {
       vector<Person> people = {
           //  name                w  c  m  cm  pmax  lambda status
           {"A(同じクラス)",         2, 1, 3,  1, 0.72, 0.45, OK},
           {"B(部活の先輩)",         5, 1, 4,  2, 0.55, 0.30, OK},
           {"C(席が隣)",             2, 0, 2,  1, 0.48, 0.55, OK},
           {"D(中学の同級生)",       8, 4, 2,  3, 0.60, 0.40, OK},
           {"E(既に彼氏あり)",       2, 1, 2,  1, 0.90, 0.60, HAS_PARTNER},
           {"F(先週断られた)",       2, 1, 2,  4, 0.85, 0.60, REFUSED},
           {"G(好意の噂あり)",       2, 1, 2,  5, 0.66, 0.50, NO_SIGNAL},
       };

       cout << fixed;
       cout << "=== 入力 ===\n"
            << padTo("name", 26) << setw(4) << "w" << setw(4) << "c" << setw(4) << "m"
            << setw(7) << "pmax" << setw(8) << "lambda" << " status\n";
       const char* sn[] = {"OK", "HAS_PARTNER", "REFUSED", "NO_SIGNAL"};
       for (auto& p : people)
           cout << padTo(p.name, 26) << setw(4) << p.w << setw(4) << p.c << setw(4) << p.m
                << setw(7) << setprecision(2) << p.pmax << setw(8) << p.lambda << " " << sn[p.st] << "\n";

       Diagnosis d = diagnose(people);
       cout << "\n=== Phase 0 : ハードフィルタ ===\n";
       for (auto& r : d.reasons) cout << "  [除外] " << r << "\n";
       vector<Person> cand;
       for (auto& p : people)
           if (p.st == OK && consentProbEff(p, maxRounds(p, T_SLOT, B_UNIT)) > 0.0) cand.push_back(p);
       cout << "  候補数 = " << cand.size() << " , 上界 = " << setprecision(4) << d.upperBound << "\n";

       if (!d.exists) {
           cout << "\n*** NO_SOLUTION : この入力に解は存在しな い ***\n"
                   "    (これは実装の失敗ではなく、正しい出力で ある)\n";
           return 0;
       }

       Plan best = solveExact(cand);
       cout << "\n=== Phase 1 : 逐次部分集合 DP (厳密解) ===\n"
            << "  成功確率 = " << best.success
            << " , 時間 = " << best.usedT * 0.5 << "h / 72h"
            << " , 予算 = " << best.usedB * 100 << " 円 / 3000 円\n";
       int t = 0, b = 0;
       for (int i : best.order) {
           cout << "  " << clockStr(t) << " から " << setw(2) << best.x[i] << " 回 ("
                << setw(5) << cand[i].w * best.x[i] * 0.5 << "h, "
                << setw(4) << cand[i].c * best.x[i] * 100 << " 円) -> " << padTo(cand[i].name, 26)
                << " 告白時 p = " << setprecision(3) << consentProb(cand[i], best.x[i]) << "\n";
           t += cand[i].w * best.x[i]; b += cand[i].c * best.x[i];
       }
       cout << setprecision(4) << "  合計 t = " << t * 0.5 << "h , 予算 = " << b * 100
            << " 円 , 余り " << (T_SLOT - t) * 0.5 << "h / " << (B_UNIT - b) * 100 << " 円\n";

       Plan g = solveGreedy(cand);
       cout << "\n=== Phase 2 : 貪欲法 (比較) ===\n"
            << "  成功確率 = " << g.success << " (最適との差 = " << (best.success - g.success) << ")\n";

       cout << "\n=== Phase 3 : 最適停止 (いつ告げるか) ===\n"
            << "  h = " << HAZARD << " , g = " << GROWTH << "\n"
            << "  閉形式 p* = (1-h) g pmax / (1-(1-h)(1-g))\n";
       for (int i : best.order) {
           auto thr = askThresholdDP(HAZARD, GROWTH, cand[i].pmax, min(MAX_X, best.x[i] + 2));
           cout << "   " << padTo(cand[i].name, 26) << " p* = " << setprecision(3)
                << askThresholdClosed(HAZARD, GROWTH, cand[i].pmax) << "  |  thr[1..] =";
           for (int k = 1; k <= min(4, (int)thr.size() - 1); ++k) cout << " " << thr[k];
           cout << " ...\n";
       }
       cout << "   (k >= 1 で thr[k] = p* に一致 = 定常閾値。k = 0 のみ thr = 0)\n";

       MC mc = simulate(cand, best);
       cout << "\n=== Phase 4 : モンテカルロ (R = 200000) ===\n" << setprecision(2)
            << "  NOEL-72 の計画          : " << mc.plan * 100 << " %\n"
            << "  ゲート到達直後に即告白  : " << mc.gateNow * 100 << " %\n"
            << "  資源を 1 人に全集中     : " << mc.allIn * 100 << " %\n";

       cout << "\n=== 出力 ===\n" << setprecision(4)
            << "FEASIBLE  P(相互同意) = " << best.success << " (上界 " << d.upperBound << ")\n";
       return 0;
   }