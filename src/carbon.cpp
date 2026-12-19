    #include <algorithm>
    #include <cassert>
    #include <cmath>
    #include <cstdint>
    #include <iomanip>
    #include <iostream>
    #include <sstream>
    #include <string>
    #include <vector>

    //
//    ========================================================
//    ====================
    // BCP-MPC-DP: Bayesian Candidate Pruning with
//    Model-Predictive Constrained DP
    // 対象: 高専1年生 / 制限時間: 72時間 (12/22 00:00 -
//    12/25 00:00) / 予算: 3000円
    //
//    ========================================================
//    ====================

    constexpr int MAX_TIME = 72;      // 72時間 (1時間刻み:
//    t=0 は 12/22 00:00)
    constexpr int MAX_BUDGET = 3000;  // 予算上限 3000円
//    (1円刻み)
    constexpr int NUM_STAGES = 4;     // 0:初期, 1:会話活性,
//    2:1対1信頼構築, 3:告白完了
    constexpr double NEG_INF = -1e18;

    // 相手の自由意思に基づく応答分類
    enum class FreeWillResponse {
        POSITIVE,      // 好意的応答・快諾
        NEUTRAL_BUSY,  // 先約・都合による辞退（悪意なし・MPC再計画対象）
        NEGATIVE       // 拒絶・距離を置きたいサイン（即時撤退対象）
    };

    // 施策カテゴリ（候補者ごとの相性係数用）
    enum Category {
        CAT_STUDY = 0,       // 課題・レポート協力（高専特有の自然な接点）
        CAT_CHAT = 1,        // オンライン通話・チャット
        CAT_CAFE = 2,        // カフェ・軽食
        CAT_PREP = 3,        // 自己準備・重すぎない消え物プチギフト調達
        CAT_CONFESSION = 4,  // 散策・誠実な対面告白
        CAT_COUNT = 5
    };

    struct Candidate {
        int id;
        std::string name;
        std::string affiliation;
        bool known_has_partner;
        bool has_contact;
        double initial_affinity;       // 初期親密度
//        alpha^(0)
        double prior_threshold_mean;   // 受諾閾値 theta の事前期待値
        double logistic_slope;         // シグモイド感度
//        beta (相手の意思の不確実性)
        int curfew_hour;               // 門限 (通学生:21時, 学寮生:20時点呼)
        int available_until_t;         // 帰省等で対面不能になる時刻 (最大72)
        double affinity_mult[CAT_COUNT];
    };

    struct ActionEvent {
        int id;
        std::string title;
        int start_window;      // 開始可能時刻 L_j
        int end_window;        // 開始可能時刻 R_j
        int duration;          // 所要時間 d_j (>= 1)
        int cooldown;          // 必須冷却時間 tau_j
//        (連続接触による負担防止)
        int cost;              // 税込費用 c_j (円)
        int req_stage;         // 必要前提ステージ
        int next_stage;        // 到達ステージ
        double base_gain;      // 基礎親密度上昇量
        Category category;
        bool requires_partner; // 相手の時間を拘束するか
        bool is_in_person;     // 対面イベントか（門限・帰省制約の対象）
    };

    struct PlannedStep {
        int start_time;
        int event_id;
    };

    struct DPResult {
        bool feasible;
        double max_final_affinity;
        double win_probability;
        int total_cost;
        std::vector<PlannedStep> schedule;
    };

    std::string format_time(int t) {
        int day = 22 + (t / 24);
        int hour = t % 24;
        std::ostringstream oss;
        oss << "12/" << day << " " << std::setw(2) <<
        std::setfill('0') << hour << ":00";
        return oss.str();
    }

    double sigmoid(double x) {
        return 1.0 / (1.0 + std::exp(-x));
    }

    // -------------------------------------------------------- --------------------
    // 相手の自由意思オラクル（実運用時は現実の相手の応答を標準 入力等から取得）
    // -------------------------------------------------------- --------------------
    class FreeWillOracle {
    public:
        struct PingObservation {
            FreeWillResponse status;
            double reply_hours;     // 返信所要時間
            double warmth_score;    // 反応の温度感 [-1.0,
//            +1.0]
            int confirmed_until_t;  // 判明した帰省・滞在リミット
        };

        PingObservation observe_ping(const Candidate& c)
        const {
            if (c.id == 0) {
                // 学寮生: 好意的だが12/23
//                12:00(t=36)に閉寮・帰省してしまう
                return {FreeWillResponse::POSITIVE, 0.5,
                0.70, 36};
            } else if (c.id == 1) {
                // 他学科・吹奏楽部: 返信が早く会話が弾む。地元通学組で24日も滞在
                return {FreeWillResponse::POSITIVE, 0.3,
                0.80, 72};
            } else if (c.id == 2) {
                // 中学同級生: 長時間未読かつ素っ気ない返信（非関心シグナル
//                ）
                return {FreeWillResponse::NEGATIVE, 10.0,
                -0.60, 72};
            }
            return {FreeWillResponse::NEUTRAL_BUSY, 4.0,
            0.0, 72};
        }

        FreeWillResponse propose_event(const Candidate& c,
        const ActionEvent& e, int t) const {
            if (!e.requires_partner) return
            FreeWillResponse::POSITIVE;
            // シミュレーション: 12/23 昼(Event
//            2)は部活の大掃除が長引き予定不一致が発生
            if (c.id == 1 && e.id == 2 && t >= 35 && t <=
            36) {
                return FreeWillResponse::NEUTRAL_BUSY;
            }
            return FreeWillResponse::POSITIVE;
        }

        bool judge_confession(const Candidate& c, double
        final_affinity) const {
            double prob = sigmoid(c.logistic_slope *
            (final_affinity - c.prior_threshold_mean));
            return prob >= 0.70;
        }
    };

    // -------------------------------------------------------- --------------------
    // メインソルバ: BCP-MPC-DP
    // -------------------------------------------------------- --------------------
    class KosenRomanceSolver {
    private:
        std::vector<Candidate> candidates_;
        std::vector<std::vector<int>> social_graph_; // 知人ネットワーク G=(V, E)
        std::vector<ActionEvent> events_;

        struct ParentState {
            int prev_t;
            int prev_b;
            int prev_s;
            int event_id; // -1 は待機遷移
        };

        // 知人グラフ上の局所クラスタ係数に基づく噂拡散リスク算 出
        double compute_gossip_risk(int u,
        std::vector<uint8_t>& mark) const {
            const auto& nbrs = social_graph_[u];
            int deg = static_cast<int>(nbrs.size());
            if (deg <= 1) return 0.0;
            for (int v : nbrs) mark[v] = 1;
            int twice_triangles = 0;
            for (int v : nbrs) {
                for (int w : social_graph_[v]) {
                    if (mark[w]) ++twice_triangles;
                }
            }
            for (int v : nbrs) mark[v] = 0;
            return static_cast<double>(twice_triangles) /
            (deg * (deg - 1));
        }

        bool is_time_feasible(const Candidate& cand, const
        ActionEvent& ev, int t_start) const {
            if (t_start < ev.start_window || t_start >
            ev.end_window) return false;
            if (t_start + ev.duration > MAX_TIME) return
            false;

            for (int tau = t_start; tau < t_start +
            ev.duration; ++tau) {
                int hour = tau % 24;
                if (hour < 7) return false; // 深夜・早朝の生活リズム保護

                if (ev.requires_partner) {
                    if (ev.is_in_person) {
                        if (tau >= cand.available_until_t)
                        return false; // 帰省後
                        if (hour >= cand.curfew_hour) return
                        false;      // 門限・寮点呼
                    } else {
                        if (hour >= 22) return false; //
//                        22時以降の連絡自粛
                    }
                } else {
                    if (hour < 9 || hour >= 21) return
                    false; // 店舗営業時間
                }
            }
            return true;
        }

    public:
        KosenRomanceSolver(std::vector<Candidate>
        candidates,
                           std::vector<std::vector<int>>
                           social_graph,
                           std::vector<ActionEvent> events)
            : candidates_(std::move(candidates)),
              social_graph_(std::move(social_graph)),
              events_(std::move(events)) {
            // 単一実行保証補題の検証: d_j + tau_j > R_j -
//            L_j
            for (const auto& ev : events_) {
                assert(ev.duration + ev.cooldown >
                ev.end_window - ev.start_window);
            }
        }

        DPResult solve_dp(const Candidate& cand,
                          int t_now,
                          int b_used_now,
                          int s_now,
                          double alpha_now,
                          const std::vector<bool>&
                          blocked_events) const {
            const int stride_s = NUM_STAGES;
            const int stride_b = (MAX_BUDGET + 1) *
            stride_s;
            const int total_states = (MAX_TIME + 1) *
            stride_b;

            std::vector<double> dp(total_states, NEG_INF);
            std::vector<ParentState> parent(total_states,
            {-1, -1, -1, -1});

            auto idx = [&](int t, int b, int s) {
                return t * stride_b + b * stride_s + s;
            };

            std::vector<std::vector<int>>
            events_at(MAX_TIME);
            for (int j = 0; j <
            static_cast<int>(events_.size()); ++j) {
                if (blocked_events[j]) continue;
                for (int t = events_[j].start_window; t <=
                events_[j].end_window && t < MAX_TIME; ++t)
                {
                    events_at[t].push_back(j);
                }
            }

            dp[idx(t_now, b_used_now, s_now)] = alpha_now;

            for (int t = t_now; t < MAX_TIME; ++t) {
                for (int b = b_used_now; b <= MAX_BUDGET;
                ++b) {
                    for (int s = 0; s < NUM_STAGES; ++s) {
                        double cur_val = dp[idx(t, b, s)];
                        if (cur_val <= NEG_INF / 2.0)
                        continue;

                        // 1. 待機遷移 (t -> t + 1)
                        int next_wait = idx(t + 1, b, s);
                        if (cur_val > dp[next_wait]) {
                            dp[next_wait] = cur_val;
                            parent[next_wait] = {t, b, s,
                            -1};
                        }

                        if (s == 3) continue; // 告白完了後は終端へ待機遷移のみ

                        // 2. 施策実行遷移
                        for (int ev_idx : events_at[t]) {
                            const auto& ev =
                            events_[ev_idx];
                            if (s < ev.req_stage) continue;
                            if (b + ev.cost > MAX_BUDGET)
                            continue;
                            if (!is_time_feasible(cand, ev,
                            t)) continue;

                            int t_next = std::min(MAX_TIME,
                            t + ev.duration + ev.cooldown);
                            int b_next = b + ev.cost;
                            int s_next = std::max(s,
                            ev.next_stage);
                            double gain = ev.base_gain *
                            cand.affinity_mult[ev.category];
                            double next_val = cur_val +
                            gain;

                            int next_id = idx(t_next,
                            b_next, s_next);
                            if (next_val > dp[next_id]) {
                                dp[next_id] = next_val;
                                parent[next_id] = {t, b, s,
                                ev.id};
                            }
                        }
                    }
                }
            }

            double best_affinity = NEG_INF;
            int best_b = -1;
            for (int b = b_used_now; b <= MAX_BUDGET; ++b) {
                double val = dp[idx(MAX_TIME, b, 3)];
                if (val > best_affinity + 1e-9) {
                    best_affinity = val;
                    best_b = b;
                }
            }

            if (best_b == -1 || best_affinity <= NEG_INF /
            2.0) {
                return {false, NEG_INF, 0.0, 0, {}};
            }

            std::vector<PlannedStep> schedule;
            int cur_t = MAX_TIME, cur_b = best_b, cur_s = 3;
            while (!(cur_t == t_now && cur_b == b_used_now
            && cur_s == s_now)) {
                const auto& p = parent[idx(cur_t, cur_b,
                cur_s)];
                assert(p.prev_t != -1);
                if (p.event_id != -1) {
                    schedule.push_back({p.prev_t,
                    p.event_id});
                }
                cur_t = p.prev_t;
                cur_b = p.prev_b;
                cur_s = p.prev_s;
            }
            std::reverse(schedule.begin(), schedule.end());

            double prob = sigmoid(cand.logistic_slope *
            (best_affinity - cand.prior_threshold_mean));
            return {true, best_affinity, prob, best_b,
            std::move(schedule)};
        }

        void run(const FreeWillOracle& oracle) {
            std::cout << "=== [Phase 1] 候補者枝刈り & 非侵襲Pingによるベイズ更新 (12/22 09:00-14:00) ===\n";
            std::vector<int> viable_indices;

            for (int i = 0; i <
            static_cast<int>(candidates_.size()); ++i) {
                auto& c = candidates_[i];
                if (c.known_has_partner || !c.has_contact ||
                c.initial_affinity < 25.0) {
                    std::cout << "  [除外] " << c.name << " (" << c.affiliation << "): 事前条件未達\n";
                    continue;
                }

                auto obs = oracle.observe_ping(c);
                if (obs.status == FreeWillResponse::NEGATIVE
                || obs.reply_hours > 8.0) {
                    std::cout << "  [撤退] " << c.name << ": 非関心シグナルを検知。自由意思を尊重し即 時停止\n";
                    continue;
                }

                // ベイズ更新: 返信速度と温度感から受諾閾値の事後期待値を更 新
                double bayesian_shift = -4.5 *
                obs.warmth_score + 1.2 * obs.reply_hours;
                c.prior_threshold_mean += bayesian_shift;
                c.available_until_t =
                std::min(c.available_until_t,
                obs.confirmed_until_t);
                viable_indices.push_back(i);

                std::cout << "  [通過] " << c.name << " ("
                << c.affiliation << ")"
                          << " | 返信:" << obs.reply_hours
                          << "h"
                          << " | 滞在上限:" <<
                          format_time(c.available_until_t)
                          << " | 事後閾値期待値:" <<
                          std::fixed << std::setprecision(1)
                          << c.prior_threshold_mean << "\n";
            }

            std::cout << "\n=== [Phase 2] スモールワールド評判保護に基づく単一ターゲット決 定 (12/22 15:00) ===\n";
            int t_decision = 15;
            int target_idx = -1;
            DPResult best_plan{};
            double best_utility = NEG_INF;
            constexpr double MIN_ETHICAL_PROB = 0.40; // 見込み薄での強行告白を防ぐ安全閾値

            std::vector<bool>
            initial_blocked(events_.size(), false);
            std::vector<uint8_t> mark(candidates_.size(),
            0);
            for (int idx : viable_indices) {
                const auto& c = candidates_[idx];
                double gossip_risk =
                compute_gossip_risk(idx, mark);
                DPResult res = solve_dp(c, t_decision, 0, 0,
                c.initial_affinity, initial_blocked);

                if (!res.feasible) {
                    std::cout << "  [到達不能] " << c.name
                    << ": 帰省・門限・予算制約下で告白ステージ到達 不可\n";
                    continue;
                }

                // 期待効用 = 成功確率 - 失敗時のスモールワールド噂拡散ペナルティ
                double utility = res.win_probability - 0.10
                * gossip_risk * (1.0 - res.win_probability);

                std::cout << "  [評価] " << c.name
                          << " | 最大親密度:" <<
                          std::setprecision(1) <<
                          res.max_final_affinity
                          << " | 推定成功率:" <<
                          std::setprecision(1) <<
                          (res.win_probability * 100.0) <<
                          "%"
                          << " | クラスタ係数:" <<
                          std::setprecision(2) <<
                          gossip_risk
                          << " | 予定費用:" <<
                          res.total_cost << "円\n";

                if (res.win_probability >= MIN_ETHICAL_PROB
                && utility > best_utility) {
                    best_utility = utility;
                    target_idx = idx;
                    best_plan = res;
                }
            }

            if (target_idx == -1) {
                std::cout << "\n[結果] 解なし (UNSAT): 制約と相手の自由意思を満たす候補が存在しない ため、"
                          <<
                          "人間関係を保護し撤退します。\n";
                return;
            }

            const auto& target = candidates_[target_idx];
            std::cout << "  ==> ターゲット単一化完了: " <<
            target.name << " に誠実に一点集中します。\n";

            std::cout << "\n=== [Phase 3] MPC-DPによる動的アプローチ実行 (12/22 15:00 - 12/24 24:00) ===\n";
            int cur_t = t_decision;
            int cur_b = 0;
            int cur_s = 0;
            double cur_alpha = target.initial_affinity;
            std::vector<bool> blocked = initial_blocked;
            DPResult current_plan = best_plan;

            while (!current_plan.schedule.empty()) {
                PlannedStep next_step =
                current_plan.schedule.front();
                const auto& ev =
                events_[next_step.event_id];
                cur_t = next_step.start_time;

                std::cout << "  [" << format_time(cur_t) <<
                "] 施策実行/打診: " << ev.title
                          << " (費用:" << ev.cost <<
                          "円)\n";

                FreeWillResponse resp =
                oracle.propose_event(target, ev, cur_t);

                if (resp == FreeWillResponse::NEGATIVE) {
                    std::cout << "    -> [拒絶検知] 相手の自由意思を尊重し、即座にアプローチ を終了します。\n";
                    return;
                } else if (resp ==
                FreeWillResponse::NEUTRAL_BUSY) {
                    std::cout << "    -> [予定不一致] 無理に押さず即引き下がり、MPC-DPで代替計 画を再計算します。\n";
                    blocked[ev.id] = true;
                    cur_t += 1;
                    current_plan = solve_dp(target, cur_t,
                    cur_b, cur_s, cur_alpha, blocked);
                    if (!current_plan.feasible) {
                        std::cout << "    -> [撤退] 代替スケジュールが組めないため健全に 撤退します。\n";
                        return;
                    }
                    continue;
                }

                blocked[ev.id] = true;
                cur_b += ev.cost;
                cur_s = std::max(cur_s, ev.next_stage);
                cur_alpha += ev.base_gain *
                target.affinity_mult[ev.category];
                cur_t = std::min(MAX_TIME, cur_t +
                ev.duration + ev.cooldown);

                std::cout << "    -> [完了] 累積費用:" <<
                cur_b << "/3000円"
                          << " | ステージ:" << cur_s
                          << " | 親密度:" <<
                          std::setprecision(1) << cur_alpha
                          << "\n";

                if (cur_s == 3) {
                    bool accepted =
                    oracle.judge_confession(target,
                    cur_alpha);
                    double final_prob = sigmoid(
                        target.logistic_slope * (cur_alpha -
                        target.prior_threshold_mean));
                    std::cout << "\n=== [最終結果 (" <<
                    format_time(next_step.start_time +
                    ev.duration)
                              << ")] ===\n";
                    std::cout << "  最終受諾確率: " <<
                    std::setprecision(1) << (final_prob *
                    100.0)
                              << "% | 累積支出: " << cur_b
                              << "円 (残予算: " <<
                              (MAX_BUDGET - cur_b)
                              << "円)\n";
                    if (accepted) {
                        std::cout << "  判定: 交際成立 (ACCEPTED)!\n";
                    } else {
                        std::cout << "  判定: 不成立 (REJECTED) - 相手の意思を尊重し感謝を伝えて終了。 \n";
                    }
                    return;
                }

                current_plan = solve_dp(target, cur_t,
                cur_b, cur_s, cur_alpha, blocked);
                if (!current_plan.feasible) break;
            }
        }
    };

    int main() {
        std::vector<Candidate> candidates = {
            {0, "候補A", "物質工学科1年・学寮生", false,
            true, 42.0, 92.0, 0.09, 20, 72,
             {1.20, 1.10, 1.10, 1.00, 1.10}},
            {1, "候補B", "建築学科1年・吹奏楽部(通学)",
            false, true, 40.0, 94.0, 0.09, 21, 72,
             {1.25, 1.10, 1.25, 1.10, 1.15}},
            {2, "候補C", "中学同級生(普通科高校1年)", false,
            true, 32.0, 96.0, 0.08, 21, 72,
             {0.80, 1.00, 1.20, 1.00, 1.00}},
            {3, "候補D", "電気情報工学科1年・同クラス",
            true, true, 50.0, 90.0, 0.09, 21, 72,
             {1.30, 1.00, 1.00, 1.00, 1.00}}
        };

        // 知人ネットワーク G=(V, E)
        std::vector<std::vector<int>> social_graph = {
            {1, 3}, {0, 3}, {}, {0, 1}
        };

        // 72時間以内の施策リスト (全イベントで d_j + tau_j
//        > R_j - L_j を保証)
        std::vector<ActionEvent> events = {
            // Day 1: 12/22 (t = 0 .. 23)
            {0, "放課後図書室で冬休み前レポート協力 + 自販機ホット飲料差し入れ",
             16, 17, 2, 2, 160, 0, 1, 11.0, CAT_STUDY, true,
             true},
            {1, "帰宅後の課題お礼チャット & 共通の趣味トーク",
             20, 21, 1, 11, 0, 1, 1, 5.5, CAT_CHAT, true,
             false},

            // Day 2: 12/23 (t = 24 .. 47)
            {2,
            "昼休みの購買・軽食シェアと冬休み予定トーク",
             35, 36, 2, 3, 550, 1, 2, 10.5, CAT_CAFE, true,
             true},
            {3, "夕方の駅前カフェで1対1お茶 & イブ夕方の散策打診",
             39, 41, 2, 3, 1100, 1, 2, 13.5, CAT_CAFE, true,
             true},
            {4,
            "23日夜の短時間通話（翌日の待ち合わせ確認）",
             44, 45, 1, 11, 0, 2, 2, 5.0, CAT_CHAT, true,
             false},

            // Day 3: 12/24 (t = 48 .. 71)
            {5, "重すぎない消え物プチ焼き菓子 & カイロ2個調達・身だしなみ整備",
             58, 59, 1, 2, 740, 2, 2, 6.5, CAT_PREP, false,
             false},
            {6,
            "イブ午後の待ち合わせカフェ（夕方散策への連続導 入）",
             62, 63, 2, 0, 880, 1, 2, 11.0, CAT_CAFE, true,
             true},
            {7, "地域イルミネーション散策(往復公共交通費込) & 誠実な対面告白",
             64, 66, 2, 2, 520, 2, 3, 14.0, CAT_CONFESSION,
             true, true},
            {8, "夕方の近隣公園・帰り道散歩(交通費0円プラン) & 誠実な対面告白",
             64, 66, 2, 2, 0, 2, 3, 10.5, CAT_CONFESSION,
             true, true}
        };

        FreeWillOracle oracle;
        KosenRomanceSolver solver(candidates, social_graph,
        events);
        solver.run(oracle);
        return 0;
    }
