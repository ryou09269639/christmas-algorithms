// Christmas Handshake | C++17
// 実行例
//   g++ -std=c++17 -O2 -Wall -Wextra astra.cpp -o xmas
//   ./xmas --demo
//   ./xmas --result 4320 0 YES YES
//   ./xmas --test
//
// ./xmas の標準入力は、本当に付き合いたい一人と、双方が話しやすい方法だけを対象にする。
//   方法の数 K
//   各方法について、以下の順に入力する（方法番号は 1 から）
//     自分の総費用の上限額  気持ちを伝えるまでの所要分数  自分の区間数 n  相手の区間数 m
//     n 行に自分の空き時間の始点と終点
//     m 行に相手が共有した空き時間の始点と終点
// 時刻は開始からの分数。区間は始点順の [l,r)。重なった区間と隣接区間は結合する。
// 移動や帰宅の都合は空き時間に、往復交通費は総費用に織り込む。返事の時間は所要分数に含めない。
// --result 経過分 実費 自分の意思 相手の意思
//   交際開始への明確な意思を YES / NO / PENDING で入力。両方 YES のときは
//   実際に交際開始に合意した時刻を、それ以外は確認時刻を指定。誘いへの承諾は YES にしない。
//   予定の計算と事実の確認は独立。連絡の自動送信や個人情報の保存は行わない。
#include <algorithm>
#include <charconv>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <tuple>
#include <vector>

using namespace std;
constexpr int T = 72 * 60, B = 3000;
struct Slot { int l, r; };
struct Plan { int id, start, finish, cost; };

auto key(const Plan& p) { return make_tuple(p.finish, p.cost, p.id); }

// 一つの方法について、最初に十分な長さが取れる共通区間を探す。
void consider(int id, int cost, int d, const vector<Slot>& a,
              const vector<Slot>& b, optional<Plan>& best) {
    if (cost > B) return;
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        int s = max(a[i].l, b[j].l);
        int e = min({a[i].r, b[j].r, T});
        if (e - s >= d) {
            Plan p{id, s, s + d, cost};
            if (!best || key(p) < key(*best)) best = p;
            return;
        }
        if (a[i].r < b[j].r) ++i;
        else ++j;
    }
}

string_view result(int t, int yen, string_view me, string_view other) {
    auto valid = [](string_view x) { return x == "YES" || x == "NO" || x == "PENDING"; };
    if (t < 0 || yen < 0 || !valid(me) || !valid(other))
        throw invalid_argument("時刻・費用・意思を確認してください");
    if (me == "NO" || other == "NO") return "STOP";
    if (yen > B) return "OVER_BUDGET";
    if (me == "YES" && other == "YES") return t <= T ? "SUCCESS" : "LATE";
    return t < T ? "PENDING" : "TIMEOUT";
}

int readInt(istream& in, int lower = 0) {
    int x;
    if (!(in >> x) || x < lower) throw invalid_argument("入力の整数が不正です");
    return x;
}

vector<Slot> slots(istream& in, int n) {
    vector<Slot> v;
    int prev = -1;
    for (int i = 0; i < n; ++i) {
        int l = readInt(in), r = readInt(in);
        if (l < prev || r <= l) throw invalid_argument("区間は始点順で l < r とします");
        prev = l;
        if (l >= T) continue;
        r = min(r, T);
        if (!v.empty() && l <= v.back().r) v.back().r = max(v.back().r, r);
        else v.push_back({l, r});
    }
    return v;
}

optional<Plan> solve(istream& in) {
    optional<Plan> best;
    int k = readInt(in);
    for (int i = 0; i < k; ++i) {
        int cost = readInt(in), d = readInt(in, 1);
        int n = readInt(in), m = readInt(in);
        auto a = slots(in, n);
        auto b = slots(in, m);
        consider(i + 1, cost, d, a, b, best);
    }
    return best;
}

// 12月22日16時開始。方法1は放課後の散歩、方法2は通話。
constexpr auto demo = R"(2
0 10 2 2
0 30
1440 1500
25 55
1450 1490
0 10 1 1
180 240
195 225
)";

