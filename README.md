# christmas-algorithms

クリスマスまであと3日。生成AI 8種類に、架空の高専生が彼女を作るアルゴリズムをC++で書いてもらいました。

「返信待ちがレイテンシ律速」と言い出すモデルもいれば、高専で噂が広まる速さまで計算に入れるモデルもいました。せっかくなのでコードを動かしてみました。

Progate Advent Calendar 2026 向けの検証資料です。[共通プロンプト](prompt.md) · [C++](src) · [実行ログ](results)

## 回答のコードを実行した4モデル

| モデル・設定 | コード | 確認できたこと |
|---|---|---|
| GPT-6.3 Astra 最大 | [CHA](src/astra.cpp) | [固定14件とランダム比較1万件に合格](results/astra.txt)。双方YESでも72時間を1分過ぎると LATE |
| Claude Opus 5.5 超高 | [聖夜探索法](src/opus.cpp) | [各20万試行](results/opus.txt)で成立71.9%。開始が20時間遅いと60.7% |
| Gemini Carbon High | [BCP-MPC-DP](src/carbon.cpp) | [2,880円を使って推定90%](results/carbon.txt)。判定は乱数抽選ではなく70%以上で確定 |
| DeepSeek-V4.1-Flash-1017 High | [NOËL-72](src/deepseek.cpp) | [計画値94.13%、20万試行で94.15%](results/deepseek.txt)。全行程で交流33回、55.5時間 |

AstraとOpusはファイル名とビルド例を変更。CarbonとDeepSeekは貼り付けで分断された行やコメントを復元しました。

## 回答の一部を再構成して検算した4モデル

以下は検証用の短いコードです。元回答の完全版ではありません。

| モデル・設定 | コード | 確認できたこと |
|---|---|---|
| Claude Haiku 5.5 軽 | [CAGD](src/haiku.cpp) | [全員の反応を好意的に固定](results/haiku.txt)しても告白まで29時間 |
| GPT-6 Luna 軽 | [CMCA](src/luna.cpp) | [同じ予定で返答を3通り入力](results/luna.txt)。YESだけが成立 |
| Gemini Neon High | [SPARC-72](src/neon.cpp) | 候補抽出後の4人でDPと同じ選択肢を全列挙。[噂あり84.15%、なし85.99%](results/neon.txt) |
| GLM-5.3-Flash Preview Max | [SANTA](src/glm.cpp) | [予算配分だけを検算](results/glm.txt)。この例では最後に予備費500円も使い切る |

GLMが報告した1,000試行の成立率91.4%は、デモ用のmain関数と応答の生成条件が手元にないため未検証です。

各モデルが独自に仮定した架空の人物・確率を使っています。数値をモデル間で順位付けしたり、現実の成功率として扱ったりはできません。実際の交際には双方の明確な合意が必要です。

## 再実行

BashとC++17対応のG++が必要です。Debian、GCC 14.2.0で確認しました。

```bash
git clone https://github.com/ryou09269639/christmas-algorithms.git
cd christmas-algorithms
bash verify.sh
git diff -- results
```

[verify.sh](verify.sh) が一時ディレクトリで8本をビルドし、サンプルを実行して results/ を上書きします。最後に一部の結果をチェックします。乱数を使う結果は標準ライブラリなどにより変わる場合があります。

## 今後の課題

実環境での動作確認。
