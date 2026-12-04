#include "reversi.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <httplib.h>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <thread>
using json = nlohmann::json;
namespace fs = std::filesystem;
string randomId() {
  unsigned char b[16];
  require(RAND_bytes(b, 16) == 1, "随机数生成失败");
  ostringstream s;
  for (auto x : b)
    s << hex << setw(2) << setfill('0') << int(x);
  return s.str();
}
string passwordHash(const string &pass, const string &salt) {
  unsigned char b[32];
  require(
      PKCS5_PBKDF2_HMAC(pass.data(), int(pass.size()),
                        reinterpret_cast<const unsigned char *>(salt.data()),
                        int(salt.size()), 210000, EVP_sha256(), 32, b) == 1,
      "密码处理失败");
  ostringstream s;
  for (auto x : b)
    s << hex << setw(2) << setfill('0') << int(x);
  return s.str();
}
void atomicJson(const fs::path &path, const json &data) {
  string temp = path.string() + ".tmp.XXXXXX";
  vector<char> name(temp.begin(), temp.end());
  name.push_back(0);
  int fd = mkstemp(name.data());
  require(fd >= 0, "无法写入数据");
  auto s = data.dump(2);
  size_t pos = 0;
  bool ok = true;
  while (pos < s.size()) {
    auto n = write(fd, s.data() + pos, s.size() - pos);
    if (n <= 0) {
      ok = false;
      break;
    }
    pos += size_t(n);
  }
  if (fsync(fd))
    ok = false;
  if (close(fd))
    ok = false;
  if (ok && rename(name.data(), path.c_str()) == 0)
    return;
  unlink(name.data());
  throw runtime_error("保存数据失败");
}
class Accounts {
  json users = json::object(), results = json::object();

public:
  Accounts() {
    fs::create_directories("data/replays");
    if (fs::exists("data/accounts.json")) {
      ifstream in("data/accounts.json");
      json d;
      in >> d;
      users = d.at("users");
      results = d.at("results");
    }
  }
  void persist() {
    atomicJson("data/accounts.json", {{"users", users}, {"results", results}});
  }
  void auth(string name, string pass, bool reg) {
    require(name.size() >= 2 && name.size() <= 48 &&
                name.find_first_of("/\\\n\r\t") == string::npos,
            "用户名长度需为 2 至 48 字节，不可包含路径符号");
    require(pass.size() >= 8 && pass.size() <= 128, "密码需为 8 至 128 字节");
    if (reg) {
      require(!users.contains(name), "用户名已存在");
      string salt = randomId();
      users[name] = {{"salt", salt}, {"hash", passwordHash(pass, salt)}};
      persist();
    } else {
      require(users.contains(name), "用户名或密码错误");
      string expected = users[name]["hash"],
             actual = passwordHash(pass, users[name]["salt"]);
      require(
          expected.size() == actual.size() &&
              CRYPTO_memcmp(expected.data(), actual.data(), actual.size()) == 0,
          "用户名或密码错误");
    }
  }
  json stats(const string &name) {
    int games = 0, wins = 0;
    for (auto &r : results) {
      for (int i = 0; i < 2; ++i)
        if (r["users"][i] == name && !name.empty()) {
          ++games;
          if (r["winner"] == i + 1)
            ++wins;
        }
    }
    return {{"name", name.empty() ? "游客" : name},
            {"games", games},
            {"wins", wins}};
  }
  void settle(const string &id, const array<string, 2> &names, int winner) {
    results[id] = {{"users", names}, {"winner", winner}};
    persist();
  }
  void revoke(const string &id) {
    if (results.erase(id))
      persist();
  }
};
struct Client {
  string room;
  array<string, 2> names{};
  int failures = 0;
  chrono::steady_clock::time_point lastAuth{};
};
struct Match {
  string id = randomId(), round = randomId(), kind = "reversi";
  json proposal = nullptr;
  int size = 8, undoUsed = 0;
  bool online = false, started = false, paused = false, settled = false,
       ranked = true;
  array<string, 2> seats{}, names{};
  array<int, 2> levels{};
  unique_ptr<GameSession> legacy;
  ReversiPosition reversi;
  json frames = json::array(), actions = json::array();
  chrono::steady_clock::time_point due = chrono::steady_clock::now();
  int turn() const {
    return kind == "reversi" ? reversi.turn : legacy->state().turn;
  }
  bool ended() const {
    return kind == "reversi" ? reversi.ended : legacy->state().ended;
  }
  json snapshot() const {
    if (kind == "reversi")
      return {{"board", reversi.board},
              {"turn", reversi.turn},
              {"ended", reversi.ended},
              {"skipped", reversi.skipped},
              {"result", reversi.ended ? (reversi.winner() == 0   ? "平局"
                                          : reversi.winner() == 1 ? "黑方获胜"
                                                                  : "白方获胜")
                                       : ""},
              {"black", reversi.count(1)},
              {"white", reversi.count(2)}};
    auto p = legacy->state();
    string result = p.result;
    for (auto pair : vector<pair<string, string>>{
             {"BLACK", "黑方"},
             {"WHITE", "白方"},
             {"wins (five or more)", "获胜（连成五子）"},
             {"DRAW: full board", "平局：棋盘已满"},
             {"wins (", "获胜（"},
             {" resigned)", "认输）"},
             {"Area score:", "面积计分："},
             {"wins by", "胜"}}) {
      size_t at = 0;
      while ((at = result.find(pair.first, at)) != string::npos) {
        result.replace(at, pair.first.size(), pair.second);
        at += pair.second.size();
      }
    }
    return {{"board", p.cells},
            {"turn", p.turn},
            {"ended", p.ended},
            {"skipped", 0},
            {"result", result},
            {"black", count(p.cells.begin(), p.cells.end(), 1)},
            {"white", count(p.cells.begin(), p.cells.end(), 2)}};
  }
  int winner() const {
    if (kind == "reversi")
      return reversi.winner();
    auto s = legacy->state().result;
    if (s.find("DRAW") != string::npos)
      return 0;
    auto at = s.find(" wins");
    return at != string::npos &&
                   s.substr(0, at).rfind("BLACK") == s.substr(0, at).size() - 5
               ? 1
               : 2;
  }
  void initialize() {
    undoUsed = 0;
    actions = json::array();
    frames = json::array();
    reversi = ReversiPosition();
    if (kind != "reversi") {
      legacy = make_unique<GameSession>();
      legacy->start(kind, size);
    } else
      legacy.reset();
    started = true;
    settled = false;
    frames.push_back(snapshot());
  }
  void apply(const json &a) {
    string type = a.value("type", "play");
    if (kind == "reversi") {
      if (type == "resign") {
        reversi.ended = true;
      } else {
        require(type == "play", "黑白棋会自动弃权，无需手动虚着");
        reversi.play(a.at("at"));
      }
    } else {
      int at = a.value("at", 0);
      legacy->act({type, at % size + 1, at / size + 1});
    }
    actions.push_back(a);
    json f = snapshot();
    if (type == "resign")
      f["result"] = turn() == 1 ? "白方获胜：黑方认输" : "黑方获胜：白方认输";
    frames.push_back(f);
    due = chrono::steady_clock::now() + chrono::milliseconds(600);
  }
  vector<int> legal() {
    if (ended())
      return {};
    if (kind == "reversi")
      return reversi.legal();
    vector<int> out;
    for (auto a : legacy->legal())
      out.push_back((a.y - 1) * size + a.x - 1);
    return out;
  }
};
class Platform {
  mutex guard;
  Accounts accounts;
  map<string, Client> clients;
  map<string, shared_ptr<Match>> rooms;
  mt19937 rng{random_device{}()};
  string errorText(string s) {
    if (s == "intersection occupied")
      return "此处已有棋子";
    if (s.find("illegal Go") != string::npos)
      return "围棋落子无效：占点、自杀或同形禁着";
    if (s == "no active game")
      return "当前对局已结束";
    if (s == "Gomoku does not allow pass")
      return "五子棋不允许虚着";
    return s;
  }
  void finish(Match &m) {
    if (m.ended() && !m.settled && m.ranked) {
      int win = m.actions.back().value("type", "") == "resign" ? 3 - m.turn()
                                                               : m.winner();
      accounts.settle(m.round, m.names, win);
      m.settled = true;
    }
  }
  json view(Match &m, const string &token) {
    json players = json::array();
    for (int i = 0; i < 2; ++i) {
      auto s = accounts.stats(m.names[i]);
      s["name"] = m.levels[i] ? "AI · " + to_string(m.levels[i]) + " 级"
                              : s["name"].get<string>();
      s["level"] = m.levels[i];
      s["connected"] = !m.seats[i].empty();
      players.push_back(s);
    }
    int seat = 0;
    for (int i = 0; i < 2; ++i)
      if (m.seats[i] == token)
        seat = i + 1;
    return {{"room", m.id},
            {"proposal", m.proposal},
            {"kind", m.kind},
            {"size", m.size},
            {"online", m.online},
            {"started", m.started},
            {"paused", m.paused},
            {"seat", seat},
            {"players", players},
            {"frame", m.started ? m.frames.back() : json::object()},
            {"legal", m.started ? m.legal() : vector<int>{}},
            {"steps", m.actions.size()},
            {"undos", m.undoUsed},
            {"frames", m.frames},
            {"canPlay", m.started && !m.ended() && !m.paused &&
                            !m.levels[m.turn() - 1] &&
                            m.seats[m.turn() - 1] == token}};
  }

public:
  json handle(const json &req) {
    lock_guard<mutex> lock(guard);
    string op = req.at("op"), token = req.value("token", "");
    if (op == "hello") {
      if (!clients.count(token)) {
        token = randomId();
        clients[token] = Client{};
      }
      auto &c = clients[token];
      return {
          {"token", token},
          {"hasRoom", !c.room.empty()},
          {"users", {accounts.stats(c.names[0]), accounts.stats(c.names[1])}}};
    }
    require(clients.count(token), "会话已过期，请刷新页面");
    auto &c = clients[token];
    if (op == "auth" || op == "logout") {
      int slot = req.value("slot", 0);
      require(slot == 0 || slot == 1, "玩家位置无效");
      if (!c.room.empty() && rooms.count(c.room))
        require(!rooms[c.room]->started || rooms[c.room]->ended(),
                "请在对局前或结束后切换账号");
      if (op == "logout")
        c.names[slot] = "";
      else {
        auto now = chrono::steady_clock::now();
        require(c.failures < 5 || now - c.lastAuth > chrono::seconds(30),
                "登录尝试过多，请稍后重试");
        c.lastAuth = now;
        try {
          accounts.auth(req.at("name"), req.at("password"),
                        req.value("register", false));
          c.failures = 0;
        } catch (...) {
          ++c.failures;
          throw;
        }
        string name = req.at("name");
        require(c.names[1 - slot] != name, "两位玩家不能使用同一账号");
        c.names[slot] = name;
      }
      return {
          {"users", {accounts.stats(c.names[0]), accounts.stats(c.names[1])}}};
    }
    if (op == "create") {
      if (!c.room.empty() && rooms.count(c.room)) {
        auto old = rooms[c.room];
        require(!old->started || old->ended(),
                "当前对局尚未结束，请先认输或重新开始");
      }
      require(rooms.size() < 100, "房间数量已达上限，请重启服务清理空闲房间");
      auto m = make_shared<Match>();
      m->kind = req.value("kind", "reversi");
      require(m->kind == "reversi" || m->kind == "gomoku" || m->kind == "go",
              "棋种无效");
      m->size = m->kind == "reversi" ? 8 : req.value("size", 9);
      require(m->size >= 8 && m->size <= 19, "棋盘尺寸须为 8 至 19");
      m->online = req.value("online", false);
      m->levels = req.value("levels", array<int, 2>{0, 0});
      for (int l : m->levels)
        require(l >= 0 && l <= 3, "AI 等级无效");
      if (m->kind != "reversi")
        for (int l : m->levels)
          require(l <= 1, "五子棋和围棋支持一级随机 AI，二三级 AI 用于黑白棋");
      if (m->online) {
        m->levels = {0, 0};
        int side = req.value("side", 1);
        require(side == 1 || side == 2, "执子方无效");
        m->seats[side - 1] = token;
        m->names[side - 1] = c.names[0];
      } else {
        m->seats = {token, token};
        m->names = c.names;
        for (int i = 0; i < 2; ++i)
          if (m->levels[i])
            m->names[i] = "";
        m->initialize();
      }
      rooms[m->id] = m;
      c.room = m->id;
      return view(*m, token);
    }
    if (op == "join") {
      string id = req.at("room");
      require(rooms.count(id), "找不到该房间");
      auto m = rooms[id];
      require(m->online && !m->started, "房间已满或已开始");
      int side = m->seats[0].empty() ? 0 : 1;
      require(m->seats[1 - side] != token, "请用另一个客户端加入");
      require(c.names[0].empty() || c.names[0] != m->names[1 - side],
              "双方不能使用同一账号");
      m->seats[side] = token;
      m->names[side] = c.names[0];
      c.room = id;
      m->initialize();
      return view(*m, token);
    }
    if (op == "archives") {
      json list = json::array();
      for (auto &file : fs::directory_iterator("data/replays")) {
        ifstream in(file.path());
        json a;
        in >> a;
        if (a["owner"].get<string>().empty()
                ? a.value("guest", "") == token
                : (a["owner"] == c.names[0] || a["owner"] == c.names[1]))
          list.push_back({{"id", file.path().stem().string()},
                          {"name", a["name"]},
                          {"kind", a["kind"]},
                          {"owner", a["owner"]},
                          {"steps", a["actions"].size()}});
      }
      return {{"archives", list}};
    }
    if (op == "replay" || op == "load") {
      string id = req.at("id");
      require(id.size() == 32 &&
                  id.find_first_not_of("0123456789abcdef") == string::npos,
              "录像编号无效");
      ifstream in("data/replays/" + id + ".json");
      require(bool(in), "录像不存在");
      json a;
      in >> a;
      require(a["owner"].get<string>().empty()
                  ? a.value("guest", "") == token
                  : (a["owner"] == c.names[0] || a["owner"] == c.names[1]),
              "无权访问该录像");
      if (op == "replay")
        return {{"replay", a}};
      if (!c.room.empty() && rooms.count(c.room))
        require(!rooms[c.room]->started || rooms[c.room]->ended(),
                "请先结束当前对局");
      auto m = make_shared<Match>();
      m->kind = a.at("kind");
      m->size = a.at("size");
      m->seats = {token, token};
      m->names = c.names;
      m->ranked = false;
      m->initialize();
      for (auto action : a.at("actions"))
        m->apply(action);
      m->undoUsed = a.value("undos", 0);
      rooms[m->id] = m;
      c.room = m->id;
      return view(*m, token);
    }
    require(!c.room.empty() && rooms.count(c.room), "请先创建或加入对局");
    auto &m = *rooms[c.room];
    if (op == "state")
      return view(m, token);
    if (op == "save") {
      require(m.started, "对局尚未开始");
      string name = req.value("name", "棋局录像");
      require(!name.empty() && name.size() < 120, "录像名称过长或为空");
      string owner;
      for (int i = 0; i < 2; ++i)
        if (m.seats[i] == token && !m.names[i].empty()) {
          owner = m.names[i];
          break;
        }
      json a = {{"version", 2},         {"name", name},
                {"owner", owner},       {"guest", owner.empty() ? token : ""},
                {"kind", m.kind},       {"size", m.size},
                {"users", m.names},     {"undos", m.undoUsed},
                {"actions", m.actions}, {"frames", m.frames}};
      atomicJson("data/replays/" + randomId() + ".json", a);
      return {{"message", "录像已保存，包含完整逐步局面"}};
    }
    require(m.started, "正在等待对手加入");
    bool agreed = false;
    if (m.online && op == "answer") {
      require(!m.proposal.is_null(), "当前没有待确认请求");
      int side = m.seats[0] == token ? 1 : 2;
      require(side != m.proposal.at("by").get<int>(), "需要对手确认请求");
      string requested = m.proposal.at("kind");
      m.proposal = nullptr;
      if (!req.value("accept", false))
        return view(m, token);
      op = requested;
      agreed = true;
    }
    if (m.online && (op == "undo" || op == "restart") && !agreed) {
      require(m.proposal.is_null(), "已有请求等待对方处理");
      if (op == "undo")
        require(!m.actions.empty() && m.undoUsed < 3,
                "无可悔棋步或已用完 3 次额度");
      m.proposal = {{"kind", op}, {"by", m.seats[0] == token ? 1 : 2}};
      return view(m, token);
    }
    require(m.proposal.is_null(), "请先处理对方的棋局请求");
    if (op == "pause") {
      require(!m.online, "联网对局不能暂停对手");
      m.paused = !m.paused;
    } else if (op == "restart") {
      m.round = randomId();
      m.paused = false;
      m.ranked = true;
      if (!m.online)
        m.names = c.names;
      for (int i = 0; i < 2; ++i)
        if (m.levels[i])
          m.names[i] = "";
      m.initialize();
    } else if (op == "undo") {
      require(!m.actions.empty() && m.undoUsed < 3,
              "无可悔棋步或已用完 3 次额度");
      accounts.revoke(m.round);
      auto actions = m.actions;
      actions.erase(actions.size() - 1);
      int used = m.undoUsed + 1;
      m.initialize();
      for (auto a : actions)
        m.apply(a);
      m.undoUsed = used;
      m.paused = !m.online;
    } else if (op == "play" || op == "pass" || op == "resign") {
      require(!m.ended(), "对局已经结束");
      int turn = m.turn();
      require(m.seats[turn - 1] == token, "还没轮到你落子");
      require(op == "resign" || (!m.levels[turn - 1] && !m.paused),
              "请等待 AI 落子或恢复对局");
      m.apply({{"type", op}, {"at", req.value("at", 0)}});
      finish(m);
    } else
      throw runtime_error("未知操作");
    return view(m, token);
  }
  void tick() {
    lock_guard<mutex> lock(guard);
    for (auto &entry : rooms) {
      auto &m = *entry.second;
      if (!m.started || m.ended() || m.paused || !m.levels[m.turn() - 1] ||
          chrono::steady_clock::now() < m.due)
        continue;
      try {
        auto moves = m.legal();
        int at = -1;
        if (m.kind == "reversi")
          at = makeAI(m.levels[m.turn() - 1])->choose(m.reversi, rng);
        else if (!moves.empty())
          at = moves[rng() % moves.size()];
        m.apply({{"type", at < 0 ? "pass" : "play"}, {"at", max(0, at)}});
        finish(m);
      } catch (const exception &e) {
        m.paused = true;
        cerr << "AI: " << e.what() << endl;
      }
    }
  }
  string translate(const string &s) { return errorText(s); }
};
int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  try {
    Platform platform;
    httplib::Server server;
    server.set_payload_max_length(16384);
    server.set_mount_point("/", "web");
    server.Post("/api", [&](const httplib::Request &req,
                            httplib::Response &res) {
      try {
        res.set_content(platform.handle(json::parse(req.body)).dump(),
                        "application/json; charset=utf-8");
      } catch (const exception &e) {
        res.status = 400;
        res.set_content(json({{"error", platform.translate(e.what())}}).dump(),
                        "application/json; charset=utf-8");
      }
    });
    thread worker([&] {
      while (true) {
        this_thread::sleep_for(chrono::milliseconds(100));
        platform.tick();
      }
    });
    worker.detach();
    int port = argc > 1 ? stoi(argv[1]) : 8788;
    cerr << "Listening on " << port << endl;
    server.listen("0.0.0.0", port);
  } catch (const exception &e) {
    cerr << e.what() << endl;
    return 1;
  }
}
