// =====================================================================
//  聖夜探索法  Mutual-Consent Bounded Search (MCBS)
//
//  問題: 72時間・予算3000円で、クリスマスまでに交際を開始する。
//        ただし「相手の自由意思の尊重」を最優先制約とする。
//        制約の優先順位: 自由意思 > 72時間 > 3000円
//
//  build: g++ -std=c++17 -O2 -Wall -Wextra -o seiya opus.cpp
//  run  : ./seiya                          内蔵サンプルで本番モード（相手の反応は人間が入力）
//         ./seiya candidates.txt           自分の候補データで本番モード
//         ./seiya candidates.txt --sim 100000   乱数シミュレーションで結果の分布を推定
//         ./seiya --sim 100000 --start 30  開始を30時間遅らせた場合（12/24 0:00開始）
//  (Windowsで文字化けする場合は先に chcp 65001)
//
//  candidates.txt の書式（1行1人、# 以降はコメント）
//    名前 好意 シグナル 関係損失 知り合い 会える フリー 同年代
//      好意     s : 0-10  自分がどれだけ本気で好きか
//      シグナル k : 0-5   実際に起きた「脈あり」行動の数（下記）
//      関係損失 L : 0-10  断られたときに失うもの（同じ部活・親友なら大きい）
//      残り4つ     : 0/1
//
//  シグナルの例（自分に都合よく数えないこと。相手が誰にでもしている行動は数えない）
//    1. 相手から話しかけてくる        2. 相手からLINEが始まることがある
//    3. 2人で話す・一緒に帰ることがある 4. 前に話したことを覚えてくれている
//    5. 冬休みや週末の予定を聞かれた
// =====================================================================
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

// ---------------- 制約とパラメータ ----------------
// 時刻 t は 12/22 18:00 を 0 とした経過時間[h]。締切は t = 72 (12/25 18:00)
constexpr double TIME_LIMIT_H    = 72.0;
constexpr double DATE_START_H    = 45.0;  // 12/24 15:00 集合
constexpr double DATE_LEN_H      = 4.0;   // 19:00 解散（遅くまで連れ回さない）
constexpr double REPLY_TIMEOUT_H = 12.0;  // 返信待ちの上限。追いLINEはしない
constexpr double LEAD_H          = 6.0;   // 相手が予定を考えられる余裕
constexpr int    PROBE_MAX       = 2;     // 誘うのは最大2人（必ず1人ずつ）
constexpr int    LIKE_MIN        = 6;     // 本気で好きな相手だけ。「誰でもいい」は不可
constexpr double LAMBDA          = 1.0;   // 関係損失の重み
constexpr double CONFESS_P_MIN   = 0.60;  // 確信度がこれ未満なら告白しない

static_assert(DATE_START_H + DATE_LEN_H <= TIME_LIMIT_H, "デートが締切を超えている");

// 予算[円]。高価なプレゼントは相手に「断りにくさ」を生むので買わない
constexpr int BUDGET_YEN   = 3000;
constexpr int COST_TRAIN   = 800;   // 往復の交通費
constexpr int COST_DRINK   = 1200;  // 温かい飲み物・軽食
constexpr int COST_GIFT    = 500;   // 渡すならお菓子程度（なくてもいい）
constexpr int COST_RESERVE = 500;   // 予備
static_assert(COST_TRAIN + COST_DRINK + COST_GIFT + COST_RESERVE <= BUDGET_YEN, "予算オーバー");

// 観測モデル（ベイズ更新の尤度）
constexpr double P_ACCEPT_IF_MUTUAL = 0.90;  // 両想いなら誘いに乗る確率
constexpr double P_ACCEPT_IF_NOT    = 0.30;  // そうでなくても友達として乗る確率
constexpr double P_GOOD_IF_MUTUAL   = 0.90;  // 当日楽しそうに見える確率
constexpr double P_GOOD_IF_NOT      = 0.30;

// ---------------- データ ----------------
struct Candidate {
    int id = 0;
    string name;
    int like = 0, signals = 0, loss = 0;
    bool acquainted = false, reachable = false, single = false, sameAge = false;
    double p = 0.0;  // 相互関心の推定確率（事前）
    double U = 0.0;  // 告白の期待効用
};

double sigmoid(double x) { return 1.0 / (1.0 + exp(-x)); }

// シグナル数 → 事前確率。k=0:8%, 1:17%, 2:33%, 3:55%, 4:75%, 5:88%
double priorP(int k) { return sigmoid(-2.5 + 0.9 * k); }

