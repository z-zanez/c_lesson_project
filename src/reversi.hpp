#pragma once
#include "backend.hpp"
#include <cmath>
#include <random>

// Value-state rules let every AI search its own copy without touching a match.
struct ReversiPosition {
  array<int, 64> board{};
  int turn = 1;
  bool ended = false;
  int skipped = 0;
  ReversiPosition() {
    board[27] = board[36] = 2;
    board[28] = board[35] = 1;
  }
  vector<int> flips(int at, int color) const {
    vector<int> result;
    if (at < 0 || at >= 64 || board[at])
      return result;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        if (!dx && !dy)
          continue;
        vector<int> ray;
        int x = at % 8 + dx, y = at / 8 + dy;
        while (x >= 0 && x < 8 && y >= 0 && y < 8 &&
               board[y * 8 + x] == 3 - color) {
          ray.push_back(y * 8 + x);
          x += dx;
          y += dy;
        }
        if (x >= 0 && x < 8 && y >= 0 && y < 8 && board[y * 8 + x] == color)
          result.insert(result.end(), ray.begin(), ray.end());
      }
    return result;
  }
  vector<int> legal(int color = 0) const {
    vector<int> out;
    if (!color)
      color = turn;
    for (int i = 0; i < 64; ++i)
      if (!flips(i, color).empty())
        out.push_back(i);
    return out;
  }
  int count(int c) const { return std::count(board.begin(), board.end(), c); }
  int winner() const {
    return count(1) == count(2) ? 0 : count(1) > count(2) ? 1 : 2;
  }
  void play(int at) {
    require(!ended, "对局已结束");
    auto f = flips(at, turn);
    require(!f.empty(), "此处不能夹住对方棋子，请选择合法落点");
    board[at] = turn;
    for (int i : f)
      board[i] = turn;
    turn = 3 - turn;
    skipped = 0;
    if (legal().empty()) {
      skipped = turn;
      turn = 3 - turn;
      if (legal().empty()) {
        ended = true;
        skipped = 0;
      }
    }
  }
};
class ReversiAI {
public:
  virtual ~ReversiAI() = default;
  virtual int choose(const ReversiPosition &, mt19937 &) = 0;
};
class RandomAI final : public ReversiAI {
public:
  int choose(const ReversiPosition &p, mt19937 &rng) override {
    auto m = p.legal();
    return m[rng() % m.size()];
  }
};
class GreedyAI final : public ReversiAI {
public:
  int choose(const ReversiPosition &p, mt19937 &rng) override {
    auto m = p.legal();
    shuffle(m.begin(), m.end(), rng);
    return *max_element(m.begin(), m.end(), [&](int a, int b) {
      return p.flips(a, p.turn).size() < p.flips(b, p.turn).size();
    });
  }
};
class MctsAI final : public ReversiAI {
  struct Node {
    ReversiPosition state;
    int move = -1, visits = 0;
    double score = 0;
    vector<int> untried;
    vector<unique_ptr<Node>> children;
    Node(const ReversiPosition &p, int m = -1)
        : state(p), move(m), untried(p.ended ? vector<int>{} : p.legal()) {}
  };
  static int positional(int i) {
    static const int w[8][8] = {{120, -30, 20, 5, 5, 20, -30, 120},
                                {-30, -55, -5, -5, -5, -5, -55, -30},
                                {20, -5, 15, 3, 3, 15, -5, 20},
                                {5, -5, 3, 3, 3, 3, -5, 5},
                                {5, -5, 3, 3, 3, 3, -5, 5},
                                {20, -5, 15, 3, 3, 15, -5, 20},
                                {-30, -55, -5, -5, -5, -5, -55, -30},
                                {120, -30, 20, 5, 5, 20, -30, 120}};
    return w[i / 8][i % 8];
  }
  static int rolloutMove(const ReversiPosition &p, mt19937 &rng) {
    auto moves = p.legal();
    if (rng() % 5 == 0)
      return moves[rng() % moves.size()];
    int best = moves[0], value = -100000;
    for (int m : moves) {
      auto q = p;
      q.play(m);
      int s = positional(m) * 3 - int(q.legal(3 - p.turn).size()) * 8 +
              int(p.flips(m, p.turn).size());
      if (s > value) {
        value = s;
        best = m;
      }
    }
    return best;
  }

public:
  int iterations;
  explicit MctsAI(int budget = 900) : iterations(budget) {}
  int choose(const ReversiPosition &position, mt19937 &rng) override {
    Node root(position);
    int player = position.turn;
    for (int k = 0; k < iterations; ++k) {
      Node *n = &root;
      vector<Node *> path{n};
      while (n->untried.empty() && !n->children.empty()) {
        double best = -1e9;
        Node *chosen = nullptr;
        for (auto &child : n->children) {
          double mean = child->score / child->visits;
          double u = (n->state.turn == player ? mean : 1 - mean) +
                     1.15 * sqrt(log(n->visits + 1.0) / child->visits);
          if (u > best) {
            best = u;
            chosen = child.get();
          }
        }
        n = chosen;
        path.push_back(n);
      }
      if (!n->untried.empty()) {
        size_t i = rng() % n->untried.size();
        int m = n->untried[i];
        n->untried.erase(n->untried.begin() + i);
        auto p = n->state;
        p.play(m);
        n->children.push_back(make_unique<Node>(p, m));
        n = n->children.back().get();
        path.push_back(n);
      }
      auto p = n->state;
      while (!p.ended)
        p.play(rolloutMove(p, rng));
      double reward = p.winner() == 0 ? .5 : p.winner() == player ? 1 : 0;
      for (Node *x : path) {
        ++x->visits;
        x->score += reward;
      }
    }
    return (*max_element(
                root.children.begin(), root.children.end(),
                [](auto &a, auto &b) { return a->visits < b->visits; }))
        ->move;
  }
};
inline unique_ptr<ReversiAI> makeAI(int level) {
  if (level == 1)
    return make_unique<RandomAI>();
  if (level == 2)
    return make_unique<GreedyAI>();
  return make_unique<MctsAI>();
}