void show(const optional<Plan>& p) {
    if (!p) { cout << "NO_PLAN\n"; return; }
    cout << "PLAN " << p->id << "  start=" << p->start << "  finish=" << p->finish
         << "  slack=" << T - p->finish << "  yen=" << p->cost << '\n';
}

int number(string_view s) {
    int x;
    auto end = s.data() + s.size();
    auto [p, ec] = from_chars(s.data(), end, x);
    if (ec != errc{} || p != end) throw invalid_argument("整数を指定してください");
    return x;
}

// 検証用。小さいランダムな予定を全ての区間ペアを試す方法と比較する。
void test() {
    auto check = [](bool ok) { if (!ok) throw logic_error("test failed"); };
    auto plan = [](const char* input) { istringstream in(input); return solve(in); };
    auto ex = plan(demo);
    check(ex && ex->id == 2 && ex->start == 195 && ex->finish == 205);
    check(!plan("0"));
    check(!plan("1 0 10 1 1 0 10 10 20"));
    check(!plan("1 3001 5 1 1 0 30 0 30"));
    check(!plan("1 0 6 1 1 4315 4400 4315 4400"));
    auto edge = plan("1 3000 5 2 1 4315 4317 4317 4321 4315 4325");
    check(edge && edge->finish == T && edge->cost == B);
    auto tie = plan("2 900 5 1 1 10 20 10 20 0 10 1 1 5 20 5 20");
    check(tie && tie->id == 2);
    check(result(4320, 3000, "YES", "YES") == "SUCCESS");
    check(result(4321, 0, "YES", "YES") == "LATE");
    check(result(10, 3001, "YES", "YES") == "OVER_BUDGET");
    check(result(100, 0, "YES", "PENDING") == "PENDING");
    check(result(4320, 0, "YES", "PENDING") == "TIMEOUT");
    check(result(10, 0, "YES", "NO") == "STOP");
    check(result(10, 0, "NO", "YES") == "STOP");
    mt19937 rng(1225);
    auto draw = [&](int a, int b) { return uniform_int_distribution<int>(a, b)(rng); };
    auto randomSlots = [&]() {
        vector<Slot> v;
        for (int s = draw(0, 1200); s < T; ) {
            int e = min(T, s + draw(1, 700));
            v.push_back({s, e});
            s = e + draw(1, 900);
        }
        return v;
    };
    for (int round = 0; round < 10000; ++round) {
        optional<Plan> fast, brute;
        int k = draw(0, 8);
        for (int id = 1; id <= k; ++id) {
            auto a = randomSlots(), b = randomSlots();
            int cost = draw(0, 4000), d = draw(1, 600);
            consider(id, cost, d, a, b, fast);
            for (auto x : a) for (auto y : b) {
                int s = max(x.l, y.l);
                if (cost <= B && s + d <= min(x.r, y.r)) {
                    Plan p{id, s, s + d, cost};
                    if (!brute || key(p) < key(*brute)) brute = p;
                }
            }
        }
        check(bool(fast) == bool(brute));
        if (fast) check(key(*fast) == key(*brute) && fast->start == brute->start);
    }
    cout << "PASS: 14 fixed checks and 10000 randomized comparisons\n";
}

int main(int argc, char** argv) try {
    if (argc == 1) show(solve(cin));
    else if (argc == 2 && string_view(argv[1]) == "--demo") {
        istringstream in(demo);
        show(solve(in));
    } else if (argc == 2 && string_view(argv[1]) == "--test") test();
    else if (argc == 6 && string_view(argv[1]) == "--result")
        cout << result(number(argv[2]), number(argv[3]), argv[4], argv[5]) << '\n';
    else throw invalid_argument("Usage: ./xmas [--demo | --test | --result MINUTES YEN ME OTHER]");
    return 0;
} catch (const exception& e) {
    cerr << e.what() << '\n';
    return 1;
}