// 期待効用 = 成功確率×好意 − 失敗確率×関係損失
double utility(double p, const Candidate& c) {
    return p * c.like - (1.0 - p) * LAMBDA * c.loss;
}

double bayes(double p, double likeIfMutual, double likeIfNot) {
    double a = likeIfMutual * p, b = likeIfNot * (1.0 - p);
    return a / (a + b);
}

// 実行可能性フィルタ。空文字なら候補として有効
string rejectReason(const Candidate& c) {
    if (!c.acquainted)     return "知り合いでない（72hでゼロから信頼は作れない）";
    if (!c.sameAge)        return "同年代でない";
    if (!c.single)         return "相手に交際相手がいる";
    if (!c.reachable)      return "期間中に会えない（帰省など）";
    if (c.like < LIKE_MIN) return "自分の好意が足りない（不誠実になる）";
    return "";
}

string when(double t) {
    int total = (int)lround(18.0 + t);  // 12/22 18:00 起点
    ostringstream os;
    os << "12/" << 22 + total / 24 << " " << setw(2) << setfill('0') << total % 24 << ":00";
    return os.str();
}

// ---------------- 相手の自由意思（オラクル） ----------------
enum class Query { Invite, Vibe, Confess };
enum class Reply { Yes, No, Timeout, Pending };

// アルゴリズムは ask() で「聞く」ことしかできない。
// 返事を書き換えたり誘導したりするAPIは、あえて存在しない。
class FreeWillOracle {
public:
    virtual ~FreeWillOracle() = default;
    virtual Reply ask(const Candidate& c, Query q) = 0;
};

// 本番：返事は現実の相手が決め、あなたはそれを入力するだけ
class HumanOracle : public FreeWillOracle {
public:
    Reply ask(const Candidate& c, Query q) override {
        const char* prompt =
            q == Query::Invite ? "[y=OK / n=無理 / t=12時間返信なし] > " :
            q == Query::Vibe   ? "[y=楽しそうだった / n=気を遣わせていそうだった] > " :
                                 "[y=OK / n=ごめんなさい / h=考えさせて] > ";
        cout << "  " << c.name << " の反応 " << prompt << flush;
        string s;
        while (cin >> s) {
            char ch = (char)tolower((unsigned char)s[0]);
            if (ch == 'y') return Reply::Yes;
            if (ch == 'n') return Reply::No;
            if (ch == 't' && q == Query::Invite)  return Reply::Timeout;
            if (ch == 'h' && q == Query::Confess) return Reply::Pending;
            cout << "  もう一度 " << prompt << flush;
        }
        cout << "\n";
        return Reply::Timeout;  // 入力終了は「返事なし」扱い
    }
};

// シミュレーション：各候補の「本当の気持ち」を乱数で決める（探索側からは見えない）
class SimOracle : public FreeWillOracle {
    mt19937_64 rng;
    uniform_real_distribution<double> u01{0.0, 1.0};
    vector<char> mutual;
public:
    explicit SimOracle(uint64_t seed) : rng(seed) {}
    void reset(const vector<Candidate>& all) {
        mutual.assign(all.size(), 0);
        for (const auto& c : all) mutual[c.id] = u01(rng) < c.p;
    }
    bool isMutual(int id) const { return mutual[id]; }
    Reply ask(const Candidate& c, Query q) override {
        bool m = mutual[c.id];
        switch (q) {
            case Query::Invite:
                return u01(rng) < (m ? P_ACCEPT_IF_MUTUAL : P_ACCEPT_IF_NOT) ? Reply::Yes : Reply::No;
            case Query::Vibe:
                return u01(rng) < (m ? P_GOOD_IF_MUTUAL : P_GOOD_IF_NOT) ? Reply::Yes : Reply::No;
            case Query::Confess:
                return m ? Reply::Yes : Reply::No;
        }
        return Reply::No;
    }
};

// ---------------- アルゴリズム本体 ----------------
// 前処理：フィルタ → 推定 → 期待効用の降順にソート   O(n log n)
vector<Candidate> preprocess(vector<Candidate>& all, bool verbose) {
    vector<Candidate> C;
    if (verbose) cout << "== Phase 0-1: 候補の評価 ==\n";
    for (auto& c : all) {
        c.p = priorP(c.signals);
        c.U = utility(c.p, c);
        string why = rejectReason(c);
        if (why.empty() && c.U <= 0) why = "期待効用が負（今は失うものの方が大きい）";
        if (verbose) {
            cout << "  " << c.name << "  p=" << setw(2) << (int)lround(c.p * 100) << "%  U="
                 << showpos << fixed << setprecision(2) << c.U << noshowpos
                 << "  → " << (why.empty() ? "候補" : "除外: " + why) << "\n";
        }
        if (why.empty()) C.push_back(c);
    }
    stable_sort(C.begin(), C.end(),
                [](const Candidate& a, const Candidate& b) { return a.U > b.U; });
    return C;
}

