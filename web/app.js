const $ = (id) => document.getElementById(id);
let token = sessionStorage.getItem("arenaToken") || "",
  state = null,
  replay = null,
  index = 0,
  playing = false,
  users = [
    { name: "游客", games: 0, wins: 0 },
    { name: "游客", games: 0, wins: 0 },
  ];
const names = { reversi: "黑白棋", gomoku: "五子棋", go: "围棋" };
function notice(s, error = false) {
  $("notice").textContent = s;
  $("notice").className = "notice" + (error ? " error" : "");
}
async function api(op, args = {}) {
  const r = await fetch("/api", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ op, token, ...args }),
  });
  const d = await r.json();
  if (!r.ok) throw Error(d.error);
  return d;
}
async function act(op, args = {}) {
  try {
    let d = await api(op, args);
    notice(
      d.message ||
        {
          undo: "已悔棋",
          restart: "已重新开始",
          pause: "暂停状态已更新",
          play: "落子成功",
          resign: "已认输",
          pass: "已虚着",
          answer: "已处理对方请求",
        }[op] ||
        "操作成功",
    );
    if (d.room) {
      state = d;
      replay = null;
      draw();
    }
    return d;
  } catch (e) {
    notice(e.message, true);
    return null;
  }
}
function panel(name) {
  for (const [a, b] of [
    ["match", "matchPanel"],
    ["records", "recordsPanel"],
    ["account", "accountsPanel"],
  ]) {
    $(b).hidden = a !== name;
    $(a + "Tab").classList.toggle("active", a === name);
  }
  if (name === "records") records();
}
$("matchTab").onclick = () => panel("match");
$("recordsTab").onclick = () => panel("records");
$("accountTab").onclick = async () => {
  panel("account");
  try {
    users = (await api("hello")).users;
    accountInfo();
  } catch (e) {
    notice(e.message, true);
  }
};
function options() {
  const kind = $("kind").value,
    online = $("mode").value === "network";
  $("size").disabled = kind === "reversi";
  if (kind === "reversi") $("size").value = 8;
  $("aiOptions").hidden = online;
  $("networkOptions").hidden = !online;
  for (const id of ["blackAI", "whiteAI"]) {
    for (const o of $(id).options)
      o.disabled = kind !== "reversi" && +o.value > 1;
    if (kind !== "reversi" && +$(id).value > 1) $(id).value = "1";
  }
}
$("kind").onchange = options;
$("mode").onchange = options;
$("create").onclick = async () => {
  const d = await act("create", {
    kind: $("kind").value,
    size: +$("size").value,
    online: $("mode").value === "network",
    side: +$("side").value,
    levels: [+$("blackAI").value, +$("whiteAI").value],
  });
  if (d) notice(d.started ? "对局已开始" : "房间已创建，等待对手加入");
};
$("join").onclick = () => act("join", { room: $("roomInput").value.trim() });
$("copyRoom").onclick = async () => {
  try {
    await navigator.clipboard.writeText(state.room);
    notice("房间号已复制");
  } catch {
    notice("房间号：" + state.room);
  }
};
function ask(title, text = "", input = false) {
  return new Promise((resolve) => {
    $("modalTitle").textContent = title;
    $("modalText").textContent = text;
    $("modalInput").hidden = !input;
    $("modalInput").value = input ? "棋局录像" : "";
    $("modal").returnValue = "";
    $("modal").showModal();
    $("modal").onclose = () =>
      resolve(
        $("modal").returnValue === "ok"
          ? input
            ? $("modalInput").value
            : true
          : false,
      );
  });
}
$("resign").onclick = async () => {
  if (await ask("确认认输？", "当前行棋方将认输。")) act("resign");
};
$("restart").onclick = async () => {
  if (await ask("重新开始？", "当前棋盘和悔棋次数将重置。")) act("restart");
};
$("undo").onclick = () => act("undo");
$("pause").onclick = () => act("pause");
$("pass").onclick = () => act("pass");
$("save").onclick = async () => {
  const name = await ask("保存棋谱", "", true);
  if (name) act("save", { name });
};
$("hints").onchange = draw;
async function auth(register) {
  if (!$("authForm").reportValidity()) return;
  try {
    const d = await api("auth", {
      slot: +$("accountSlot").value,
      name: $("username").value.trim(),
      password: $("password").value,
      register,
    });
    users = d.users;
    $("password").value = "";
    accountInfo();
    notice(register ? "注册成功，已登录" : "登录成功");
  } catch (e) {
    notice(e.message, true);
  }
}
$("authForm").onsubmit = (e) => {
  e.preventDefault();
  auth(false);
};
$("register").onclick = () => auth(true);
$("logout").onclick = async () => {
  try {
    users = (await api("logout", { slot: +$("accountSlot").value })).users;
    accountInfo();
    notice("已退出账号");
  } catch (e) {
    notice(e.message, true);
  }
};
function accountInfo() {
  $("accountInfo").replaceChildren();
  users.forEach((u, i) => {
    const p = document.createElement("p");
    p.textContent =
      (i ? "白方" : "黑方 / 网络玩家") +
      "：" +
      u.name +
      " · " +
      u.games +
      " 场 / " +
      u.wins +
      " 胜";
    $("accountInfo").append(p);
  });
  if (!state) draw();
}
async function records() {
  try {
    const d = await api("archives");
    $("archives").replaceChildren();
    if (!d.archives.length) $("archives").textContent = "暂无已保存棋谱";
    for (const a of d.archives) {
      const el = document.createElement("article"),
        p = document.createElement("p"),
        meta = document.createElement("small");
      p.textContent = a.name;
      meta.textContent =
        names[a.kind] + " · " + a.steps + " 步 · " + (a.owner || "游客");
      el.append(p, meta);
      const row = document.createElement("div");
      row.className = "row";
      for (const [label, op] of [
        ["回放", "replay"],
        ["继续对局", "load"],
      ]) {
        const b = document.createElement("button");
        b.textContent = label;
        b.onclick = async () => {
          if (op === "load") {
            const d = await act(op, { id: a.id });
            if (d) {
              panel("match");
              notice("已恢复棋局，本次续局不重复计入战绩");
            }
            return;
          }
          try {
            replay = (await api(op, { id: a.id })).replay;
            index = 0;
            playing = false;
            $("replayPanel").hidden = false;
            $("replayTitle").textContent = replay.name;
            $("timeline").max = replay.frames.length - 1;
            draw();
          } catch (e) {
            notice(e.message, true);
          }
        };
        row.append(b);
      }
      el.append(row);
      $("archives").append(el);
    }
  } catch (e) {
    notice(e.message, true);
  }
}
$("refreshRecords").onclick = records;
$("prev").onclick = () => {
  playing = false;
  index = Math.max(0, index - 1);
  draw();
};
$("next").onclick = () => {
  playing = false;
  index = Math.min(replay.frames.length - 1, index + 1);
  draw();
};
$("timeline").oninput = (e) => {
  playing = false;
  index = +e.target.value;
  draw();
};
$("autoplay").onclick = () => {
  if (index === replay.frames.length - 1) index = 0;
  playing = !playing;
};
$("exitReplay").onclick = () => {
  replay = null;
  playing = false;
  $("replayPanel").hidden = true;
  draw();
};
const requestBox = document.createElement("div");
requestBox.id = "requestBox";
$("matchPanel").prepend(requestBox);
const canvas = $("board"),
  ctx = canvas.getContext("2d");
