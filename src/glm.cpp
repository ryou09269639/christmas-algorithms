// SANTA の時間・予算配分だけを抜き出した検算。全交流が実施可能な例。
// 元の main と応答生成関数は未提供。交際の成否は計算しない。
#include <algorithm>
#include <iostream>
int main() {
    constexpr int hours = 36, budget = 3000, reserve = 500;
    int t = 12, spent = 0; // 初期探索は無料
    while (t < 24) {
        if (spent + 300 <= budget - reserve) spent += 300;
        t += 2;
    }
    std::cout << "phase2: " << t << "h " << spent << " yen\n";
    int date = std::min(2400, budget - spent);
    std::cout << "date: " << hours - 2 - t << "h " << date << " yen\n";
    std::cout << "remaining: " << budget - spent - date << " yen\n";
}