enum class Outcome { Success, RespectedNo, Pending, FriendsDate, NotFound, NoSolution };
struct Result { Outcome outcome; int id; };

Result search(const vector<Candidate>& C, FreeWillOracle& oracle, bool verbose, double start) {
    if (C.empty()) return {Outcome::NoSolution, -1};
    double t = start;
    int probes = 0;
    for (const auto& c : C) {  // 排他制御：同時に2人を誘わない
        if (probes == PROBE_MAX) break;
        if (t + REPLY_TIMEOUT_H + LEAD_H > DATE_START_H) break;  // もう誘っても間に合わない
        ++probes;

        // Phase 2: 誘う（告白より低コストで、情報が得られるクエリ）
        if (verbose) {
            cout << "\n== Phase 2: [" << when(t) << "] " << c.name << " を誘う（LINE 1通だけ） ==\n"
                 << "  「24日の夕方、駅前のイルミネーション見に行かない？\n"
                 << "    予定あったり気が乗らなかったら、全然気にしないで！」\n";
        }
        Reply r = oracle.ask(c, Query::Invite);
        t += REPLY_TIMEOUT_H;
        if (r != Reply::Yes) {
            if (verbose) cout << "  →「了解！ありがとう」で終わり。理由は聞かない・追いLINEしない\n";
            continue;
        }

        // Phase 3: 当日の観測でベイズ更新
        double p = bayes(c.p, P_ACCEPT_IF_MUTUAL, P_ACCEPT_IF_NOT);
        if (verbose) {
            cout << "\n== Phase 3: [" << when(DATE_START_H) << "-" << when(DATE_START_H + DATE_LEN_H).substr(6)
                 << "] イルミネーション（無料）＋カフェ ==\n"
                 << "  予算: 交通" << COST_TRAIN << " + 飲食" << COST_DRINK << " + お菓子" << COST_GIFT
                 << " + 予備" << COST_RESERVE << " <= " << BUDGET_YEN << "円\n"
                 << "  誘いOKを受けて確信度 p = " << fixed << setprecision(2) << p << "\n";
        }
        Reply v = oracle.ask(c, Query::Vibe);
        p = (v == Reply::Yes) ? bayes(p, P_GOOD_IF_MUTUAL, P_GOOD_IF_NOT)
                              : bayes(p, 1 - P_GOOD_IF_MUTUAL, 1 - P_GOOD_IF_NOT);
        if (verbose) cout << "  当日の様子を受けて確信度 p = " << fixed << setprecision(2) << p << "\n";

        if (p < CONFESS_P_MIN || utility(p, c) <= 0) {
            if (verbose) cout << "  → 今日は告白しない。楽しく解散して、関係を続ける\n";
            return {Outcome::FriendsDate, c.id};
        }

        // Phase 4: 告白は1回だけ。1対1で、逃げ道をつけて
        if (verbose) {
            cout << "\n== Phase 4: 帰り際、2人だけのときに短く ==\n"
                 << "  「今日はありがとう。前から好きで、付き合ってほしいです。\n"
                 << "    返事は今じゃなくても大丈夫だし、断られてもこれまで通り話せたら嬉しい」\n";
        }
        Reply a = oracle.ask(c, Query::Confess);
        if (a == Reply::Yes)     return {Outcome::Success, c.id};
        if (a == Reply::Pending) return {Outcome::Pending, c.id};
        return {Outcome::RespectedNo, c.id};  // 2人目には告白しない
    }
    return {probes == 0 ? Outcome::NoSolution : Outcome::NotFound, -1};
}

