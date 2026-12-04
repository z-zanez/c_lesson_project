#include "../src/reversi.hpp"
#include <chrono>
int main(int argc, char **argv) {
  int games = argc > 1 ? stoi(argv[1]) : 40;
  int upper = argc > 2 ? stoi(argv[2]) : 2;
  int wins = 0, draws = 0, losses = 0, passes = 0;
  auto begin = chrono::steady_clock::now();
  for (int i = 0; i < games; ++i) {
    mt19937 rng(20261204 + i);
    auto strong = makeAI(upper), weak = makeAI(upper - 1);
    ReversiPosition p;
    int strongColor = i % 2 + 1;
    while (!p.ended) {
      int m = (p.turn == strongColor ? strong : weak)->choose(p, rng);
      p.play(m);
      if (p.skipped)
        ++passes;
    }
    int w = p.winner();
    if (!w)
      ++draws;
    else if (w == strongColor)
      ++wins;
    else
      ++losses;
    cout << "game=" << i + 1 << " level=" << upper << " color=" << strongColor
         << " black=" << p.count(1) << " white=" << p.count(2)
         << " winner=" << w << endl;
  }
  cout << "SUMMARY level=" << upper << " wins=" << wins << " draws=" << draws
       << " losses=" << losses << " forced_passes=" << passes << " seconds="
       << chrono::duration<double>(chrono::steady_clock::now() - begin).count()
       << endl;
}