function draw() {
  const kind = replay ? replay.kind : state?.kind || $("kind").value,
    n = replay ? replay.size : state?.size || 8;
  const frame = replay ? replay.frames[index] : state?.frame || {};
  const board = frame.board || Array(n * n).fill(0);
  $("gameTitle").textContent = names[kind] + (replay ? " · 棋谱回放" : "");
  $("roomLabel").textContent = state?.online
    ? "房间 " + state.room
    : replay
      ? "第 " + index + " 步"
      : "本地对弈";
  $("copyRoom").hidden = !state?.online;
  $("turn").textContent = replay
    ? "回放中"
    : !state?.started
      ? "准备就绪"
      : frame.ended
        ? "对局结束"
        : state.paused
          ? "已暂停"
          : (frame.turn === 1 ? "黑方" : "白方") + "行棋";
  for (let i = 0; i < 2; i++) {
    const u = state?.players?.[i] || users[i],
      el = $(i ? "whitePlayer" : "blackPlayer");
    el.replaceChildren();
    let b = document.createElement("b"),
      s = document.createElement("span");
    s.className = "stone " + (i ? "white" : "black");
    b.append(s, document.createTextNode(u.name));
    let sm = document.createElement("small");
    sm.textContent = u.level ? "自动落子" : `${u.games} 场 / ${u.wins} 胜`;
    el.append(b, sm);
  }
  $("steps").textContent =
    (state?.steps || 0) + " 步 · 悔棋 " + (state?.undos || 0) + "/3";
  $("result").textContent =
    (frame.result || "") +
    (kind === "reversi" && frame.black != null
      ? "　黑 " + frame.black + " : " + frame.white + " 白"
      : "");
  if (frame.skipped && !replay)
    notice((frame.skipped === 1 ? "黑方" : "白方") + "无合法落点，已自动弃权");
  $("undo").disabled = !state?.steps || state.undos >= 3 || !!replay;
  $("restart").disabled = !state?.started || !!replay;
  $("pause").disabled =
    !state?.started || state.online || frame.ended || !!replay;
  $("save").disabled = !state?.started || !!replay;
  $("resign").disabled = !state?.started || frame.ended || !!replay;
  $("pass").disabled = !state?.canPlay || kind !== "go" || !!replay;
  $("create").disabled = !!state?.started && !state.frame.ended;
  $("pause").querySelector("img").src =
    "icons/" + (state?.paused ? "play" : "pause") + ".svg";
  $("ruleText").textContent =
    kind === "reversi"
      ? "黑白棋 · 无合法落点时自动弃权"
      : kind === "go"
        ? "围棋 · 白贴 7.5 点，连续两次虚着结束"
        : "五子棋 · 连成五子或更多获胜";
  ctx.clearRect(0, 0, 760, 760);
  ctx.fillStyle = "#dfc495";
  ctx.fillRect(22, 22, 716, 716);
  ctx.strokeStyle = "#b49b70";
  ctx.strokeRect(22, 22, 716, 716);
  ctx.strokeRect(28, 28, 704, 704);
  const cell = kind === "reversi" ? 660 / n : 660 / (n - 1),
    offset = 50;
  ctx.strokeStyle = "#8b7859";
  ctx.lineWidth = 1;
  for (let i = 0; i < (kind === "reversi" ? n + 1 : n); i++) {
    let p = offset + i * cell;
    ctx.beginPath();
    ctx.moveTo(p, offset);
    ctx.lineTo(p, 710);
    ctx.moveTo(offset, p);
    ctx.lineTo(710, p);
    ctx.stroke();
  }
  for (let i = 0; i < n; i++) {
    ctx.font = "14px Hei";
    ctx.textAlign = "center";
    ctx.fillStyle = "#65716d";
    ctx.fillText(
      i + 1,
      offset + (i + (kind === "reversi" ? 0.5 : 0)) * cell,
      753,
    );
    ctx.fillText(
      n - i,
      10,
      offset + (i + (kind === "reversi" ? 0.5 : 0)) * cell + 5,
    );
  }
  for (let y = 0; y < n; y++)
    for (let x = 0; x < n; x++) {
      let at = (n - 1 - y) * n + x,
        c = board[at],
        px = offset + (x + (kind === "reversi" ? 0.5 : 0)) * cell,
        py = offset + (y + (kind === "reversi" ? 0.5 : 0)) * cell;
      if (c) {
        ctx.beginPath();
        ctx.arc(px, py, cell * 0.39, 0, Math.PI * 2);
        ctx.shadowColor = "#26342c55";
        ctx.shadowBlur = 3;
        ctx.shadowOffsetY = 3;
        ctx.fillStyle = c === 1 ? "#202725" : "#fafbf9";
        ctx.fill();
        ctx.shadowBlur = 0;
        ctx.shadowOffsetY = 0;
        ctx.strokeStyle = c === 1 ? "#34483d" : "#85938a";
        ctx.stroke();
      } else if (!replay && $("hints").checked && state?.legal?.includes(at)) {
        ctx.beginPath();
        ctx.arc(px, py, kind === "reversi" ? 5 : 3, 0, Math.PI * 2);
        ctx.fillStyle = "#43665e99";
        ctx.fill();
      }
    }
  requestBox.replaceChildren();
  if (state?.proposal) {
    let p = document.createElement("p");
    p.textContent =
      (state.proposal.by === state.seat ? "等待对方同意" : "对方请求") +
      (state.proposal.kind === "undo" ? "悔棋" : "重新开始");
    requestBox.append(p);
    if (state.proposal.by !== state.seat) {
      for (const [text, accept] of [
        ["同意", true],
        ["拒绝", false],
      ]) {
        let b = document.createElement("button");
        b.textContent = text;
        b.onclick = () => act("answer", { accept });
        requestBox.append(b);
      }
    }
  }
  if (replay) {
    $("timeline").value = index;
    $("replayStep").textContent =
      `第 ${index} 步 / 共 ${replay.frames.length - 1} 步`;
  }
}
canvas.onclick = (e) => {
  if (replay || !state?.canPlay) return;
  const r = canvas.getBoundingClientRect(),
    px = ((e.clientX - r.left) * 760) / r.width,
    py = ((e.clientY - r.top) * 760) / r.height,
    n = state.size,
    s = 660 / (state.kind === "reversi" ? n : n - 1);
  let x =
      state.kind === "reversi"
        ? Math.floor((px - 50) / s)
        : Math.round((px - 50) / s),
    y =
      state.kind === "reversi"
        ? Math.floor((py - 50) / s)
        : Math.round((py - 50) / s);
  if (x >= 0 && y >= 0 && x < n && y < n)
    act("play", { at: (n - 1 - y) * n + x });
};
async function poll() {
  if (state) {
    try {
      state = await api("state");
      $("connection").textContent = "已连接";
      draw();
    } catch (e) {
      $("connection").textContent = "连接中断";
    }
  }
  setTimeout(poll, 700);
}
setInterval(() => {
  if (replay && playing) {
    if (index < replay.frames.length - 1) {
      index++;
      draw();
    } else playing = false;
  }
}, 700);
(async () => {
  try {
    const d = await api("hello");
    token = d.token;
    users = d.users;
    sessionStorage.setItem("arenaToken", token);
    if (d.hasRoom) state = await api("state");
    $("connection").textContent = "已连接";
    accountInfo();
    draw();
    poll();
  } catch (e) {
    notice(e.message, true);
  }
})();