// ---------------- 入出力 ----------------
vector<Candidate> sampleData() {  // 架空のサンプル
    //  id  名前     好意 脈 損失 知り合い 会える フリー 同年代
    return {
        {0, "Aさん", 9, 3, 4, true,  true,  true,  true },  // 同じクラスでよく話す
        {1, "Bさん", 7, 4, 8, true,  true,  true,  true },  // 同じ部活の仲のいい友達
        {2, "Cさん", 8, 1, 2, true,  true,  true,  true },  // 好きだがまだ脈がない
        {3, "Dさん", 9, 5, 3, true,  false, true,  true },  // 寮生で冬休みは帰省
        {4, "Eさん", 10, 2, 3, true, true,  false, true },  // 交際相手がいる
        {5, "Fさん", 6, 4, 2, true,  true,  true,  false},  // 5年生（20歳）の先輩
        {6, "Gさん", 4, 5, 3, true,  true,  true,  true },  // 脈はありそうだが自分は本気でない
        {7, "Hさん", 8, 0, 0, false, true,  true,  true },  // 電車で見かけるだけ
    };
}

vector<Candidate> load(const string& path) {
    ifstream in(path);
    if (!in) { cerr << "ファイルを開けません: " << path << "\n"; exit(1); }
    vector<Candidate> v;
    string line;
    int lineNo = 0;
    while (getline(in, line)) {
        ++lineNo;
        if (auto pos = line.find('#'); pos != string::npos) line.erase(pos);
        istringstream ss(line);
        Candidate c;
        int a, r, s, g;
        if (!(ss >> c.name)) continue;  // 空行
        if (!(ss >> c.like >> c.signals >> c.loss >> a >> r >> s >> g) ||
            c.like < 0 || c.like > 10 || c.signals < 0 || c.signals > 5 ||
            c.loss < 0 || c.loss > 10) {
            cerr << lineNo << "行目の形式が不正なのでスキップしました\n";
            continue;
        }
        c.acquainted = a; c.reachable = r; c.single = s; c.sameAge = g;
        c.id = (int)v.size();
        v.push_back(c);
    }
    return v;
}

const char* OUTCOME_NAME[] = {
    "交際開始",
    "断られた（受け止めて正常終了）",
    "保留（締切より相手の意思を優先して待つ）",
    "告白見送り（楽しく解散）",
    "誘いが全員見送り",
    "解なし（実行可能な手がない）",
};

const char* OUTCOME_MSG[] = {
    "おめでとう。ここからが本番です（交際は1回のACではなく継続運用）。",
    "相手の意思を受け取れたので正常終了。他言しない・SNSに書かない・明日も普通に挨拶する。",
    "締切(12/25)を理由に急かさない。待つのが唯一の正しい手です。",
    "告白しなかったのも立派な判断。関係は続いているので、締切を外せば再挑戦できる。",
    "今年は友達とクリスマスを楽しむのが最適解。",
    "72時間の制約下では解なし。これは入力データの問題で、あなたの価値とは無関係です。",
};

int main(int argc, char** argv) {
    string path;
    long long simN = 0;
    double start = 0.0;
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if (a == "--sim" && i + 1 < argc)        simN = atoll(argv[++i]);
        else if (a == "--start" && i + 1 < argc) start = atof(argv[++i]);
        else                                     path = a;
    }
    vector<Candidate> all = path.empty() ? sampleData() : load(path);

    cout << "聖夜探索法 (MCBS)  開始 " << when(start) << " / 締切 " << when(TIME_LIMIT_H)
         << " / 予算 " << BUDGET_YEN << "円\n\n";
    vector<Candidate> C = preprocess(all, true);

    if (simN > 0) {
        // 推定確率 p が正しい（較正されている）と仮定したモンテカルロ
        SimOracle oracle(20261224);
        vector<long long> cnt(6, 0);
        long long missedMutual = 0;
        for (long long i = 0; i < simN; ++i) {
            oracle.reset(all);
            Result r = search(C, oracle, false, start);
            ++cnt[(int)r.outcome];
            if (r.outcome == Outcome::FriendsDate && oracle.isMutual(r.id)) ++missedMutual;
        }
        cout << "\n== シミュレーション " << simN << " 回 ==\n";
        for (int k = 0; k < 6; ++k)
            cout << "  " << setw(6) << fixed << setprecision(1) << 100.0 * cnt[k] / simN
                 << "%  " << OUTCOME_NAME[k] << "\n";
        cout << "  （告白見送りのうち、実は両想いだった: " << fixed << setprecision(1)
             << 100.0 * missedMutual / simN << "% → 締切を外せば回収できる分）\n";
        return 0;
    }

    HumanOracle oracle;
    Result r = search(C, oracle, true, start);
    cout << "\n== 結果: " << OUTCOME_NAME[(int)r.outcome] << " ==\n"
         << OUTCOME_MSG[(int)r.outcome] << "\n";
    return 0;
}
